#include "tabs.h"
#include "core/grow.h"
#include "core/reader.h"
#include "platform/notes.h"
#include <stdlib.h>
#include <string.h>

void buffer_checkpoint(Buffer *b)
{
    xie_undo_checkpoint(&b->doc.history);
    b->entry_anchor = b->doc.anchor;
    b->entry_caret = b->doc.caret;
    b->entry_first = b->first;
}

int buffer_return(Buffer *b, int discard)
{
    Edit *doc = &b->doc;
    xie_undo *u = &doc->history;
    if (discard) {
        if (xie_undo_restore(u, &doc->text)) return -1;
        edit_move(doc, b->entry_anchor, 0);
        edit_move(doc, b->entry_caret, 1);
        b->first = b->entry_first;
        folds_free(&b->folds);
    } else {
        if (!xie_undo_clean(u) && !xie_undo_at_checkpoint(u)) return 0;
        xie_undo_forget(u);
    }
    xie_undo_break(u);
    b->preview_edit = 0;
    b->mode = VIEW_PREVIEW;
    return 1;
}

static void release(Buffer *b)
{
    free(b->file.path);
    xie_buf_free(&b->file.disk);
    folds_free(&b->folds);
    edit_free(&b->doc);
    free(b->query);
    free(b);
}

void tabs_free(Tabs *t)
{
    for (size_t i = 0; i < t->count; i++) release(t->items[i]);
    free(t->items);
    free(t->trail);
    free(t->root);
    *t = (Tabs){0};
}

int tabs_set_root(Tabs *t, const char *path)
{
    if (!path || !*path || !note_directory(path)) return 0;
    char *root = note_absolute(path);
    if (!root) return 0;
    size_t len = strlen(root);
    while (len > 1 && root[len - 1] == '/' && !(len == 3 && root[1] == ':')) root[--len] = 0;
    free(t->root);
    t->root = root;
    return 1;
}

char *tabs_root(const Tabs *t)
{
    return t->root ? note_join("", 0, t->root) : note_root(t->active ? t->active->file.path : NULL);
}

/* Interactive paths follow the explicitly chosen notebook. Command-line
   file arguments are resolved by tabs_open against the process directory. */
char *tabs_path(const Tabs *t, const char *path)
{
    if (!path || !*path) return NULL;
    int absolute = path[0] == '/';
#ifdef _WIN32
    absolute = absolute || path[0] == '\\' || path[1] == ':';
#endif
    if (!t->root || absolute) return note_absolute(path);
    char *joined = note_join(t->root, strlen(t->root), path);
    if (!joined) return NULL;
    char *resolved = note_absolute(joined);
    free(joined);
    return resolved;
}

size_t tabs_index(const Tabs *t)
{
    for (size_t i = 0; i < t->count; i++)
        if (t->items[i] == t->active) return i;
    return t->count;
}

Buffer *tabs_find(const Tabs *t, const char *path)
{
    if (!path) return NULL;
    for (size_t i = 0; i < t->count; i++) {
        Buffer *b = t->items[i];
        if (b->file.path && note_same(b->file.path, path)) return b;
    }
    return NULL;
}

int tabs_visit(Tabs *t, Buffer *target)
{
    if (t->active == target) return 1;
    size_t at = t->visits ? t->current + 1 : 0;
    if (xie_grow((void **)&t->trail, &t->trail_capacity, at + 1, sizeof *t->trail)) return 0;
    if (t->active) {
        xie_undo_break(&t->active->doc.history);
        visit_save(&t->trail[t->current], &t->active->doc, t->active->first);
    }
    t->alternate = t->active;
    t->active = target;
    t->trail[at] = (Visit){.owner = target};
    t->current = at;
    t->visits = at + 1;
    return 1;
}

int tabs_jump(Tabs *t, size_t target)
{
    return visit_jump(&t->trail, &t->trail_capacity, &t->visits, &t->current, &t->active->doc,
                      t->active->first, target);
}

int tabs_history(Tabs *t, int forward)
{
    if (forward ? t->current + 1 >= t->visits : !t->current) return 0;
    xie_undo_break(&t->active->doc.history);
    visit_save(&t->trail[t->current], &t->active->doc, t->active->first);
    if (forward)
        t->current++;
    else
        t->current--;
    /* The last active tab may now be ahead of the history cursor. */
    Buffer *target = t->trail[t->current].owner;
    if (target != t->active) t->alternate = t->active;
    t->active = target;
    visit_restore(&t->trail[t->current], &t->active->doc, &t->active->first);
    return 1;
}

static int verify(Buffer *b, size_t begin, const char *excerpt)
{
    if (!excerpt) return 1;
    size_t len = strlen(excerpt);
    return begin <= b->doc.text.len && len <= b->doc.text.len - begin &&
           !memcmp(b->doc.text.data + begin, excerpt, len);
}

static int open_checked(Tabs *t, const char *path, ViewMode mode, size_t begin, const char *excerpt,
                        int existing)
{
    char *full = path ? note_absolute(path) : NULL;
    if (path && !full) return 0;
    Buffer *b = tabs_find(t, full);
    if (b) {
        free(full);
        return verify(b, begin, excerpt) ? tabs_visit(t, b) : -1;
    }
    if (xie_grow((void **)&t->items, &t->capacity, t->count + 1, sizeof *t->items) ||
        !(b = calloc(1, sizeof *b))) {
        free(full);
        return 0;
    }
    b->file.path = full;
    b->mode = mode;
    int loaded = existing ? storage_reload(&b->file, &b->doc) : storage_load(&b->file, &b->doc);
    int stale = loaded && !verify(b, begin, excerpt);
    if (!loaded || stale || !tabs_visit(t, b)) {
        release(b);
        return stale ? -1 : 0;
    }
    t->items[t->count++] = b;
    t->revision++;
    return 1;
}

int tabs_open(Tabs *t, const char *path, ViewMode mode)
{
    return open_checked(t, path, mode, 0, NULL, 0);
}

int tabs_restore(Tabs *t, const char *path, ViewMode mode)
{
    return open_checked(t, path, mode, 0, NULL, 1);
}

int tabs_tree_open(Tabs *t, const char *path, int keep)
{
    Buffer *old = t->active;
    if (!old || !path) return 0;
    Buffer *alternate = t->alternate;
    size_t count = t->count, index = tabs_index(t);
    /* Load and visit first. A missing file must leave the tab and trail intact.
       An existing target is just a focus change, even in replace mode. */
    if (!tabs_restore(t, path, old->mode)) return 0;
    if (keep || count == t->count || old->from_stdin || old->file.external ||
        !xie_undo_clean(&old->doc.history) ||
        (old->preview_edit && !xie_undo_at_checkpoint(&old->doc.history)))
        return 1;

    t->alternate = alternate;
    t->items[index] = t->active;
    t->count = count;
    visit_remove(t->trail, &t->visits, &t->current, old);
    release(old);
    return 1;
}

int tabs_reference(Tabs *t, const char *path, size_t begin, const char *excerpt, size_t offset)
{
    Buffer *from = t->active;
    int result = open_checked(t, path, t->active->mode, begin, excerpt, 0);
    if (result == 1 && excerpt && from == t->active) return tabs_jump(t, offset);
    if (result == 1 && excerpt) edit_move(&t->active->doc, offset, 0);
    return result;
}

void tabs_close(Tabs *t)
{
    size_t index = tabs_index(t);
    if (index >= t->count) return;
    Buffer *old = t->active;
    /* Closing a background draft temporarily activates it for review only.
       The current trail entry still belongs to the visible tab. */
    int background = t->visits && t->trail[t->current].owner != old;
    if (!background || old == t->alternate) t->alternate = NULL;
    t->count--;
    t->revision++;
    memmove(t->items + index, t->items + index + 1, (t->count - index) * sizeof *t->items);
    visit_remove(t->trail, &t->visits, &t->current, old);
    t->active = t->visits ? t->trail[t->current].owner : NULL;
    if (t->active && !background)
        visit_restore(&t->trail[t->current], &t->active->doc, &t->active->first);
    /* A branch after Back may have dropped every remaining tab from history.
       Closing a tab always leaves at least one allocated trail slot. */
    if (!t->visits && t->count) {
        t->active = t->items[index < t->count ? index : t->count - 1];
        t->trail[0] = (Visit){.owner = t->active};
        t->visits = 1;
    }
    release(old);
}

static const char *follow(Tabs *t, char *url, int wiki, WikiLookup *lookup)
{
    Buffer *from = t->active;
    char *anchor = reader_split_target(url, wiki);
    if (reader_decode(url) || (anchor && reader_decode(anchor)) || strchr(url, ':') ||
        strchr(url, '\\') || *url == '/')
        return "Unsupported link";
    if (*url) {
        /* Append the default extension in a separate buffer: the fragment
           may immediately follow the name in the original link. */
        size_t len = strlen(url);
        char *name = malloc(len + 4);
        if (!name) return "Out of memory";
        memcpy(name, url, len + 1);
        if (wiki && !note_markdown(name)) memcpy(name + len, ".md", 4);
        if (!note_markdown(name)) {
            free(name);
            return "Not a Markdown link";
        }
        const char *base = t->active->file.path;
        const char *sep = base ? strrchr(base, '/') : NULL;
        int bare = wiki && !strchr(name, '/');
        int rooted = wiki && !bare && strncmp(name, "./", 2) && strncmp(name, "../", 3);
        char *root = rooted ? tabs_root(t) : NULL;
        char *path = rooted ? (root ? note_join(root, strlen(root), name) : NULL)
                     : base ? note_join(base, sep ? (size_t)(sep - base) + 1 : 0, name)
                            : tabs_path(t, name);
        free(root);
        free(name);
        if (bare && path && lookup && !tabs_find(t, path) && !note_exists(path)) {
            lookup->path = note_absolute(path);
            free(path);
            if (!lookup->path) return "Cannot resolve link";
            if (anchor && !(lookup->anchor = note_join("", 0, anchor))) {
                free(lookup->path);
                lookup->path = NULL;
                return "Out of memory";
            }
            return NULL;
        }
        int ok = path && tabs_open(t, path, t->active->mode);
        free(path);
        if (!ok) return "Cannot open link";
    }
    return tabs_heading(t, anchor, from == t->active);
}

const char *tabs_heading(Tabs *t, char *anchor, int local)
{
    if (anchor && *anchor) {
        Edit *e = &t->active->doc;
        ReaderOutline outline = {0};
        reader_slug(anchor);
        int found = 0;
        if (!reader_outline(&outline, e->text.data, e->text.len)) {
            for (size_t i = 0; i < outline.count; i++) {
                if (strcmp(outline.items[i].id, anchor)) continue;
                if (local && !tabs_jump(t, outline.items[i].offset)) {
                    reader_outline_free(&outline);
                    return "Out of memory";
                }
                if (!local) edit_move(e, outline.items[i].offset, 0);
                found = 1;
                break;
            }
        }
        reader_outline_free(&outline);
        if (!found) return "Heading not found";
    }
    return NULL;
}

const char *tabs_follow(Tabs *t, const ViewLine *line, size_t cursor, WikiLookup *lookup)
{
    if (line->kind == XIE_BLOCK_CODE) return "No link";
    InlineView tmp = {0};
    const InlineView *rich = &line->rich;
    const char *message = "No link";
    if (line->expanded) {
        if (inline_build(&tmp, line->data, line->length)) return "Cannot read link";
        rich = &tmp;
    }
    for (size_t i = 0; i < rich->nlinks; i++) {
        ViewLink link = rich->links[i];
        if (cursor < line->base + link.start || cursor >= line->base + link.end) continue;
        if (link.footnote) {
            size_t target;
            Edit *doc = &t->active->doc;
            if (view_footnote(doc, line->base + link.start, &target)) {
                message = tabs_jump(t, target) ? NULL : "Out of memory";
            } else
                message = "Footnote target not found";
            break;
        }
        char *url =
            reader_target(t->active->doc.text.data + line->base + link.target, link.target_len);
        if (!url) {
            message = "Out of memory";
            break;
        }
        message = follow(t, url, link.wiki, lookup);
        free(url);
        break;
    }
    inline_free(&tmp);
    return message;
}
