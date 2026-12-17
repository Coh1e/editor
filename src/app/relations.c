#include "relations.h"

#include <stdlib.h>
#include <string.h>

#include "core/edit.h"
#include "core/grow.h"
#include "core/reader.h"
#include "platform/notes.h"

typedef struct {
    char *target, *excerpt;
    size_t offset, line, begin;
    bool wiki;
} IndexedLink;

struct IndexedNote {
    char *path, *text;
    NoteStamp stamp;
    bool stamped;
    IndexedLink *links;
    size_t count, capacity;
    unsigned owners;
};

typedef struct {
    Relations *catalog;
    IndexedNote *note;
    const char *text;
    size_t cursor, line;
} Source;

/* During a rebuild both generations can own the same immutable note.
   Only the scan worker ever touches the cache, including reference counts. */
static void release_note(IndexedNote *note)
{
    if (!note || --note->owners) return;
    for (size_t i = 0; i < note->count; i++) {
        free(note->links[i].target);
        free(note->links[i].excerpt);
    }
    free(note->links);
    free(note->path);
    free(note->text);
    free(note);
}

void relations_cache_free(XieLinkCache *cache)
{
    for (size_t i = 0; i < cache->count; i++) release_note(cache->notes[i]);
    free(cache->notes);
    *cache = (XieLinkCache){0};
}

static const char *filename(const char *path)
{
    const char *name = path;
    for (; *path; path++)
        if (*path == '/' || *path == '\\') name = path + 1;
    return name;
}

static int compare_name(const char *a, const char *b)
{
    return note_compare_name(a, b);
}

static int order_path(const char *x, const char *y)
{
    int order = compare_name(filename(x), filename(y));
    return order ? order : strcmp(x, y);
}

static int compare_path(const void *a, const void *b)
{
    return order_path(*(char *const *)a, *(char *const *)b);
}

static const char *resolve(Relations *c, const char *from, char *url, bool wiki)
{
    reader_split_target(url, wiki);
    if (reader_decode(url) || !*url || *url == '/' || strpbrk(url, ":\\")) return NULL;
    if (wiki && !note_markdown(url)) strcat(url, ".md");
    if (!note_markdown(url)) return NULL;
    bool bare = wiki && !strchr(url, '/');
    bool rooted = wiki && !bare && strncmp(url, "./", 2) && strncmp(url, "../", 3);
    size_t n = (size_t)(filename(from) - from);
    if (n > 1) n--;
    char *path = rooted ? note_join(c->root, strlen(c->root), url) : note_join(from, n, url);
    if (!path) return NULL;
    const char *result = NULL;
    size_t matches = 0;
    size_t lo = 0, hi = c->count;
    const char *name = filename(url);
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (compare_name(filename(c->items[mid]), name) < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    for (size_t i = lo; i < c->count; i++) {
        const char *p = c->items[i];
        if (compare_name(filename(p), name)) break;
        if (note_same(path, p)) {
            result = p;
            matches = 1;
            break;
        }
        if (bare) {
            result = p;
            matches++;
        }
    }
    free(path);
    return matches == 1 ? result : NULL;
}

static int record(ReaderKind kind, size_t offset, unsigned level, const char *text, size_t len,
                  void *context)
{
    (void)level;
    Source *s = context;
    Relations *c = s->catalog;
    if (c->cancelled && c->cancelled(c->owner)) return -1;
    if (kind == READER_HEADING || !len) return 0;
    IndexedNote *note = s->note;
    if (xie_grow((void **)&note->links, &note->capacity, note->count + 1, sizeof *note->links))
        return -1;
    while (s->cursor < offset)
        if (s->text[s->cursor++] == '\n') s->line++;
    size_t begin = offset;
    while (begin && s->text[begin - 1] != '\n' && offset - begin < 72) begin--;
    while (((unsigned char)s->text[begin] & 0xc0) == 0x80) begin++;
    size_t end = offset;
    while (s->text[end] && s->text[end] != '\n' && end - offset < 160) end++;
    while (((unsigned char)s->text[end] & 0xc0) == 0x80) end--;
    char *excerpt = malloc(end - begin + 1);
    if (!excerpt) return -1;
    memcpy(excerpt, s->text + begin, end - begin);
    excerpt[end - begin] = 0;
    char *target = malloc(len + 1);
    if (!target) {
        free(excerpt);
        return -1;
    }
    memcpy(target, text, len);
    target[len] = 0;
    note->links[note->count++] =
        (IndexedLink){target, excerpt, offset, s->line, begin, kind == READER_WIKI};
    return 0;
}

Snapshot *relations_snapshot(Relations *c, const char *path)
{
    for (size_t i = 0; i < c->opened; i++)
        if (!compare_name(filename(c->open[i].path), filename(path)) &&
            note_same(c->open[i].path, path))
            return &c->open[i];
    return NULL;
}

int relations_inventory(Relations *c)
{
    /* Complete the name inventory before resolving ambiguous wiki links. */
    for (size_t j = 0; j < c->opened; j++) {
        const char *path = c->open[j].path;
        size_t i = 0;
        while (i < c->count && (compare_name(filename(c->items[i]), filename(path)) ||
                                !note_same(c->items[i], path)))
            i++;
        if (i < c->count) continue;
        if (xie_grow((void **)&c->items, &c->capacity, i + 1, sizeof(char *))) return -1;
        c->items[i] = note_join("", 0, path);
        if (!c->items[i]) return -1;
        c->count++;
    }
    if (c->count) qsort(c->items, c->count, sizeof(char *), compare_path);
    return 0;
}

static IndexedNote *lookup(XieLinkCache *cache, const char *path)
{
    if (!cache) return NULL;
    size_t lo = 0, hi = cache->count;
    while (lo < hi) {
        size_t i = lo + (hi - lo) / 2;
        IndexedNote *note = cache->notes[i];
        int order = order_path(note->path, path);
        if (!order) return note;
        if (order < 0)
            lo = i + 1;
        else
            hi = i;
    }
    return NULL;
}

/* Observe the file we actually read. The post-read stamp still uses the
   path so that an atomic replacement cannot inherit the old file's links. */
static int read_index_source(const char *path, Edit *disk, NoteStamp *before, int *stamped)
{
    FILE *fp = note_open(path);
    if (!fp) return -1;
    *stamped = note_stream_stamp(fp, before);
    xie_buffer bytes = {0};
    char block[16384];
    size_t n;
    int failed = 0;
    while ((n = fread(block, 1, sizeof block, fp))) {
        if (xie_buf_insert(&bytes, bytes.len, block, n)) {
            failed = 1;
            break;
        }
    }
    failed = failed || ferror(fp);
    if (fclose(fp)) failed = 1;
    if (!failed) failed = edit_init(disk, bytes.data ? bytes.data : "", bytes.len);
    xie_buf_free(&bytes);
    return failed;
}

static IndexedNote *index_note(Relations *c, XieLinkCache *next, const char *path)
{
    IndexedNote *old = lookup(c->cache, path);
    Snapshot *open = relations_snapshot(c, path);
    NoteStamp before = {0}, after = {0};
    int stamped = 0;
    if (!open && old && old->stamped && note_stamp(path, &before) &&
        !memcmp(&old->stamp, &before, sizeof before)) {
        next->reused++;
        old->owners++;
        return old;
    }
    Edit disk = {0};
    if (!open) {
        next->reads++;
        if (c->load ? c->load(path, &disk) : read_index_source(path, &disk, &before, &stamped))
            return NULL;
    }
    const char *text = open ? open->text : disk.text.data;
    IndexedNote *note = NULL;
    if (old && old->text && !strcmp(old->text, text)) {
        next->reused++;
        old->owners++;
        note = old;
        goto done;
    }
    note = calloc(1, sizeof *note);
    if (!note) goto done;
    note->owners = 1;
    if (stamped && note_stamp(path, &after) && !memcmp(&before, &after, sizeof before)) {
        note->stamped = true;
        note->stamp = before;
    }
    note->path = note_join("", 0, path);
    if (!note->path) goto fail;
    if (c->cache && !note->stamped) {
        note->text = note_join("", 0, text);
        if (!note->text) goto fail;
    }
    Source source = {c, note, text, 0, 1};
    next->parsed++;
    if (reader_visit(text, strlen(text), record, &source)) goto fail;
    goto done;
fail:
    release_note(note);
    note = NULL;
done:
    if (!open) edit_free(&disk);
    return note;
}

/* Resolve against today's inventory even when the source did not change.
   New or removed names can change the meaning of a bare Wiki link. */
static int project(Relations *c, IndexedNote *note, const char *path, bool focus)
{
    for (size_t j = 0; j < note->count; j++) {
        if (c->cancelled && c->cancelled(c->owner)) return -1;
        IndexedLink *link = &note->links[j];
        size_t len = strlen(link->target);
        char *url = malloc(len + 5);
        if (!url) return -1;
        memcpy(url, link->target, len + 1);
        const char *target = resolve(c, path, url, link->wiki);
        free(url);
        if (!target || focus == !!note_same(target, c->focus)) continue;
        if (xie_grow((void **)&c->refs, &c->ref_capacity, c->references + 1, sizeof *c->refs))
            return -1;
        char *excerpt = note_join("", 0, link->excerpt);
        if (!excerpt) return -1;
        c->refs[c->references++] = (Reference){
            focus ? target : path, excerpt, link->offset, link->line, link->begin, focus};
    }
    return 0;
}

int relations_scan(Relations *c)
{
    XieLinkCache next = {0};
    if (c->cache && c->count) {
        next.notes = calloc(c->count, sizeof *next.notes);
        if (!next.notes) return -1;
    }
    int rc = 0;
    for (size_t i = 0; i < c->count; i++) {
        if (c->cancelled && c->cancelled(c->owner)) {
            rc = -1;
            break;
        }
        const char *path = c->items[i];
        bool focus = note_same(path, c->focus);
        if (focus && !c->both) continue;
        IndexedNote *note = index_note(c, &next, path);
        if (!note) {
            rc = -1;
            continue;
        }
        if (project(c, note, path, focus)) rc = -1;
        if (c->cache)
            next.notes[next.count++] = note;
        else
            release_note(note);
    }
    if (c->cache && !rc && !(c->cancelled && c->cancelled(c->owner))) {
        relations_cache_free(c->cache);
        *c->cache = next;
    } else
        relations_cache_free(&next);
    return rc;
}
