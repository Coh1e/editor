#include "picker.h"
#include "core/grow.h"
#include "core/search_pattern.h"
#include "platform/notes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void picker_free(Picker *p)
{
    changes_close(p->changes);
    repository_free(p->repo);
    free(p->return_path);
    completion_clear(&p->completion);
    free(p->self);
    free(p->lookup.path);
    free(p->lookup.anchor);
    reader_outline_free(&p->outline);
    for (size_t i = 0; i < p->count; i++) {
        free(p->items[i].path);
        free(p->items[i].label);
        free(p->items[i].excerpt);
    }
    for (size_t i = 0; i < p->links.count; i++) free(p->links.items[i]);
    for (size_t i = 0; i < p->links.references; i++) free(p->links.refs[i].context);
    free(p->links.items);
    free(p->links.refs);
    /* Only the event thread retains and releases immutable search snapshots. */
    if (!p->owners || !--*p->owners) {
        for (size_t i = 0; i < p->links.opened; i++) {
            free(p->links.open[i].path);
            free(p->links.open[i].text);
        }
        free(p->links.open);
        free(p->owners);
    }
    free(p->query);
    free(p->items);
    free(p->rows);
    free(p->root);
    *p = (Picker){0};
}

static int append(Picker *p, const char *path, Buffer *tab, int folder)
{
    if (xie_grow((void **)&p->items, &p->capacity, p->count + 1, sizeof *p->items)) return -1;
    char *copy = path ? note_join("", 0, path) : NULL;
    if (path && !copy) return -1;
    p->items[p->count] = (Choice){.path = copy, .tab = tab, .heading = p->count, .folder = folder};
    p->count++;
    return 0;
}

static const char *relative(const Picker *p, const char *path)
{
    size_t n = strlen(p->root);
    if (strncmp(path, p->root, n)) return path;
    if (path[n] == '/') return path + n + 1;
    return n && p->root[n - 1] == '/' ? path + n : path;
}

static int stopped(Picker *p)
{
    return p->links.cancelled && p->links.cancelled(p->links.owner);
}

static int skip_cancelled(const char *path, void *context)
{
    Picker *p = context;
    return stopped(p) ? -1 : repository_state(p->repo, path) == NOTE_IGNORED;
}

static void enter_folder(const char *path, void *context)
{
    Picker *p = context;
    changes_include(p->changes, path, 1);
}

static int collect(const char *path, void *context)
{
    Picker *p = context;
    if (stopped(p)) return -1;
    if (p->kind == FILES && repository_state(p->repo, path) == NOTE_IGNORED) return 0;
    if (p->kind == QUICK) {
        changes_include(p->changes, path, 0);
        for (size_t i = 0; i < p->pinned; i++)
            if (p->items[i].path && !strcmp(p->items[i].path, path)) return 0;
    }
    return append(p, path, NULL, 0);
}

static int directory(const char *path, void *context)
{
    int skip = skip_cancelled(path, context);
    return skip < 0 ? -1 : skip ? 0 : append(context, path, NULL, 1);
}

static int compare(const void *a, const void *b)
{
    const Choice *x = a, *y = b;
    if (x->folder != y->folder) return y->folder - x->folder;
    return strcmp(x->path, y->path);
}

static const char *const shortcuts[] = {
    "F2           Hybrid / Source / Preview",
    "F1 / Ctrl+E  Focus / toggle file tree",
    "Shift+F1     Keyboard help",
    "Ctrl+P       Quick open in project",
    "Ctrl+Shift+P Open tabs (Ctrl+W closes selection)",
    "F9 / F10     Previous / next tab",
    "F11 / F12    Back / forward in history",
    "Ctrl+N / O   New tab / open file or folder",
    "Ctrl+S / F6  Save / save as",
    "Ctrl+W / Q   Close tab / quit",
    "Preview i    Ctrl+W deletes previous word",
    "Ctrl+F / F3  Find / next match (Shift reverses)",
    "Ctrl+L       Go to source line",
    "Ctrl+G       Outline (Tab for anchors)",
    "Ctrl+T       Project search (Tab for paths)",
    "Ctrl+B       Backlinks (Tab for links / graph)",
    "F8           Follow link or open image",
    "Shift+F8     Theme and display settings",
    "F4 / F5      Line numbers / refresh",
    "F7           Toggle Vim mode",
    "Ctrl+Z / Y   Undo / redo",
    "Ctrl+C/X/V   Copy / cut / paste source",
    "Ctrl+U / K   Delete to line start / end",
    "Ctrl+R       Edit table cells in Hybrid",
    "Cells  Ctrl+N/D  Insert / delete row",
    "Cells  Ctrl+G/K  Insert / delete column",
    "Cells  Ctrl+L    Cycle column alignment",
    "Tab          Accept completion or indent",
    "Preview  j/k     Move one row",
    "Preview  d/u     Move half a page",
    "Preview  gg/G    First / last row",
    "Preview  V / y   Select lines / copy",
    "Preview  yy      Copy current line",
    "Preview  i / I   Edit hybrid / source (configurable)",
    "After i / I  Esc then :w :q :wq :q!  Save / return / save and return / discard",
    "Preview  o / f   Outline / anchors",
    "Preview  / / :   Project search / go to line",
    "Preview  n / N   Next / previous match",
    "Preview  T / x   Open tabs / close tab",
    "Tabs     j/k x T /   Move, close, cancel, filter",
    "Preview  H [ ]   Toggle, shrink, grow tree",
    "Search   Ctrl+N/P    Next / previous result",
    "Preview  gt/gT   Next / previous tab",
    "Preview  1-9/0   Tab by number / last tab",
    "Preview  Enter   Fold or expand media / table",
    "Preview  c / ?   Settings / help",
    "Tree     h / l   Collapse / expand or open",
    "Tree     Enter / t   Reuse tab / open new tab",
    "Tree     y / Y   Copy path / name",
    "Tree     c / q   Settings / quit",
    "Tree     r / +/- Side / width"};

const char *picker_label(const Picker *p, size_t row)
{
    Choice c = p->items[p->rows[row]];
    if (p->kind == SHORTCUTS) return shortcuts[c.heading];
    if (p->kind == HEADINGS) return p->outline.items[c.heading].title;
    if (p->kind == ANCHORS) return p->outline.items[c.heading].id;
    if (c.label) return c.label;
    return c.path ? relative(p, c.path) : buffer_name(c.tab);
}

static unsigned lower(unsigned c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int matches(const unsigned char *text, const unsigned char *query)
{
    while (*text && *query) {
        size_t n = 1;
        while ((text[n] & 192) == 128) n++;
        if (lower(*text) == lower(*query) &&
            !strncmp((const char *)text + 1, (const char *)query + 1, n - 1))
            query += n;
        text += n;
    }
    return !*query;
}

void picker_filter(Picker *p, const char *query)
{
    p->first = p->selected = p->visible = 0;
    for (size_t i = 0; i < p->count; i++) {
        if (p->kind >= BACKLINKS && p->kind <= GRAPH) {
            int summary = i >= p->links.references;
            if ((p->kind == GRAPH) != summary) continue;
            if (p->kind == BACKLINKS && p->items[i].outgoing) continue;
        }
        p->rows[p->visible] = i;
        if (p->kind == PROJECT || p->kind == PATHS ||
            matches((const unsigned char *)picker_label(p, p->visible),
                    (const unsigned char *)query))
            p->visible++;
    }
}

void picker_restore(Picker *next, const Picker *old)
{
    if (!next->visible || old->selected >= old->visible) return;
    next->selected = old->selected < next->visible ? old->selected : next->visible - 1;
    Choice a = old->items[old->rows[old->selected]];
    size_t best = SIZE_MAX;
    for (size_t i = 0; i < next->visible; i++) {
        Choice b = next->items[next->rows[i]];
        if (a.path ? !b.path || strcmp(a.path, b.path) : a.tab != b.tab) continue;
        if (next->kind != LINKS && next->kind != BACKLINKS) {
            next->selected = i;
            break;
        }
        Reference *x = &old->links.refs[a.heading], *y = &next->links.refs[b.heading];
        if (x->outgoing != y->outgoing || strcmp(x->context, y->context)) continue;
        size_t distance = x->offset > y->offset ? x->offset - y->offset : y->offset - x->offset;
        if (distance < best) {
            next->selected = i;
            best = distance;
        }
    }
    next->first = old->first < next->selected ? old->first : next->selected;
}

static int add_tab(Picker *p, Buffer *b)
{
    for (size_t i = 0; i < p->count; i++)
        if (p->items[i].tab == b) return 0;
    return append(p, b->file.path, b, 0);
}

/* Bare Wiki jumps need only the matching names. Keep the full scan so a
   newly created duplicate still turns a direct jump into a choice. */
static int target_matches(const Picker *p, const char *path)
{
    const char *name = strrchr(p->lookup.path, '/');
    const char *leaf = strrchr(path, '/');
    return name && leaf && !note_compare_name(leaf + 1, name + 1);
}

static int add_note(const char *path, void *context)
{
    Picker *p = context;
    if (stopped(p)) return -1;
    if (p->kind == TARGETS && (!target_matches(p, path) || repository_prune(p->repo, path, 0)))
        return 0;
    changes_include(p->changes, path, 0);
    Relations *r = &p->links;
    if (xie_grow((void **)&r->items, &r->capacity, r->count + 1, sizeof *r->items)) return -1;
    char *copy = note_join("", 0, path);
    if (!copy) return -1;
    r->items[r->count++] = copy;
    return 0;
}

static int load_note(const char *path, Edit *doc)
{
    Storage file = {.path = (char *)path};
    int ok = storage_load(&file, doc) && file.exists;
    xie_buf_free(&file.disk);
    if (!ok) edit_free(doc);
    return !ok;
}

int picker_snapshot(Picker *p, Tabs *tabs)
{
    Relations *r = &p->links;
    r->root = p->root;
    if (p->kind == FILES) return 1;
    if (p->kind == QUICK) {
        p->pinned = p->count;
        for (size_t i = 0; i < p->count; i++) {
            size_t j = 0;
            while (j < tabs->count && tabs->items[j] != p->items[i].tab) j++;
            if (j == tabs->count) return 0;
            p->items[i].heading = j;
            p->items[i].tab = NULL;
        }
        return 1;
    }
    int search = p->kind == PROJECT || p->kind == PATHS;
    if (p->kind == WIKI && p->query && !*p->query) {
        p->self = note_join("", 0, tabs->active->doc.text.data);
        return p->self != NULL;
    }
    if (search) {
        p->owners = malloc(sizeof *p->owners);
        if (!p->owners) return 0;
        *p->owners = 1;
    }
    r->both = true;

    r->open = calloc(tabs->count, sizeof *r->open);
    if (!r->open) return 0;
    for (size_t i = 0; i < tabs->count; i++) {
        Buffer *b = tabs->items[i];
        if (!b->file.path) continue;
        if ((search || p->kind == WIKI || p->kind == TARGETS) &&
            (relative(p, b->file.path) == b->file.path || !note_markdown(b->file.path)))
            continue;
        if (p->kind == TARGETS && !target_matches(p, b->file.path)) continue;
        Snapshot *copy = &r->open[r->opened++];
        copy->path = note_join("", 0, b->file.path);
        if (!copy->path) return 0;
        if (p->kind != TARGETS && (p->kind != WIKI || p->query)) {
            copy->text = note_join("", 0, b->doc.text.data);
            if (!copy->text) return 0;
        }
        if (b == tabs->active) r->focus = copy->path;
    }
    return search || p->kind == WIKI || p->kind == TARGETS || r->focus != NULL;
}

void picker_bind(Picker *p, Tabs *tabs)
{
    if (p->kind == QUICK) {
        for (size_t i = 0; i < p->pinned; i++) p->items[i].tab = tabs->items[p->items[i].heading];
    } else {
        int related_list = p->kind >= BACKLINKS && p->kind <= GRAPH;
        for (size_t i = 0; i < p->count; i++) {
            Choice *c = &p->items[i];
            if (!related_list || c->open_match) c->tab = tabs_find(tabs, c->path);
        }
    }
    p->links.cache = NULL;
    p->links.owner = NULL;
    p->links.cancelled = NULL;
}

static int by_path(const void *a, const void *b)
{
    const Reference *const *left = a, *const *right = b;
    return strcmp((*left)->path, (*right)->path);
}

/* Keep individual references in source order. The summary follows them,
   so changing projections only refilters rows and never restarts disk I/O. */
static int related(Picker *p)
{
    Relations *r = &p->links;
    if (note_scan_observed(p->root, add_note, skip_cancelled, enter_folder, p) || stopped(p) ||
        relations_inventory(r))
        return 0;
    p->incomplete = relations_scan(r) != 0;
    if (!r->references) return 1;
    Reference **sorted = calloc(r->references, sizeof *sorted);
    if (!sorted) return 0;
    int ok = 0;
    for (size_t i = 0; i < r->references; i++) {
        Reference *ref = sorted[i] = &r->refs[i];
        if (stopped(p) || append(p, ref->path, NULL, 0)) goto done;
        Choice *c = &p->items[i];
        c->outgoing = ref->outgoing;
        const char *name = relative(p, c->path);
        size_t n = strlen(name) + strlen(ref->context) + 48;
        c->label = malloc(n);
        if (!c->label) goto done;
        snprintf(c->label, n, "%s %s  L%zu  %s", ref->outgoing ? "->" : "<-", name, ref->line,
                 ref->context);
    }
    qsort(sorted, r->references, sizeof *sorted, by_path);
    for (size_t i = 0; i < r->references;) {
        if (stopped(p) || append(p, sorted[i]->path, NULL, 0)) goto done;
        Choice *c = &p->items[p->count - 1];
        /* Compare immutable paths once per graph node off the UI thread.
           Only the event thread may resolve a match to a live Buffer. */
        for (size_t j = 0; j < r->opened; j++) {
            if (note_same(r->open[j].path, c->path)) {
                c->open_match = 1;
                break;
            }
        }
        do {
            p->items[sorted[i] - r->refs].open_match = c->open_match;
            if (sorted[i]->outgoing)
                c->outgoing++;
            else
                c->incoming++;
            i++;
        } while (i < r->references && !strcmp(c->path, sorted[i]->path));
        const char *name = relative(p, c->path);
        size_t n = strlen(name) + 64;
        c->label = malloc(n);
        if (!c->label) goto done;
        snprintf(c->label, n, "<-%zu ->%zu  %s", c->incoming, c->outgoing, name);
    }
    ok = 1;
done:
    free(sorted);
    return ok;
}

int picker_prepare(Picker *p, Tabs *tabs, int kind, const char *root)
{
    Picker next = {.kind = kind};
    Buffer *b = tabs->active;
    if (kind == SHORTCUTS) {
        for (size_t i = 0; i < sizeof shortcuts / sizeof *shortcuts; i++)
            if (append(&next, NULL, NULL, 0)) goto fail;
    } else if (kind >= HEADINGS) {
        if (reader_outline(&next.outline, b->doc.text.data, b->doc.text.len)) goto fail;
        for (size_t i = 0; i < next.outline.count; i++)
            if (append(&next, NULL, NULL, 0)) goto fail;
    } else {
        next.root = root ? note_absolute(root) : tabs_root(tabs);
        if (!next.root) goto fail;
        if (kind == OPEN_TABS) {
            for (size_t i = 0; i < tabs->count; i++)
                if (append(&next, tabs->items[i]->file.path, tabs->items[i], 0)) goto fail;
        } else if (kind == QUICK) {
            for (size_t i = tabs->current + 1; i; i--)
                if (add_tab(&next, tabs->trail[i - 1].owner)) goto fail;
            for (size_t i = 0; i < tabs->count; i++)
                if (add_tab(&next, tabs->items[i])) goto fail;
        }
    }
    next.rows = calloc(next.count ? next.count : 1, sizeof *next.rows);
    if (!next.rows) goto fail;
    picker_filter(&next, "");
    if (kind == OPEN_TABS && next.visible) next.selected = tabs_index(tabs);
    picker_free(p);
    *p = next;
    return 1;
fail:
    picker_free(&next);
    return 0;
}

static int search_text(Picker *p, const char *path, const char *text, const SearchPattern *q)
{
    size_t n = q->len, hits = 0, offset = 0, begin = 0, line = 1, matched = 0;
    for (size_t i = 0; text[i]; i++) {
        if (!(i & 4095) && stopped(p)) return 0;
        matched = search_advance(q, matched, (unsigned char)text[i]);
        if (matched == n) {
            if (p->count == 500) {
                p->truncated = 1;
                return 1;
            }
            if (!hits++) offset = i + 1 - n;
            matched = 0;
        }
    }
    if (!hits) return 1;
    if (append(p, path, NULL, 0)) return 0;
    Choice *c = &p->items[p->count - 1];
    const char *name = relative(p, path);
    size_t size = strlen(name) + 96;
    const char *preview = NULL;
    size_t length = 0;
    if (p->kind == PROJECT) {
        for (size_t i = 0; i < offset; i++) {
            if (text[i] == '\n') {
                begin = i + 1;
                line++;
            }
        }
        size_t start = begin;
        /* A single minified line can be megabytes. Keep the match and a
           bounded context on UTF-8 boundaries for both display and validation. */
        if (offset - begin > 24) {
            begin = offset - 24;
            while (((unsigned char)text[begin] & 192) == 128) begin++;
        }
        const char *end = text + offset + n;
        for (size_t tail = 0; tail < 160 && *end && *end != '\n'; tail++) end++;
        while (((unsigned char)*end & 192) == 128) end++;
        size_t len = (size_t)(end - text) - begin;
        c->excerpt = malloc(len + 1);
        if (!c->excerpt) return 0;
        memcpy(c->excerpt, text + begin, len);
        c->excerpt[len] = 0;
        c->begin = begin;
        c->offset = offset;
        /* Keep stale-result validation independent of display preferences.
           Bound extra retained lines across all 500 files, not per file. */
        /* Keep the match intact even for queries longer than the preview.
           Bound the prefix so the hit stays near the start on narrow screens. */
        size_t left = offset, right = offset + n, visible = 0;
        while (left > start && visible < 12) {
            do left--;
            while (left > start && ((unsigned char)text[left] & 192) == 128);
            visible++;
        }
        for (size_t i = offset; i < right && visible < 80; i++)
            if (((unsigned char)text[i] & 192) != 128) visible++;
        while (visible < 80 && text[right] && text[right] != '\n') {
            do right++;
            while (((unsigned char)text[right] & 192) == 128);
            visible++;
        }
        preview = text + left;
        length = right - left;
        if (p->full_line) {
            const char *stop = strchr(text + offset + n, '\n');
            if (!stop) stop = text + offset + n + strlen(text + offset + n);
            size_t bytes = (size_t)(stop - text) - start;
            if (bytes <= 16 * 1024 * 1024 - p->preview_bytes) {
                preview = text + start;
                length = bytes;
                p->preview_bytes += bytes;
            } else
                p->shortened = 1;
        }
        size += length;
    }
    c->label = malloc(size);
    if (!c->label) return 0;
    if (preview) {
        int prefix = snprintf(c->label, size, "%s  x%zu  L%zu  ", name, hits, line);
        if (prefix < 0 || (size_t)prefix >= size - length) return 0;
        memcpy(c->label + prefix, preview, length);
        c->label[prefix + length] = 0;
        c->hit = (size_t)prefix + (size_t)(text + offset - preview);
        c->hit_end = c->hit + n;
    } else
        snprintf(c->label, size, "%s  x%zu", name, hits);
    p->matches += hits;
    return 1;
}

static int search_notes(Picker *p)
{
    Relations *r = &p->links;
    if (!p->query || !*p->query) return 0;
    p->incomplete = note_scan_observed(p->root, add_note, skip_cancelled, enter_folder, p) != 0;
    if (stopped(p) || relations_inventory(r)) return 0;
    /* Reuse the prefix table for all files, including long repeated prefixes. */
    SearchPattern q;
    if (!search_pattern_init(&q, p->query)) return 0;
    int ok = 1;
    for (size_t i = 0; i < r->count && !p->truncated && ok; i++) {
        if (stopped(p)) {
            ok = 0;
            break;
        }
        const char *path = r->items[i], *text = relative(p, path);
        Edit disk = {0};
        if (p->kind == PROJECT) {
            Snapshot *open = relations_snapshot(r, path);
            if (!open && load_note(path, &disk)) {
                p->incomplete = 1;
                continue;
            }
            text = open ? open->text : disk.text.data;
        }
        ok = search_text(p, path, text, &q);
        edit_free(&disk);
    }
    free(q.fallback);
    return ok;
}

static int target_directory(const char *path, void *context)
{
    Picker *p = context;
    if (stopped(p)) return -1;
    if (repository_prune(p->repo, path, 1)) return 0;
    return note_list(path, add_note, target_directory, p);
}

static int wiki_candidates(Picker *p)
{
    Relations *r = &p->links;
    Completion *c = &p->completion;
    if (p->self) return completion_headings(c, "", p->self, strlen(p->self));
    if (p->kind == TARGETS) {
        if (note_list(p->root, add_note, target_directory, p)) return 0;
    } else if (note_scan_observed(p->root, add_note, skip_cancelled, NULL, p))
        return 0;
    if (stopped(p) || relations_inventory(r)) return 0;
    if (p->kind == TARGETS) {
        for (size_t i = 0; i < r->count; i++)
            if (append(p, r->items[i], NULL, 0)) return 0;
        return p->count || !append(p, p->lookup.path, NULL, 0);
    }
    CompletionFiles files = {p->root, r->items, r->count};
    if (!p->query) return completion_prepare(c, &files, r->focus);
    /* The resolver adds the default .md extension in its scratch buffer. */
    size_t n = strlen(p->query);
    char *name = malloc(n + 4);
    if (!name) return 0;
    memcpy(name, p->query, n + 1);
    const char *path = completion_target(&files, r->focus, name);
    free(name);
    if (!path) return 1;
    Snapshot *open = relations_snapshot(r, path);
    Edit disk = {0};
    if (!open && load_note(path, &disk)) return 1;
    const char *text = open ? open->text : disk.text.data;
    int ok = !stopped(p) && completion_headings(c, path, text, strlen(text));
    edit_free(&disk);
    return ok;
}

int picker_scan(Picker *p, int (*cancelled)(void *), void *owner)
{
    p->links.cancelled = cancelled;
    p->links.owner = owner;
    if (!p->changes && p->kind != WIKI && p->kind != TARGETS)
        p->changes = changes_open(p->root, p->kind != FILES);
    if (p->kind != TARGETS && (p->kind != WIKI || !p->self)) p->repo = repository_read(p->root);
    if (stopped(p)) return 0;
    if (p->kind == WIKI) return wiki_candidates(p);
    if (p->kind == FILES) {
        if (note_list(p->root, collect, directory, p)) return 0;
        if (p->count) qsort(p->items, p->count, sizeof *p->items, compare);
    } else if (p->kind == TARGETS) {
        if (!p->lookup.path) return 0;
        p->repo = repository_probe(p->root);
        int ok = wiki_candidates(p);
        /* A unique result opens directly, without rendering a candidate row. */
        if (ok && p->count > 1) {
            for (size_t i = 0; i < p->count; i++)
                p->items[i].state = repository_state(p->repo, p->items[i].path);
        }
        repository_free(p->repo);
        p->repo = NULL;
        if (!ok) return 0;
    } else if (p->kind == QUICK) {
        size_t start = p->count;
        p->incomplete = note_scan_observed(p->root, collect, skip_cancelled, enter_folder, p) != 0;
        if (stopped(p)) return 0;
        if (p->count > start) qsort(p->items + start, p->count - start, sizeof *p->items, compare);
    } else if (p->kind == PROJECT || p->kind == PATHS) {
        if (!search_notes(p)) return 0;
    } else if (!related(p))
        return 0;
    for (size_t i = 0; i < p->count; i++) {
        Choice *c = &p->items[i];
        if (p->kind != TARGETS && c->path)
            c->state = c->folder ? repository_folder(p->repo, c->path)
                                 : repository_state(p->repo, c->path);
    }
    free(p->rows);
    p->rows = calloc(p->count ? p->count : 1, sizeof *p->rows);
    if (!p->rows) return 0;
    picker_filter(p, "");
    return 1;
}

int picker_open(Picker *p, Tabs *tabs, int kind, const char *root)
{
    Picker next = {0};
    if (!picker_prepare(&next, tabs, kind, root)) return 0;
    if (kind >= FILES && kind <= GRAPH) {
        if (!picker_snapshot(&next, tabs) || !picker_scan(&next, NULL, NULL)) {
            picker_free(&next);
            return 0;
        }
        picker_bind(&next, tabs);
    }
    picker_free(p);
    *p = next;
    return 1;
}

/* A positive result commits the jump, zero stays in the browser. */
int picker_enter(Picker *p, Tabs *tabs)
{
    if (p->selected >= p->visible) return 0;
    Choice c = p->items[p->rows[p->selected]];
    if (c.folder || p->kind == SHORTCUTS) return 0;
    if (p->kind >= HEADINGS) {
        return tabs_jump(tabs, p->outline.items[c.heading].offset) ? 1 : -1;
    }
    if (p->kind == PATHS && !c.tab && !note_exists(c.path)) return -2;
    if (p->kind == PROJECT) {
        int ok = tabs_reference(tabs, c.path, c.begin, c.excerpt, c.offset);
        if (ok == 1) edit_move(&tabs->active->doc, c.offset + strlen(p->query), 1);
        return ok < 0 ? -2 : ok ? 1 : -1;
    }
    if (p->kind == BACKLINKS || p->kind == LINKS) {
        Reference *ref = &p->links.refs[c.heading];
        if (!ref->outgoing) {
            int ok = tabs_reference(tabs, c.path, ref->begin, ref->context, ref->offset);
            return ok < 0 ? -2 : ok ? 1 : -1;
        }
    }
    Buffer *from = tabs->active;
    int ok = c.tab ? tabs_visit(tabs, c.tab) : tabs_open(tabs, c.path, tabs->active->mode);
    if (ok && p->kind == TARGETS && tabs_heading(tabs, p->lookup.anchor, from == tabs->active))
        return 2;
    return ok ? 1 : -1;
}

char *picker_parent_path(const Picker *p)
{
    const char *slash = strrchr(p->root, '/');
    if (!slash || !slash[1]) return NULL;
    size_t n = (size_t)(slash - p->root);
    if (!n || p->root[n - 1] == ':') n++;
    char *parent = note_join(p->root, n, "");
    if (parent) parent[n] = 0;
    return parent;
}
