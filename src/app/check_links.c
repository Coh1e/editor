#include "check_links.h"
#include "core/reader.h"
#include "platform/http.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct Item {
    struct Item *next;
    ReaderKind kind;
    size_t line;
    char value[];
} Item;

typedef struct Note {
    struct Note *next;
    char *path;
    Item *items;
    Item **tail;
    ReaderOutline anchors;
    const char *source;
    size_t position, line;
} Note;

typedef struct {
    char *root;
    Note *notes;
    size_t broken;
} Directory;

static void release(Note *note)
{
    while (note) {
        Note *next = note->next;
        while (note->items) {
            Item *item = note->items;
            note->items = item->next;
            free(item);
        }
        reader_outline_free(&note->anchors);
        free(note->path);
        free(note);
        note = next;
    }
}

static int compare_id(const void *a, const void *b)
{
    return strcmp(((const ReaderHeading *)a)->id, ((const ReaderHeading *)b)->id);
}

static int anchor(const Note *note, char *name)
{
    ReaderHeading key = {.id = name};
    const ReaderOutline *o = &note->anchors;
    return o->count && bsearch(&key, o->items, o->count, sizeof(*o->items), compare_id) != NULL;
}

static int record(ReaderKind kind, size_t offset, unsigned level, const char *text, size_t len,
                  void *context)
{
    (void)level;
    Note *note = context;
    if (!len) return 0;
    if (len > SIZE_MAX - sizeof(Item) - 1) return -1;
    Item *it = calloc(1, sizeof(*it) + len + 1);
    if (!it) return -1;
    while (note->position < offset) {
        char c = note->source[note->position++];
        if (c == '\n' || (c == '\r' && note->source[note->position] != '\n')) note->line++;
    }
    it->line = note->line;
    it->kind = kind;
    memcpy(it->value, text, len);
    *note->tail = it;
    note->tail = &it->next;
    return 0;
}

static int load_note(const char *path, void *context)
{
    Directory *dir = context;
    FILE *file = note_open(path);
    if (!file) return -1;
    int rc = -1;
    char *data = NULL;
    Note *note = calloc(1, sizeof(*note));
    if (!note || fseek(file, 0, SEEK_END)) goto done;
    long size = ftell(file);
    if (size < 0 || (uintmax_t)size >= SIZE_MAX || fseek(file, 0, SEEK_SET)) goto done;
    data = malloc((size_t)size + 1);
    if (!data || fread(data, 1, (size_t)size, file) != (size_t)size) goto done;
    data[size] = 0;
    note->path = note_join("", 0, path);
    note->source = data;
    note->line = 1;
    note->tail = &note->items;
    if (!note->path || reader_index(&note->anchors, data, (size_t)size, record, note)) goto done;
    ReaderOutline *o = &note->anchors;
    if (o->count > 1) qsort(o->items, o->count, sizeof(*o->items), compare_id);
    /* The checker retains IDs only, including disambiguated duplicate titles. */
    for (size_t i = 0; i < o->count; i++) {
        free(o->items[i].title);
        o->items[i].title = NULL;
    }
    note->source = NULL;
    note->next = dir->notes;
    dir->notes = note;
    note = NULL;
    rc = 0;
done:
    release(note);
    free(data);
    fclose(file);
    return rc;
}

static int same(const char *a, const char *b)
{
#ifdef _WIN32
    return !_stricmp(a, b);
#else
    return !strcmp(a, b);
#endif
}

static int resolve(Directory *dir, Note *from, int wiki, char *url)
{
    if (!wiki && (url[strcspn(url, ":/#?")] == ':' || !strncmp(url, "//", 2))) return 0;
    char *fragment = reader_split_target(url, wiki);
    if (wiki && fragment) {
        /* Reserve space for the .md suffix without overwriting the anchor. */
        memmove(fragment + 3, fragment, strlen(fragment) + 1);
        fragment += 3;
    }
    if (reader_decode(url) || (fragment && reader_decode(fragment))) return 1;
    if (fragment) reader_slug(fragment);
    if (!*url) return fragment && *fragment && !anchor(from, fragment);
    for (char *p = url; *p; p++)
        if (*p == '\\') *p = '/';
    if (*url == '/' || strchr(url, ':')) return 1;
    while (!strncmp(url, "./", 2)) {
        wiki = wiki ? 2 : 0;
        url += 2;
    }
    int explicit_path = strchr(url, '/') != NULL;
    int rooted = wiki == 1 && explicit_path && strncmp(url, "../", 3);
    const char *base = rooted ? dir->root : from->path;
    size_t n = rooted ? strlen(base) : (size_t)(strrchr(base, '/') - base + 1);
    if (wiki && !note_markdown(url)) strcat(url, ".md");
    char *path = note_join(base, n, url);
    if (!path) return -1;
    Note *target = NULL;
    int matches = 0;
    for (Note *p = dir->notes; p; p = p->next) {
        if (same(path, p->path)) {
            matches = 1;
            target = p;
            break;
        }
        if (wiki == 1 && !explicit_path && same(strrchr(p->path, '/') + 1, url)) {
            target = p;
            matches++;
        }
    }
    int rc = 0;
    if (matches > 1) {
        rc = 1;
    } else if (!target && !note_exists(path)) {
        rc = 1;
    } else if (fragment && *fragment && note_markdown(path)) {
        Directory outside = {0};
        if (!target && load_note(path, &outside)) rc = -1;
        if (!rc) rc = !anchor(target ? target : outside.notes, fragment);
        release(outside.notes);
    }
    free(path);
    return rc;
}

typedef struct {
    HeadRequest requests[HTTP_BATCH];
    const char *paths[HTTP_BATCH];
    size_t lines[HTTP_BATCH];
    size_t count;
} Batch;

static int flush(Batch *batch, Directory *dir, unsigned timeout)
{
    if (!batch->count) return 0;
    if (http_heads(batch->requests, batch->count, timeout)) {
        fputs("Cannot run HTTP checks. A recent curl executable is required.\n", stderr);
        return -1;
    }
    for (size_t i = 0; i < batch->count; i++) {
        HeadRequest *r = &batch->requests[i];
        if (!r->error && r->status >= 200 && r->status < 400) continue;
        printf("%s:%zu: [external] %s %u [%s]\n", batch->paths[i], batch->lines[i],
               r->error ? "curl error" : "HTTP", r->error ? r->error : r->status, r->url);
        dir->broken++;
    }
    batch->count = 0;
    return 0;
}

static int external(const char *url)
{
    char scheme[9] = {0};
    for (size_t i = 0; i < 8 && url[i]; i++)
        scheme[i] = url[i] >= 'A' && url[i] <= 'Z' ? url[i] + 32 : url[i];
    return !strncmp(scheme, "http://", 7) || !strcmp(scheme, "https://");
}

int check_links(const NotePath *directory, unsigned timeout)
{
    Batch batch = {0};
    Directory dir = {.root = note_utf8(directory)};
    if (!dir.root) return 2;
#ifdef _WIN32
    for (char *p = dir.root; *p; p++)
        if (*p == '\\') *p = '/';
#endif
    int rc = note_scan(dir.root, load_note, &dir);
    for (Note *note = dir.notes; !rc && note; note = note->next) {
        for (Item *it = note->items; it; it = it->next) {
            if (it->kind == READER_LINK && external(it->value)) {
                if (!timeout) continue;
                size_t i = batch.count++;
                batch.requests[i].url = it->value;
                batch.paths[i] = note->path;
                batch.lines[i] = it->line;
                if (batch.count == HTTP_BATCH && (rc = flush(&batch, &dir, timeout))) break;
                continue;
            }
            size_t len = strlen(it->value);
            char *url = malloc(len + 4);
            if (!url) {
                rc = -1;
                break;
            }
            memcpy(url, it->value, len + 1);
            int result = resolve(&dir, note, it->kind == READER_WIKI, url);
            free(url);
            if (result < 0) {
                rc = -1;
                break;
            }
            if (result) {
                printf("%s:%zu: unresolved link [%s]\n", note->path, it->line, it->value);
                dir.broken++;
            }
        }
    }
    if (rc) fprintf(stderr, "Could not scan %s\n", dir.root);
    if (!rc) rc = flush(&batch, &dir, timeout);
    release(dir.notes);
    free(dir.root);
    return rc ? 2 : dir.broken ? 1 : 0;
}
