#include <SDL3/SDL.h>
#ifdef XIE_WEB_HEADLESS
/* SDL_RunApp for Emscripten reads the browser URL before calling main. */
#define SDL_MAIN_HANDLED
#endif
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#include <unistd.h>
#include "browser_store.h"
#include "browser_session.h"
#ifdef XIE_BROWSER_DOWNLOAD
#include "browser_download.h"
#endif
static Uint32 paste_event;
#ifdef XIE_BROWSER_IME
#include "browser_ime.h"
static Uint32 ime_event;
static void browser_composition(const char *text, bool commit)
{
    char *copy = SDL_strdup(text);
    SDL_Event ev = {.user = {.type = ime_event, .code = commit, .data1 = copy}};
    if (!copy || !SDL_PushEvent(&ev)) SDL_free(copy);
}
#endif
#ifndef XIE_WEB_HEADLESS
#include <stdlib.h>
#include <emscripten/html5.h>
#include "../../third_party/sokol/clipboard.h"
#include "../../third_party/armchair/copy.h"
#include "xie_cut.h"

EMSCRIPTEN_KEEPALIVE const char *
emscripten_browser_clipboard_detail_copy_return(copy_handler callback, void *data)
{
    return callback(data);
}

static const char *writing_clipboard;
static bool handling_copy;
EM_JS_DEPS(xie_clipboard, "$withStackSave,$stringToNewUTF8,$UTF8ToString")

/* Preserve input ordering. The adapted Sokol listener transfers a malloc
   buffer to the queue, or frees it immediately if queuing fails. */
EMSCRIPTEN_KEEPALIVE void _sapp_emsc_onpaste(char *text)
{
    SDL_Event ev = {.user = {.type = paste_event, .data1 = text}};
    if (!text || !*text || !paste_event || !SDL_PushEvent(&ev)) free(text);
}
#endif
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/edit.h"
#include "core/cell.h"
#include "core/vim.h"
#include "core/grow.h"
#include "core/navigation.h"
#include "core/view.h"
#include "core/reader.h"
#include "platform/notes.h"
#ifndef __EMSCRIPTEN__
#include "platform/atomic_file.h"
#include "platform/fonts.h"
#include "platform/watch.h"
#endif
#include "catalog.h"
#include "completion.h"
#include "tree.h"
#include "session.h"
#include "grid.h"
#include "diagram.h"
#include "core/math_text.h"
#include "picture.h"
#include "highlight.h"
#include "theme.h"

typedef struct {
    size_t start;
    bool shown, dragging;
    float scale, x, y;
} PictureViewer;

typedef struct {
    size_t begin, end;
    Diagram *image;
    int width, height;
} FormulaSpan;

typedef struct {
    size_t start, end, left, right;
    ViewLine *line;
    GridRow *grid;
    size_t part;
    Diagram *diagram;
    size_t math_begin, math_end;
    int hanging;
} Row;

typedef enum { BODY, FIND, OPEN, SAVE_AS, SWITCH, LINE, EX, CELL } Prompt;

typedef struct {
    Edit doc, query;
    Folds folds;
    ViewMode mode;
    size_t first;
    char *path;
    void *disk;
    size_t disk_size;
    bool external, preview_edit, show_matches, blank_after_close;
    size_t entry_anchor, entry_caret, entry_first;
} Tab;

typedef struct {
    Tab *tab;
    const char *path;
    int cost;
    size_t recent;
    Reference *ref;
    size_t incoming, outgoing;
} Choice;

enum { TABLE_OPTION = 5, TREE_WIDTH, TEXT_WIDTH, FORMULA_OPTION, DISPLAY_COUNT };

typedef struct {
    size_t start, end;
} PreeditRange;

typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    TTF_Font *font;
    TTF_Font *heads[6], *styles[4], *emoji[6];
    Edit filename;
    unsigned char *matches;
    size_t match_capacity;
    const ViewLine *matched_line;
    Vim vim;
    bool line_select;
    size_t line_origin, line_cursor;
    char pending_reader;
    char *private_clipboard;
#ifdef __EMSCRIPTEN__
    const char *system_paste;
#endif
    bool modal, picked_input, keep_window;
    enum { KEEP_OPEN, FINISH_EDIT, CLOSE_DOCUMENT } close_after_save;
    Tab *closing;
    int close_choice;
    Tab *tab, *alternate, **tabs;
    Visit *trail;
    bool picker;
    size_t picked_tab, picker_count, picker_capacity, *picker_rows;
    size_t ntabs, tabs_cap, visits, trail_cap, current;
    Catalog catalog;
    Completion completion;
    Tree tree;
    bool rewatch;
#ifndef __EMSCRIPTEN__
    Watch *watch;
    Uint32 disk_event;
    Tree update;
    Catalog refreshed;
    Uint64 request, refreshing;
    bool watching_links, links_dirty, reconcile_links;
#endif
    char *pending_path, *fragment;
    const char *root;
    char *folder;
    char *session_root, *session_path;
    const char *session_dir;
    bool ephemeral;
    Choice *choices;
    size_t results, choice_cap, selected;
    View view;
    Grid grid;
    Pictures diagrams;
    PictureViewer viewer;
    Highlight highlight;
    bool themes, temporary_settings, right_tree, options, help;
    int option, help_first, help_count, body_width;
    xie_buffer panel_query;
    char *panel_ime;
    bool panel_typing;
    int text_width;
    bool compact;

    int draft[DISPLAY_COUNT];
    int previous_theme;
    FormulaSpan *formulas;
    size_t nformulas, formula_capacity;
    bool diagram_error;
    const char *font_path;
    bool table, table_g;
    size_t table_header, table_top;
    int table_x;
    Row *rows;
    size_t count, capacity;
    int width, height, margin, step, page;
    Prompt prompt;
    TableEdit cell;
    Grid draft_grid;
    bool drag, layout, follow, quit, graph, media_ready;
    int wheel_region;
    double wheel_rest, wheel_x_rest;
    bool anchor_click;
    size_t anchor_pos;
    bool global, paths, full_line, search_from_tree;
    ReaderOutline outline;
    size_t *headings, heading_cap;
    bool show_outline, anchors, numbers, center;
    int gutter;
    char *composition;
    PreeditRange input_range, panel_range;
    const char *capture;
    const char *notice;
#ifdef __EMSCRIPTEN__
    bool loading, storage, repaint;
    BrowserSession session;
    Uint64 session_due;
    Tab *saving;
    char *saving_path;
    void *saving_disk;
    size_t saving_size;
    size_t saving_anchor, saving_caret, saving_first;
    unsigned long long saving_id, saving_boundary;
#endif
} Desktop;

static Theme theme;
static SDL_Color ink, accent, paper;
static bool theme_dirty, theme_chosen;

static void apply_theme(int index)
{
    theme = theme_get(index);
    ink = theme.ink;
    accent = theme.accent;
    paper = theme.paper;
    theme_dirty = true;
}

static void restore_theme(int index)
{
    if (!theme_chosen) apply_theme(index);
}

static Edit *active(Desktop *d)
{
    if (d->prompt == CELL) return &d->cell.field;
    if (d->prompt == FIND) return &d->tab->query;
    return d->prompt == BODY ? &d->tab->doc : &d->filename;
}

static void reader_reset(Desktop *d)
{
    d->line_select = false;
    d->pending_reader = 0;
}

static bool copy_range(Desktop *d, const char *start, size_t length)
{
    char *text = SDL_strndup(start, length);
    if (!text) return false;
#ifdef __EMSCRIPTEN__
#ifndef XIE_WEB_HEADLESS
    if (!handling_copy) {
        writing_clipboard = text;
        sapp_js_write_clipboard(text);
        writing_clipboard = NULL;
    } else
        writing_clipboard = text;
#endif
    SDL_free(d->private_clipboard);
    d->private_clipboard = text;
    return true;
#else
    if (d->temporary_settings) {
        SDL_free(d->private_clipboard);
        d->private_clipboard = NULL;
        /* The dummy backend has a private clipboard, safe for an end-to-end
           round trip. Never overwrite the user's clipboard in a smoke test. */
        if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "dummy")) {
            d->private_clipboard = text;
            return true;
        }
    }
    bool ok = SDL_SetClipboardText(text);
    if (ok && d->temporary_settings) {
        d->private_clipboard = SDL_GetClipboardText();
        ok = d->private_clipboard && !strcmp(text, d->private_clipboard);
    }
    SDL_free(text);
    return ok;
#endif
}

static void end_preview_edit(Tab *t)
{
    if (!t->preview_edit) return;
    xie_undo_forget(&t->doc.history);
    t->preview_edit = false;
}

static void preview_checkpoint(Tab *t)
{
    xie_undo_checkpoint(&t->doc.history);
    t->entry_anchor = t->doc.anchor;
    t->entry_caret = t->doc.caret;
    t->entry_first = t->first;
}

static void return_preview(Desktop *d, bool discard)
{
    Tab *t = d->tab;
    Edit *e = &t->doc;
    if (discard) {
        if (e->history.checkpoint.active) {
            if (xie_undo_restore(&e->history, &e->text)) {
                d->notice = "Cannot restore draft";
                return;
            }
        } else {
            /* Browser edits may have branched away from an in-flight save. */
            Edit saved;
            if (!t->disk || edit_init(&saved, t->disk, t->disk_size)) {
                d->notice = "Cannot restore saved note";
                return;
            }
            edit_free(e);
            *e = saved;
        }
        edit_move(e, t->entry_anchor, 0);
        edit_move(e, t->entry_caret, 1);
        t->first = t->entry_first;
        folds_free(&t->folds);
    } else if (!xie_undo_clean(&e->history) && !xie_undo_at_checkpoint(&e->history)) {
        d->notice = "Unsaved changes. Use :w or :q!";
        return;
    }
    end_preview_edit(t);
    xie_undo_break(&e->history);
    t->mode = VIEW_PREVIEW;
    d->layout = true;
    d->follow = !discard;
    d->center = false;
    completion_clear(&d->completion);
}

static void set_modal(Desktop *d, bool enabled)
{
    if (enabled) {
        for (size_t i = 0; i < d->ntabs; i++) end_preview_edit(d->tabs[i]);
        d->close_after_save = KEEP_OPEN;
    }
    vim_reset(&d->vim);
    reader_reset(d);
    d->modal = enabled;
    completion_clear(&d->completion);
    if (d->tab) xie_undo_break(&d->tab->doc.history);
    d->notice = enabled ? "Vim enabled" : "Vim disabled";
}

#ifdef __EMSCRIPTEN__
static void input_restored(void *context, void *bytes, int n)
{
    Desktop *d = context;
    if (!d->picked_input && n == 1 && *(Uint8 *)bytes == 1) {
        set_modal(d, true);
        d->repaint = true;
    }
}

static void input_failed(void *context)
{
    Desktop *d = context;
    d->notice = "Cannot save input preference";
    d->repaint = true;
}
#endif

static void input_preference(Desktop *d, bool store)
{
    if (store) d->picked_input = true;
    if (d->temporary_settings) return;
#ifdef __EMSCRIPTEN__
    Uint8 value = d->modal;
    if (store)
        emscripten_idb_async_store("xie-notes", "vim-1", &value, 1, d, NULL, input_failed);
    else
        emscripten_idb_async_load("xie-notes", "vim-1", d, input_restored, NULL);
#else
    char *dir = SDL_GetPrefPath("xie", "desktop"), *path = NULL;
    if (dir && SDL_asprintf(&path, "%svim.txt", dir) >= 0) {
        if (store) {
            if (!SDL_SaveFile(path, d->modal ? "1" : "0", 1))
                d->notice = "Cannot save input preference";
        } else {
            char *value = SDL_LoadFile(path, NULL);
            if (value && !strcmp(value, "1")) set_modal(d, true);
            SDL_free(value);
        }
    }
    SDL_free(path);
    SDL_free(dir);
#endif
}

static void focus_tree(Desktop *d, bool focus)
{
    if (focus) reader_reset(d);
    d->tree.focused = focus;
    d->tree.pending_g = false;
    if (focus) {
        completion_clear(&d->completion);
        d->prompt = BODY;
        d->drag = false;
        SDL_StopTextInput(d->window);
    } else
        SDL_StartTextInput(d->window);
}

static void refresh_tree(Desktop *d)
{
    d->rewatch = true;
#ifndef __EMSCRIPTEN__
    tree_free(&d->update);
#endif
    if (!tree_scan(&d->tree, d->tab->path, d->root)) d->notice = "Cannot scan notes";
}

static bool inside_root(const char *path, const char *root);

static bool start_into(Desktop *d, Catalog *target, int links)
{
    if (!links) return catalog_start(target, d->tab->path, d->root, NULL, 0, false);
    Snapshot *open = calloc(d->ntabs, sizeof(*open));
    char *root = d->root ? note_absolute(d->root) : note_root(d->tab->path);
    size_t count = 0;
    if (!root || !open) goto fail;
    for (size_t i = 0; i < d->ntabs; i++) {
        Tab *tab = d->tabs[i];
        if (!tab->path || !inside_root(tab->path, root)) continue;
        Snapshot *s = &open[count++];
        s->path = note_absolute(tab->path);
        s->text = SDL_strdup(tab->doc.text.data);
        if (!s->path || !s->text) goto fail;
    }
    bool started =
        catalog_start(target, links == 3 ? NULL : d->tab->path, root, open, count, links == 2);
    free(root);
    return started;
fail:
    free(root);
    for (size_t i = 0; i < count; i++) {
        free(open[i].path);
        SDL_free(open[i].text);
    }
    free(open);
    return false;
}

static bool start_catalog(Desktop *d, int links, const char *target)
{
#ifndef __EMSCRIPTEN__
    d->request++;
    d->links_dirty = false;
    if (links == 1 || links == 2) {
        d->rewatch = true;
        d->reconcile_links = true;
    }
#endif
    if (target) return catalog_lookup(&d->catalog, d->tab->path, d->root, target);
    return start_into(d, &d->catalog, links);
}

static void ask_target(Desktop *d, Prompt prompt, int links, const char *target)
{
    d->close_after_save = KEEP_OPEN;
    reader_reset(d);
    if (d->modal && d->vim.mode != VIM_INSERT) vim_reset(&d->vim);
    d->search_from_tree = d->tree.focused && prompt == SWITCH && links == 3;
    if (d->tree.focused) focus_tree(d, false);
    completion_clear(&d->completion);
    d->graph = false;
    d->global = links == 3;
    d->show_outline = links == 4 || links == 5;
    d->anchors = links == 5;
    reader_outline_free(&d->outline);
    d->paths = false;
    SDL_free(d->fragment);
    d->fragment = NULL;
    free(d->pending_path);
    d->pending_path = NULL;
    if (prompt == OPEN || prompt == SAVE_AS || prompt == SWITCH || prompt == LINE || prompt == EX) {
        Edit next;
        const char *path =
            (prompt == OPEN || prompt == SAVE_AS) && d->tab->path ? d->tab->path : "";
        if (edit_init(&next, path, strlen(path))) return;
        edit_free(&d->filename);
        d->filename = next;
        if (prompt == SWITCH) {
            d->selected = d->results = 0;
            if (d->show_outline) {
                Edit *doc = &d->tab->doc;
                if (reader_outline(&d->outline, doc->text.data, doc->text.len) ||
                    (d->outline.count && xie_grow((void **)&d->headings, &d->heading_cap,
                                                  d->outline.count, sizeof(size_t)))) {
                    d->notice = "Cannot read headings";
                    d->prompt = BODY;
                    return;
                }
                for (size_t i = 0; i < d->outline.count; i++)
                    if (d->outline.items[i].offset <= doc->caret) d->selected = i;
            } else if (!start_catalog(d, links, target)) {
                d->notice = "Scan failed";
                d->prompt = BODY;
                if (d->search_from_tree) focus_tree(d, true);
                return;
            }
        }
    }
    d->prompt = prompt;
    d->drag = false;
    Edit *e = active(d);
    edit_move(e, 0, 0);
    edit_move(e, e->text.len, 1);
}

static void ask_mode(Desktop *d, Prompt prompt, int links)
{
    ask_target(d, prompt, links, NULL);
}

static void ask(Desktop *d, Prompt prompt)
{
    ask_mode(d, prompt, 0);
}

static void free_tab(Tab *tab)
{
#ifdef __EMSCRIPTEN__
    browser_discard_image(tab, NULL);
#endif
    SDL_free(tab->path);
    SDL_free(tab->disk);
    folds_free(&tab->folds);
    edit_free(&tab->doc);
    edit_free(&tab->query);
    free(tab);
}

/* Called after the tab list has been updated. Application teardown and
   failed opens have no surviving drafts to adopt a pending import. */
static void retire_tab(Desktop *d, Tab *tab)
{
#ifdef __EMSCRIPTEN__
    for (size_t i = 0; i < d->ntabs; i++) {
        Tab *other = d->tabs[i];
        browser_retain_images(tab, other, other->doc.text.data, other->doc.text.len);
    }
#else
    (void)d;
#endif
    free_tab(tab);
}

static size_t tab_number(const Desktop *d)
{
    for (size_t i = 0; i < d->ntabs; i++)
        if (d->tabs[i] == d->tab) return i;
    return d->ntabs;
}

static const char *basename_of(const char *path);

static Tab *find_tab(const Desktop *d, const char *path)
{
    if (!path) return NULL;
#ifdef __EMSCRIPTEN__
    if (d->saving) {
        const char *name = !strncmp(path, "/notes/", 7) ? path + 7 : path;
        if (!strcmp(name, basename_of(d->saving_path))) return d->saving;
    }
#endif
    for (size_t i = 0; i < d->ntabs; i++)
        if (d->tabs[i]->path && note_same(d->tabs[i]->path, path)) return d->tabs[i];
    return NULL;
}

static void activate(Desktop *d, Tab *next)
{
    vim_reset(&d->vim);
    reader_reset(d);
    d->close_after_save = KEEP_OPEN;
    d->table = false;
    d->viewer = (PictureViewer){0};
    if (d->tree.focused) focus_tree(d, false);
    if (d->tree.shown) tree_reveal(&d->tree, next->path);
    completion_clear(&d->completion);
    if (d->tab) xie_undo_break(&d->tab->doc.history);
    SDL_free(d->composition);
    d->composition = NULL;
    if (next != d->tab) d->alternate = d->tab;
    d->picker = false;
    d->tab = next;
    d->wheel_region = 0;
    d->prompt = BODY;
    d->drag = d->follow = false;
    d->layout = true;
    d->notice = NULL;
    SDL_SetWindowTitle(d->window, next->path ? next->path : "xie");
}

static bool visit(Desktop *d, Tab *next)
{
    if (next != d->tab) {
        size_t index = d->visits ? d->current + 1 : 0;
        if (xie_grow((void **)&d->trail, &d->trail_cap, index + 1, sizeof *d->trail)) return false;
        if (d->visits && d->trail[d->current].owner == d->tab)
            visit_save(&d->trail[d->current], &d->tab->doc, d->tab->first);
        d->trail[index] = (Visit){.owner = next};
        d->current = index;
        d->visits = index + 1;
    }
    activate(d, next);
    return true;
}

static void navigate(Desktop *d, bool forward)
{
    if (forward ? d->current + 1 >= d->visits : !d->current) return;
    visit_save(&d->trail[d->current], &d->tab->doc, d->tab->first);
    if (forward)
        d->current++;
    else
        d->current--;
    Visit *entry = &d->trail[d->current];
    activate(d, entry->owner);
    visit_restore(entry, &d->tab->doc, &d->tab->first);
    d->center = false;
}

static bool move_target(Desktop *d, size_t offset, bool local)
{
    if (!local)
        edit_move(&d->tab->doc, offset, 0);
    else if (!visit_jump(&d->trail, &d->trail_cap, &d->visits, &d->current, &d->tab->doc,
                         d->tab->first, offset)) {
        d->notice = "Out of memory";
        return false;
    }
    return true;
}

static bool read_doc(Tab *tab, const char *path)
{
    size_t n = 0;
    void *bytes = path ? SDL_LoadFile(path, &n) : NULL;
    if (!bytes && path && note_exists(path)) return false;
    Edit next;
    if (edit_init(&next, bytes ? bytes : "", n)) {
        SDL_free(bytes);
        return false;
    }
    char *copy = path ? SDL_strdup(path) : NULL;
    if (path && !copy) {
        edit_free(&next);
        SDL_free(bytes);
        return false;
    }
    SDL_free(tab->path);
    SDL_free(tab->disk);
    folds_free(&tab->folds);
    edit_free(&tab->doc);
    tab->doc = next;
    tab->path = copy;
    tab->disk = bytes;
    tab->disk_size = n;
    tab->external = false;
    tab->first = 0;
    if (tab->preview_edit) preview_checkpoint(tab);
    return true;
}

static bool load_tab(Desktop *d, const char *path, ViewMode mode, bool require_file, bool replace)
{
    Tab *old = d->tab, *alternate = d->alternate;
    size_t index = replace ? tab_number(d) : d->ntabs;
    if (!replace && xie_grow((void **)&d->tabs, &d->tabs_cap, index + 1, sizeof(Tab *)))
        return false;
    Tab *next = calloc(1, sizeof *next);
    if (!next) return false;
    next->mode = mode;
    /* A stale tree entry must not turn into an empty buffer. Prepare both
       the document and the new visit before retiring the previous tab. */
    if (edit_init(&next->query, "", 0) || !read_doc(next, path) || (require_file && !next->disk) ||
        !visit(d, next)) {
        free_tab(next);
        return false;
    }
    d->tabs[index] = next;
    if (replace) {
        visit_remove(d->trail, &d->visits, &d->current, old);
        d->alternate = alternate == old ? NULL : alternate;
        retire_tab(d, old);
    } else
        d->ntabs++;
    d->rewatch = true;
    return true;
}

static bool open_doc(Desktop *d, const char *path)
{
    Tab *tab = find_tab(d, path);
    return tab ? visit(d, tab) : load_tab(d, path, VIEW_HYBRID, false, false);
}

static bool store_project(Desktop *d)
{
    if (!d->session_path) return true;
    Session s = {.width = d->tree.preferred,
                 .tree = d->tree.shown,
                 .full_line = d->full_line,
                 .right = d->right_tree,
                 .numbers = d->numbers};
    s.text_width = d->text_width;
    s.formula_mode = d->diagrams.formula_mode;
    s.compact = d->compact;
    s.tabs = calloc(d->ntabs ? d->ntabs : 1, sizeof(SessionTab));
    if (!s.tabs) return false;
    bool ok = true;
    for (size_t i = 0; i < d->ntabs; i++) {
        Tab *t = d->tabs[i];
        if (!t->path || !t->disk || !note_markdown(t->path) ||
            !inside_root(t->path, d->session_root))
            continue;
        char *full = note_absolute(t->path);
        if (!full) {
            ok = false;
            break;
        }
        const char *rel = full + strlen(d->session_root);
        if (*rel == '/') rel++;
        char *copy = note_join("", 0, rel);
        free(full);
        if (!copy) {
            ok = false;
            break;
        }
        if (t == d->tab) s.current = s.count;
        s.tabs[s.count++] = (SessionTab){copy, t->doc.anchor, t->doc.caret, t->first, t->mode};
    }
    s.blank = !s.count && d->tab && !d->tab->path && d->tab->blank_after_close;
    if (ok) ok = session_save(d->session_path, d->session_root, &s);
    session_free(&s);
    return ok;
}

static void load_project(Desktop *d)
{
    if (d->ephemeral || !d->root) return;
    char *root = note_absolute(d->root);
    if (!root) return;
    size_t n = strlen(root);
    while (n > 1 && root[n - 1] == '/' && root[n - 2] != ':') root[--n] = 0;
    if (d->session_root && note_same(root, d->session_root)) {
        free(root);
        return;
    }
    free(d->session_root);
    free(d->session_path);
    d->session_root = root;
    char *pref = d->session_dir ? NULL : SDL_GetPrefPath("xie", "desktop");
    const char *dir = d->session_dir ? d->session_dir : pref;
    d->session_path = dir ? session_file(dir, root) : NULL;
    SDL_free(pref);
    if (!d->session_path) {
        d->notice = "Session storage unavailable";
        return;
    }
    Session s = {0};
    if (!session_load(d->session_path, root, &s)) {
        if (note_exists(d->session_path)) {
            d->notice = "Cannot read saved session";
            free(d->session_path);
            d->session_path = NULL;
        }
        return;
    }
    d->tree.preferred = s.width;
    d->text_width = s.text_width;
    d->diagrams.formula_mode = s.formula_mode;
    d->compact = s.compact;
    d->tree.shown = s.tree;
    d->full_line = s.full_line;
    d->right_tree = s.right;
    d->numbers = s.numbers;
    Tab *current = NULL;
    size_t skipped = 0;
    for (size_t i = 0; i < s.count; i++) {
        SessionTab *t = &s.tabs[i];
        char *path = note_join(root, n, t->path);
        SDL_PathInfo info;
        if (!path || !inside_root(path, root) || !SDL_GetPathInfo(path, &info) ||
            info.type != SDL_PATHTYPE_FILE) {
            free(path);
            skipped++;
            continue;
        }
        Tab *tab = find_tab(d, path);
        if (!tab && open_doc(d, path)) {
            tab = d->tab;
            tab->mode = t->mode;
            tab->first = t->first;
            edit_move(&tab->doc, t->anchor, 0);
            edit_move(&tab->doc, t->caret, 1);
        }
        if (!tab) skipped++;
        if (i == s.current) current = tab;
        free(path);
    }
    if (current) visit(d, current);
    if (s.blank && d->keep_window && !d->tab && open_doc(d, NULL)) d->tab->blank_after_close = true;
    if (skipped) d->notice = "Some saved notes are unavailable";
    session_free(&s);
}

static bool open_path(Desktop *d, const char *path)
{
    SDL_PathInfo info;
    if (!path || !SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_DIRECTORY)
        return open_doc(d, path);
    char *root = note_absolute(path);
    if (!root) return false;
    if (!store_project(d)) SDL_Log("Could not save previous session");
    free(d->folder);
    d->root = d->folder = root;
    d->tree.shown = true;
    d->layout = true;
    d->prompt = BODY;
    load_project(d);
    focus_tree(d, d->tree.shown);
    if (d->tree.shown) refresh_tree(d);
    return true;
}

static void close_tab(Desktop *d);

static int saved_close_action(const Desktop *d, const Tab *saved)
{
    if (d->tab != saved || d->closing || d->prompt != BODY || (d->composition && *d->composition) ||
        !xie_undo_clean(&saved->doc.history))
        return KEEP_OPEN;
    return d->close_after_save;
}

#ifdef __EMSCRIPTEN__
static unsigned long long history_position(const Tab *t)
{
    const xie_undo *history = &t->doc.history;
    return history->cursor ? history->actions[history->cursor - 1].id : 0;
}

static void browser_written(void *context, BrowserResult result)
{
    Desktop *d = context;
    Tab *t = d->saving;
    d->repaint = true;
    if (result == STORE_FAILED || result == STORE_STALE) {
        SDL_free(d->saving_path);
        SDL_free(d->saving_disk);
        d->saving_path = NULL;
        d->saving_disk = NULL;
        d->close_after_save = KEEP_OPEN;
        d->saving = NULL;
        d->notice = result == STORE_STALE ? "Workspace changed. Copy drafts before reload"
                                          : "Browser save failed";
        return;
    }
    bool added = !t->disk || !t->path || strcmp(t->path, d->saving_path);
    SDL_free(t->path);
    SDL_free(t->disk);
    t->path = d->saving_path;
    t->disk = d->saving_disk;
    t->disk_size = d->saving_size;
    t->external = false;
    d->saving_path = NULL;
    d->saving_disk = NULL;
    if (d->tab == t) SDL_SetWindowTitle(d->window, t->path);
    t->doc.history.save_id = d->saving_id;
    if (t->preview_edit) {
        xie_undo_checkpoint_saved(&t->doc.history, d->saving_boundary);
        t->entry_anchor = d->saving_anchor;
        t->entry_caret = d->saving_caret;
        t->entry_first = d->saving_first;
    }
    int close = saved_close_action(d, t);
    bool finish = close == FINISH_EDIT && t->preview_edit;
    d->close_after_save = KEEP_OPEN;
    d->saving = NULL;
    if (result == STORE_RELOAD) {
        d->storage = false;
        d->notice = "Saved in browser. Reload before saving again";
        return;
    }
    if (added && d->tree.shown) refresh_tree(d);
    d->notice = "Saved in browser";
    d->session_due = SDL_GetTicks() + 1;
    if (close && finish)
        return_preview(d, false);
    else if (close)
        close_tab(d);
}

static bool save_browser(Desktop *d, const char *path)
{
    if (!d->storage || d->saving) {
        d->notice = d->saving ? "Saving..." : "Storage unavailable";
        return false;
    }
    const char *name = !strncmp(path, "/notes/", 7) ? path + 7 : path;
    if (strpbrk(name, "/\\:") || !note_markdown(name)) {
        d->notice = "Use a Markdown filename";
        return false;
    }
    xie_buffer out = {0};
    d->notice = "Browser save failed";
    if (edit_encode(&d->tab->doc, &out)) {
        xie_buf_free(&out);
        return false;
    }
    d->saving = d->tab;
    d->saving_anchor = d->tab->doc.anchor;
    d->saving_caret = d->tab->doc.caret;
    d->saving_first = d->tab->first;
    d->saving_path = SDL_strdup(path);
    d->saving_disk = SDL_malloc(out.len + 1);
    d->saving_size = out.len;
    if (d->saving_disk) memcpy(d->saving_disk, out.data, out.len + 1);
    xie_buf_free(&out);
    xie_undo *history = &d->tab->doc.history;
    xie_undo_break(history);
    d->saving_id = history_position(d->tab);
    d->saving_boundary = history->next_id;
    d->notice = "Saving...";
    if (d->saving_path && d->saving_disk &&
        browser_store(name, d->saving_disk, d->saving_size, d, browser_written))
        return true;
    browser_written(d, STORE_FAILED);
    return false;
}
#endif

#ifndef __EMSCRIPTEN__
/* Keep the bytes seen at confirmation alive until the temporary file is closed.
 * A second external edit invalidates even an explicit overwrite decision. */
static bool publish_note(const char *temp, const char *path, const void *expected, size_t size)
{
    if (!expected) return atomic_replace_file(temp, path, 0);
    size_t n = 0;
    void *current = SDL_LoadFile(path, &n);
    bool same = current && n == size && !memcmp(current, expected, n);
    SDL_free(current);
    return same && atomic_replace_file(temp, path, 1);
}
#endif

static bool save_document(Desktop *d, bool new_path)
{
#ifdef __EMSCRIPTEN__
    if (!d->storage || d->saving) {
        d->notice = d->saving ? "Saving..." : "Storage unavailable";
        return false;
    }
#endif
    if (!d->tab->path) {
        ask(d, SAVE_AS);
        return false;
    }
    size_t n = 0;
    void *bytes = SDL_LoadFile(d->tab->path, &n);
    bool conflict = !!bytes != !!d->tab->disk || n != d->tab->disk_size ||
                    (bytes && memcmp(bytes, d->tab->disk, n)) ||
                    (!bytes && note_exists(d->tab->path));
    if (conflict && new_path) {
        SDL_free(bytes);
        d->notice = "Choose a new filename";
        return false;
    }
    if (conflict) {
        static const SDL_MessageBoxButtonData buttons[] = {
            {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"},
            {0, 1, "Reload from disk"},
            {0, 2, "Overwrite"}};
        SDL_MessageBoxData box = {
            SDL_MESSAGEBOX_WARNING, d->window, "xie", "File changed on disk", 3, buttons, NULL};
        int action = 0;
        if (!SDL_ShowMessageBox(&box, &action)) action = 0;
        if (action != 2) SDL_free(bytes);
        if (action == 1) {
            if (!note_exists(d->tab->path) || !read_doc(d->tab, d->tab->path)) return false;
            d->rewatch = true;
            activate(d, d->tab);
            return true;
        }
        if (action != 2) return false;
    }
#ifdef __EMSCRIPTEN__
    SDL_free(bytes);
    return save_browser(d, d->tab->path);
#else
    xie_buffer out = {0};
    char *temp = NULL;
    bool ok = false;
    d->notice = "Save failed";
    if (edit_encode(&d->tab->doc, &out)) goto done;
    void *saved = SDL_malloc(out.len + 1);
    if (!saved) goto done;
    memcpy(saved, out.data, out.len + 1);
    if (SDL_asprintf(&temp, "%s.xie-%llu.tmp", d->tab->path,
                     (unsigned long long)SDL_GetTicksNS()) >= 0) {
        FILE *f = note_create(temp);
        if (f) {
            ok = fwrite(out.data, 1, out.len, f) == out.len;
            if (fclose(f)) ok = false;
            if (ok) ok = publish_note(temp, d->tab->path, bytes, n);
            if (!ok) atomic_discard_temp(temp);
        }
    }
    if (ok) {
        /* Saving replaces the watcher, which may discard our own rename event. */
        if (d->tree.shown && d->tree.files.root && !tree_scan(&d->update, NULL, d->tree.files.root))
            SDL_Log("Cannot refresh notes after save");
        SDL_free(d->tab->disk);
        d->tab->disk = saved;
        d->tab->disk_size = out.len;
        d->tab->external = false;
        d->rewatch = true;
        xie_undo_mark_saved(&d->tab->doc.history);
        if (d->tab->preview_edit) preview_checkpoint(d->tab);
        d->notice = "Saved";
    } else {
        SDL_free(saved);
    }
done:
    SDL_free(bytes);
    SDL_free(temp);
    xie_buf_free(&out);
    return ok;
#endif
}

static bool save(Desktop *d)
{
    return save_document(d, false);
}

static bool save_as(Desktop *d, const char *path)
{
    Tab *owner = find_tab(d, path);
    if (owner == d->tab) return save(d);
    if (owner || note_exists(path)) {
        d->notice = "Choose a new filename";
        return false;
    }
#ifdef __EMSCRIPTEN__
    return save_browser(d, path);
#else
    char *copy = SDL_strdup(path);
    if (!copy) return false;
    char *before = d->tab->path;
    void *disk = d->tab->disk;
    size_t size = d->tab->disk_size;
    d->tab->disk = NULL;
    d->tab->disk_size = 0;
    d->tab->path = copy;
    if (save_document(d, true)) {
        SDL_SetWindowTitle(d->window, d->tab->path);
        SDL_free(before);
        SDL_free(disk);
        return true;
    }
    SDL_free(copy);
    d->tab->path = before;
    d->tab->disk = disk;
    d->tab->disk_size = size;
    return false;
#endif
}

static bool may_leave(Desktop *d)
{
#ifdef __EMSCRIPTEN__
    if (d->saving == d->tab) return false;
#endif
    if (!d->tab->external && xie_undo_clean(&d->tab->doc.history)) return true;
    static const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"},
        {0, 1, "Discard"},
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 2, "Save"}};
    const char *title = d->tab->path ? d->tab->path : "Untitled";
    SDL_MessageBoxData box = {
        SDL_MESSAGEBOX_WARNING, d->window, title, "Keep your changes?", 3, buttons, NULL};
    int action = 0;
    if (!SDL_ShowMessageBox(&box, &action)) return false;
    if (action == 1) return true;
    if (action != 2 || !save(d)) return false;
#ifdef __EMSCRIPTEN__
    /* The IndexedDB completion callback still owns a reference to this tab. */
    return !d->saving;
#else
    return true;
#endif
}

static void remove_tab_at(Desktop *d, size_t index)
{
    if (d->ntabs == 1) {
        if (!d->keep_window)
            d->quit = true;
        else if (!load_tab(d, NULL, VIEW_HYBRID, false, true))
            d->notice = "Cannot create blank document";
        else
            d->tab->blank_after_close = true;
        return;
    }
    Tab *removed = d->tabs[index];
    memmove(d->tabs + index, d->tabs + index + 1, (d->ntabs - index - 1) * sizeof(Tab *));
    d->ntabs--;
    d->rewatch = true;
    /* Keep only live visits. Closing a tab must never resurrect its buffer. */
    bool closing_current = d->visits && d->trail[d->current].owner == removed;
    visit_remove(d->trail, &d->visits, &d->current, removed);
    if (removed != d->tab) {
        /* Do not reset the active selection, Vim mode or composition. */
        if (d->alternate == removed) d->alternate = NULL;
        if (d->ntabs == 1) d->layout = true;
        retire_tab(d, removed);
        return;
    }
    if (d->visits) {
        Visit *entry = &d->trail[d->current];
        activate(d, entry->owner);
        if (closing_current) visit_restore(entry, &d->tab->doc, &d->tab->first);
    } else
        visit(d, d->tabs[SDL_min(index, d->ntabs - 1)]);
    if (d->alternate == removed) d->alternate = NULL;
    retire_tab(d, removed);
}

static void remove_tab(Desktop *d)
{
    remove_tab_at(d, tab_number(d));
}

static bool confirm_tab_close(Desktop *d, Tab *tab)
{
#ifdef __EMSCRIPTEN__
    if (d->saving == tab) {
        d->notice = "Saving...";
        return false;
    }
#endif
    if (!tab->external && xie_undo_clean(&tab->doc.history)) return true;
    d->closing = tab;
    d->close_choice = 2;
    d->drag = false;
    return false;
}

static void close_tab(Desktop *d)
{
    if (confirm_tab_close(d, d->tab)) remove_tab(d);
}

static bool confirm_quit(Desktop *d, bool (*confirm)(Desktop *))
{
    Tab *current = d->tab, *alternate = d->alternate;
#ifdef __EMSCRIPTEN__
    if (d->saving) return false;
#endif
    bool approved = true;
    /* Prompting is not navigation. Preserve the forward branch on cancellation. */
    for (size_t i = 0; i < d->ntabs; i++) {
        Tab *target = d->tabs[i];
        if (!target->external && xie_undo_clean(&target->doc.history)) continue;
        if (target != d->tab) activate(d, target);
        if (!confirm(d)) {
            if (d->prompt == SAVE_AS && target != current) {
                /* Naming a draft requires a real visit to the draft. */
                d->tab = current;
                if (visit(d, target)) {
                    ask(d, SAVE_AS);
                    return false;
                }
                activate(d, current);
            }
            approved = false;
            break;
        }
    }
    const char *notice = d->notice;
    if (current != d->tab) activate(d, current);
    d->notice = notice;
    d->alternate = alternate;
    return approved;
}

static bool may_quit(Desktop *d)
{
#ifdef __EMSCRIPTEN__
    d->notice = "Save changes, then close the browser tab to exit";
    return false;
#else
    return confirm_quit(d, may_leave);
#endif
}

static int width(Desktop *d, const char *src, size_t len)
{
    int w = 0;
    if (len) TTF_GetStringSize(d->font, src, len, &w, NULL);
    return w;
}

static size_t next_byte(const char *text, size_t pos, size_t end)
{
    if (pos < end) pos++;
    while (pos < end && ((unsigned char)text[pos] & 0xc0) == 0x80) pos++;
    return pos;
}

static int inset(const Desktop *d, const ViewLine *line)
{
    if (line->expanded) return 0;
    if (line->ordinal) return SDL_min(12 * line->list_depth, d->body_width / 3);
    if (line->marker) return 30 + SDL_min(12 * line->list_depth, d->body_width / 3);
    if (line->kind == XIE_BLOCK_QUOTE || line->kind == XIE_BLOCK_CODE) return 18;
    return 0;
}

static size_t wrap_end(const char *s, size_t start, size_t stop, size_t end)
{
    /* Avoid stranding common closing punctuation on the following line.
     * Keep one complete codepoint even when the viewport is very narrow. */
    while (stop < end && stop > start) {
        size_t n = next_byte(s, stop, end) - stop;
        char next[5] = {0};
        memcpy(next, s + stop, n);
        if (!strstr("，。！、：；？）》」』】,.!?;:", next)) break;
        size_t prev = stop - 1;
        while (prev > start && ((unsigned char)s[prev] & 0xc0) == 0x80) prev--;
        if (prev == start) break;
        stop = prev;
    }
    return stop;
}

static TTF_Font *line_font(Desktop *d, const ViewLine *line)
{
    return !line->expanded && line->level ? d->heads[line->level - 1] : d->font;
}

static int body_top(const Desktop *d)
{
    return d->ntabs > 1 ? 62 : 24;
}

static unsigned run_style(const InlineView *rich, size_t p, size_t *next);

#ifdef XIE_RATEX
static bool inline_formulas(Desktop *d, ViewLine *line, int space)
{
    if (line->expanded || line->kind == XIE_BLOCK_CODE || !memchr(line->data, '$', line->length))
        return true;
    const char *src = d->tab->doc.text.data;
    size_t col = 0;
    for (size_t i = line->base; i + 2 < line->end; i++) {
        if (src[i] != '$' || (i && (src[i - 1] == '\\' || src[i - 1] == '$')) ||
            src[i + 1] == '$' || src[i + 1] == ' ')
            continue;
        size_t j = i + 1;
        while (j < line->end && (src[j] != '$' || src[j - 1] == '\\')) j++;
        if (j == line->end) break;
        if (j - i > 65536 || src[j - 1] == ' ' || (j + 1 < line->end && src[j + 1] == '$'))
            continue;
        size_t left = view_visible(line, i), right = view_visible(line, j + 1);
        size_t next = line->length;
        if (left >= right || memchr(line->data + left, '\n', right - left) ||
            view_source(line, left) != i ||
            (run_style(&line->rich, left, &next) & (XIE_RUN_CODE | XIE_RUN_LINK)))
            continue;
        if (line->columns) {
            while (col < line->columns && left >= line->cells[col].right) col++;
            if (col == line->columns || left < line->cells[col].left ||
                right > line->cells[col].right || view_source(line, right - 1) != j)
                continue;
        }
        Diagram *pic = inline_formula(&d->diagrams, d->renderer, src + i + 1, j - i - 1);
        i = j;
        if (!pic || !pic->texture) {
            if (!pic || pic->loaded) d->diagram_error = true;
            continue;
        }
        if (xie_grow((void **)&d->formulas, &d->formula_capacity, d->nformulas + 1,
                     sizeof(FormulaSpan)))
            return false;
        int h = SDL_min(d->step - 2, pic->texture->h);
        int w = SDL_max(1, SDL_min(space, h * pic->texture->w / pic->texture->h));
        h = SDL_max(1, w * pic->texture->h / pic->texture->w);
        d->formulas[d->nformulas++] = (FormulaSpan){left, right, pic, w, h};
    }
    return true;
}
#endif

static bool append_text_rows(Desktop *d, ViewLine *line, Diagram *pic)
{
#ifndef XIE_RATEX
    (void)pic;
#endif
    int space = SDL_max(1, d->body_width - inset(d, line));
    size_t body = view_list_body(line);
    int hanging = body ? width(d, line->data, body) : 0;
    if (hanging > space - d->step) hanging = 0;
    size_t pos = 0, end = 0;
    size_t math = d->nformulas;
#ifdef XIE_RATEX
    if (!pic && d->diagrams.formula_mode == FORMULA_AUTO &&
        !inline_formulas(d, line, space - hanging))
        return false;
#endif
    bool more;
    do {
        if (!pos || pos > end) {
            const char *lf = memchr(line->data + pos, '\n', line->length - pos);
            end = lf ? (size_t)(lf - line->data) : line->length;
        }
        size_t len = 0, first_math = math;
        int offset = pos && pos >= body ? hanging : 0;
        int remaining = space - offset;
        while (pos + len < end && remaining > 0) {
            size_t at = pos + len;
            size_t boundary = math < d->nformulas ? SDL_min(end, d->formulas[math].begin) : end;
            if (boundary == at) {
                FormulaSpan span = d->formulas[math];
                if (span.width > remaining) break;
                remaining -= span.width;
                len += span.end - span.begin;
                math++;
                continue;
            }
            /* Bound shaping work on very long lines. Increase the measured
                 * prefix only if the entire prefix still fits on this row. */
            size_t limit = SDL_min(boundary - at, (size_t)512), fit = 0;
            int measured = 0;
            for (;;) {
                while (at + limit < boundary &&
                       ((unsigned char)line->data[at + limit] & 0xc0) == 0x80)
                    limit++;
                if (!TTF_MeasureString(line_font(d, line), line->data + at, limit, remaining,
                                       &measured, &fit))
                    return false;
                if (fit < limit || limit == boundary - at) break;
                limit += SDL_min(limit, boundary - at - limit);
            }
            if (!fit && !len) fit = next_byte(line->data, at, boundary) - at;
            if (at + fit < boundary) {
                len += wrap_end(line->data, at, at + fit, boundary) - at;
                break;
            }
            len += fit;
            remaining -= measured;
        }
        if (xie_grow((void **)&d->rows, &d->capacity, d->count + 1, sizeof(Row))) return false;
        size_t start = pos ? view_source(line, pos) : line->start;
        size_t stop = pos + len == line->length ? line->end : view_source(line, pos + len);
        d->rows[d->count++] =
            (Row){start, stop, pos, pos + len, line, NULL, 0, NULL, first_math, math, offset};
        pos += len;
        more = pos < line->length;
        if (more && pos == end) pos++;
    } while (more);
    return true;
}

static bool layout(Desktop *d)
{
    if (!SDL_GetRenderOutputSize(d->renderer, &d->width, &d->height)) return false;
#ifndef __EMSCRIPTEN__
    float sx, sy;
    if (!SDL_GetRenderScale(d->renderer, &sx, &sy)) return false;
    d->width = SDL_max(1, (int)(d->width / sx));
    d->height = SDL_max(1, (int)(d->height / sy));
#endif
    d->step = TTF_GetFontLineSkip(d->font) + 10;
    d->tree.width = d->tree.shown ? SDL_min(d->width / 2, d->tree.preferred) : 0;
    int pad = d->text_width
                  ? SDL_max(18, (d->width - d->tree.width - width(d, "0", 1) * d->text_width) / 2)
                  : 18;
    d->margin = (d->right_tree ? 0 : d->tree.width) + pad;
    d->page = SDL_max(1, (d->height - 56 - body_top(d)) / d->step);
    d->view.folds = &d->tab->folds;
    if (d->diagrams.formula_mode == FORMULA_TEXT) {
        MathMacros *macros = NULL;
        bool ok = math_build(&d->view, &d->tab->doc, d->tab->mode, &macros);
        math_macros_free(macros);
        if (!ok) return false;
    } else {
        d->view.math = NULL;
        if (!math_collect(&d->view, &d->tab->doc, d->tab->mode, &d->diagrams.macros)) return false;
        if (view_build(&d->view, &d->tab->doc, d->tab->mode)) return false;
    }
    char number[32];
    snprintf(number, sizeof number, "%zu", d->view.source_count);
    d->gutter = d->numbers ? width(d, number, strlen(number)) + 20 : 0;
    d->margin += d->gutter;
    int available = d->width - d->tree.width - 2 * pad - d->gutter;
    d->body_width = SDL_max(1, available);
    if (!grid_build(&d->grid, &d->view, d->font, d->styles[1], SDL_max(1, available), d->compact))
        return false;
    if (!highlight_build(&d->highlight, &d->view, d->tab->doc.text.data)) return false;
    d->diagram_error = false;
    d->nformulas = 0;
    d->count = 0;
    for (size_t i = 0; i < d->view.count; i++) {
        ViewLine *line = &d->view.lines[i];
        if (line->hidden || line->separator) continue;
        size_t last = i;
        Diagram *pic = diagram_get(&d->diagrams, d->renderer, d->font_path, d->tab->path, &d->view,
                                   d->tab->doc.text.data, i, &last);
        if (pic && pic->texture) {
            pic->width = SDL_max(1, SDL_min(available, pic->texture->w));
            pic->height = SDL_max(1, pic->texture->h * pic->width / pic->texture->w);
            size_t parts = (pic->height + d->step - 1) / d->step;
            if (xie_grow((void **)&d->rows, &d->capacity, d->count + parts, sizeof(Row)))
                return false;
            for (size_t part = 0; part < parts; part++)
                d->rows[d->count++] = (Row){line->start,
                                            d->view.lines[last].end,
                                            0,
                                            line->length,
                                            line,
                                            NULL,
                                            part,
                                            pic,
                                            0,
                                            0,
                                            0};
            i = last;
            continue;
        }
        char url[4097];
        if ((!pic || pic->kind == IMAGE_REMOTE) && picture_remote(line, d->tab->doc.text.data, url))
            line->remote = pic && !pic->loaded ? 2 : 1;
        if (last > i || pic || line->remote) {
            if ((!pic && !line->remote) || (pic && pic->loaded)) d->diagram_error = true;
            for (size_t j = i; j <= last; j++) {
                ViewLine *raw = &d->view.lines[j];
                inline_free(&raw->rich);
                raw->base = raw->start;
                raw->data = d->tab->doc.text.data + raw->start;
                raw->length = raw->end - raw->start;
            }
        }
        if (d->grid.rows && d->grid.rows[i].height) {
            GridRow *grid = &d->grid.rows[i];
#ifdef XIE_RATEX
            grid->math_begin = d->nformulas;
            if (d->diagrams.formula_mode == FORMULA_AUTO &&
                !inline_formulas(d, line, d->body_width))
                return false;
            grid->math_end = d->nformulas;
#endif
            if (xie_grow((void **)&d->rows, &d->capacity, d->count + grid->height, sizeof(Row)))
                return false;
            for (size_t part = 0; part < grid->height; part++)
                d->rows[d->count++] =
                    (Row){line->start, line->end, 0, line->length, line, grid, part, NULL, 0, 0, 0};
            continue;
        }
        if (!append_text_rows(d, line, pic)) return false;
    }
    diagram_sweep(&d->diagrams, false);
    if (d->tab->first >= d->count) d->tab->first = d->count - 1;
    d->layout = false;
    return true;
}

static size_t row_index(Desktop *d, size_t pos)
{
    size_t lo = 0, hi = d->count;
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (d->rows[mid].start > pos)
            hi = mid;
        else
            lo = mid;
    }
    Row row = d->rows[lo];
    if (row.diagram) return lo - row.part;
    if (row.grid) return lo - row.part + grid_part(row.grid, view_visible(row.line, pos));
    return lo;
}

static int edit_body(Desktop *d, const char *text, int forward)
{
    Edit *e = &d->tab->doc;
    int rebuild = d->layout || !d->count || d->media_ready || d->tab->mode != d->view.mode ||
                  view_moved(&d->view, e);
    size_t first = rebuild ? 0 : row_index(d, e->caret);
    Row row = rebuild ? (Row){0} : d->rows[first];
    if (!row.line || row.grid || row.diagram) rebuild = 1;
    size_t index = rebuild ? 0 : (size_t)(row.line - d->view.lines);
    size_t before = e->text.len, offset;
    d->layout = true;
    int rc = view_edit_line(&d->view, e, index, text, forward, SDL_GetTicks(), &rebuild, &offset);
    if (rc || rebuild) return rc;

    size_t after = first + 1, old = d->count;
    while (first && d->rows[first - 1].line == row.line) first--;
    while (after < old && d->rows[after].line == row.line) after++;
    /* Append into spare capacity. Keep the current rows intact until all
       allocations succeed, otherwise paint will rebuild the whole view. */
    if (!append_text_rows(d, row.line, NULL)) goto full;
    size_t added = d->count - old, next = first + added + (old - after);
    if (next > old) {
        if (xie_grow((void **)&d->rows, &d->capacity, next + added, sizeof(Row))) goto full;
        memmove(d->rows + next, d->rows + old, added * sizeof(Row));
    }
    if (next != old) memmove(d->rows + first + added, d->rows + after, (old - after) * sizeof(Row));
    memcpy(d->rows + first, d->rows + SDL_max(next, old), added * sizeof(Row));
    for (size_t i = first; i < first + added; i++)
        d->rows[i].math_begin = d->rows[i].math_end = row.math_begin;
    for (size_t i = first + added; i < next; i++) {
        d->rows[i].start += e->text.len - before;
        d->rows[i].end += e->text.len - before;
    }
    d->count = next;
    if (d->tab->first >= next) d->tab->first = next - 1;
    d->layout = false;
    return 0;
full:
    d->count = old;
    return 0;
}

static int xpos(Desktop *d, Row row, size_t pos)
{
    size_t p = view_visible(row.line, pos);
    if (row.grid) {
        for (size_t j = 0; j < row.grid->columns; j++) {
            GridCell *c = &row.grid->cells[j];
            if (p > row.line->cells[j].right && j + 1 < row.grid->columns) continue;
            GridSpan span = c->spans[SDL_min(row.part, c->count - 1)];
            size_t len = SDL_clamp(p, span.begin, span.end) - span.begin;
            return d->margin + span.x + width(d, row.line->data + span.begin, len);
        }
    }
    p = SDL_clamp(p, row.left, row.right);
    int w = 0;
    size_t start = row.left;
    for (size_t i = row.math_begin; i < row.math_end && p > d->formulas[i].begin; i++) {
        FormulaSpan span = d->formulas[i];
        int before = 0;
        if (span.begin > start)
            TTF_GetStringSize(line_font(d, row.line), row.line->data + start, span.begin - start,
                              &before, NULL);
        w += before + (p >= span.end ? span.width : 0);
        start = span.end;
    }
    int tail = 0;
    if (p > start)
        TTF_GetStringSize(line_font(d, row.line), row.line->data + start, p - start, &tail, NULL);
    w += tail;
    return d->margin + inset(d, row.line) + row.hanging + w;
}

static size_t hit_cell(Desktop *d, size_t index, int x, bool link)
{
    Row row = d->rows[index];
    if (row.grid) {
        for (size_t j = 0; j < row.grid->columns; j++) {
            GridCell *c = &row.grid->cells[j];
            if (x >= d->margin + c->x + c->width && j + 1 < row.grid->columns) continue;
            if (link && row.part >= c->count) return SIZE_MAX;
            if (row.part >= c->count) {
                size_t best = SIZE_MAX, distance = SIZE_MAX;
                for (size_t k = 0; k < row.grid->columns; k++) {
                    size_t delta = k > j ? k - j : j - k;
                    if (row.grid->cells[k].count > row.part && delta < distance) {
                        best = k;
                        distance = delta;
                    }
                }
                if (best == SIZE_MAX) return row.start;
                c = &row.grid->cells[best];
            }
            GridSpan span = c->spans[SDL_min(row.part, c->count - 1)];
            int left = d->margin + span.x;
            if (link && x < left) return SIZE_MAX;
            for (size_t p = span.begin; p < span.end;) {
                size_t next = next_byte(row.line->data, p, span.end);
                int right =
                    d->margin + span.x + width(d, row.line->data + span.begin, next - span.begin);
                if (x < (link ? right : (left + right) / 2)) return view_source(row.line, p);
                left = right;
                p = next;
            }
            return link ? SIZE_MAX : view_source(row.line, span.end);
        }
    }
    size_t p = row.left;
    int left = d->margin + inset(d, row.line) + row.hanging;
    if (link && x < left) return SIZE_MAX;
    while (p < row.right) {
        size_t next = next_byte(row.line->data, p, row.right);
        for (size_t i = row.math_begin; i < row.math_end; i++)
            if (d->formulas[i].begin == p) next = d->formulas[i].end;
        int right = xpos(d, row, view_source(row.line, next));
        if (x < (link ? right : (left + right) / 2)) break;
        left = right;
        p = next;
    }
    return link && p == row.right ? SIZE_MAX : view_source(row.line, p);
}

static size_t hit(Desktop *d, size_t index, int x)
{
    return hit_cell(d, index, x, false);
}

static void rect(Desktop *d, int x, int y, int w, int h, SDL_Color c)
{
    SDL_FRect r = {(float)x, (float)y, (float)w, (float)h};
    SDL_SetRenderDrawColor(d->renderer, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(d->renderer, &r);
}

static void draw_text(Desktop *d, TTF_Font *font, int x, int y, const char *src, size_t len,
                      SDL_Color color, int fit)
{
    if (!len) return;
    SDL_Surface *s = TTF_RenderText_Blended(font, src, len, color);
    if (!s) return;
    SDL_Texture *t = SDL_CreateTextureFromSurface(d->renderer, s);
    SDL_FRect dst = {(float)x, (float)y, (float)s->w, (float)s->h};
    if (fit > 0) dst.w = (float)fit;
    if (t) {
        SDL_RenderTexture(d->renderer, t, NULL, &dst);
        SDL_DestroyTexture(t);
    }
    SDL_DestroySurface(s);
}

static void label(Desktop *d, int x, int y, const char *src, size_t len, SDL_Color color)
{
    draw_text(d, d->font, x, y, src, len, color, 0);
}

static unsigned run_style(const InlineView *rich, size_t p, size_t *next)
{
    unsigned flags = 0;
    for (size_t i = 0; i < rich->nruns; i++) {
        xie_display_run run = rich->runs[i];
        if (run.start > p)
            *next = SDL_min(*next, run.start);
        else if (run.start + run.len > p) {
            *next = SDL_min(*next, run.start + run.len);
            flags |= run.style;
        }
    }
    return flags;
}

static void prepare_picture(Desktop *d, Diagram *pic, int x, int y, int w, int h)
{
    if (pic->monochrome)
        SDL_SetTextureColorMod(pic->texture, ink.r, ink.g, ink.b);
    else if (theme.dark && pic->kind != IMAGE_FILE && pic->kind != IMAGE_REMOTE)
        rect(d, x, y, w, h, (SDL_Color){250, 249, 246, 255});
}

static void draw_code(Desktop *d, Row row, int y)
{
    const ViewLine *line = row.line;
    int x = d->margin + inset(d, line);
    if (line->start == line->range_start) {
        if (!line->expanded && line->frontmatter) {
            const char *name = line->data[0] == '-' ? "Frontmatter   YAML" : "Frontmatter   TOML";
            label(d, x, y, name, strlen(name), accent);
        } else {
            label(d, x, y, line->data + row.left, row.right - row.left, accent);
        }
        return;
    }
    if (!line->expanded && line->frontmatter && line->end == line->range_end) return;
    const unsigned char *roles = highlight_line(&d->highlight, (size_t)(line - d->view.lines));
    if (!roles) {
        label(d, x, y, line->data + row.left, row.right - row.left, ink);
        return;
    }
    for (size_t p = row.left; p < row.right;) {
        size_t next = p + 1;
        while (next < row.right && roles[next] == roles[p]) next++;
        int start = xpos(d, row, line->start + p);
        int end = xpos(d, row, line->start + next);
        draw_text(d, d->font, start, y, line->data + p, next - p, theme.syntax[roles[p]],
                  end - start);
        p = next;
    }
}

static void inline_background(Desktop *d, unsigned flags, int x, int y, int w)
{
    if (flags & XIE_RUN_MARK) rect(d, x, y, w, d->step - 3, theme.mark);
    if (flags & XIE_RUN_KBD) {
        rect(d, x, y, w, d->step - 4, theme.panel);
        rect(d, x, y + d->step - 6, w, 2, theme.border);
    }
}

static void draw_row(Desktop *d, Row row, int y)
{
    const ViewLine *line = row.line;
    const InlineView *rich = &line->rich;
    if (line->kind == XIE_BLOCK_CODE) {
        draw_code(d, row, y);
        return;
    }
    if (line->expanded) {
        label(d, d->margin, y, line->data + row.left, row.right - row.left, ink);
        return;
    }
    if (line->kind == XIE_BLOCK_HR) rect(d, d->margin, y + d->step / 2, d->body_width, 1, accent);
    if (line->kind == XIE_BLOCK_QUOTE) rect(d, d->margin, y, 3, d->step, accent);
    if (!row.left && (line->marker == MARK_OPEN || line->marker == MARK_CLOSED)) {
        /* The embedded CJK face lacks both small disclosure triangles. */
        int x = d->margin + 12, mid = y + d->step / 2;
        int radius = SDL_clamp(d->step / 6, 3, 8);
        for (int j = 0; j <= radius; j++) {
            int half = radius - j;
            if (line->marker == MARK_OPEN)
                rect(d, x - half, mid - radius / 2 + j, 2 * half + 1, 1, accent);
            else
                rect(d, x - radius / 2 + j, mid - half, 1, 2 * half + 1, accent);
        }
    } else if (!row.left && line->marker == MARK_BULLET) {
        int x = d->margin + inset(d, line) - 19, mid = y + d->step / 2;
        /* Draw the markers without depending on the font's symbol coverage. */
        if (line->list_depth % 3 == 2)
            rect(d, x - 3, mid - 3, 7, 7, accent);
        else
            for (int j = -4; j <= 4; j++) {
                int radius = j == -4 || j == 4 ? 1 : j == -3 || j == 3 ? 3 : 4;
                rect(d, x - radius, mid + j, 2 * radius + 1, 1, accent);
                if (line->list_depth % 3 && j >= -2 && j <= 2) {
                    int inner = j == -2 || j == 2 ? 1 : 2;
                    rect(d, x - inner, mid + j, 2 * inner + 1, 1, paper);
                }
            }
    } else if (!row.left && line->marker && !line->ordinal) {
        int x = d->margin + inset(d, line) - 27, top = y + (d->step - 23) / 2;
        rect(d, x, top, 16, 16, accent);
        if (line->marker == MARK_TASK) {
            rect(d, x + 1, top + 1, 14, 14, paper);
        } else {
            for (int j = 0; j < 5; j++) rect(d, x + 3 + j, top + 7 + j, 2, 2, paper);
            for (int j = 0; j < 8; j++) rect(d, x + 6 + j, top + 11 - j, 2, 2, paper);
        }
    }
    size_t math = row.math_begin;
    for (size_t p = row.left; p < row.right;) {
        size_t next = row.right;
        if (math < row.math_end) {
            FormulaSpan span = d->formulas[math];
            if (p == span.begin) {
                int x = xpos(d, row, view_source(line, p));
                SDL_FRect dst = {(float)x, (float)(y + (d->step - span.height) / 2),
                                 (float)span.width, (float)span.height};
                /* A formula has no internal text caret. Highlight its entire box. */
                if (d->matched_line && memchr(d->matches + span.begin, 1, span.end - span.begin)) {
                    Edit *doc = &d->tab->doc;
                    size_t a = SDL_min(doc->anchor, doc->caret),
                           b = SDL_max(doc->anchor, doc->caret);
                    bool selected = a < b && a < view_source(line, span.end) &&
                                    b > view_source(line, span.begin);
                    rect(d, x, y, span.width, d->step - 1, selected ? theme.selected : theme.mark);
                }
                prepare_picture(d, span.image, x, (int)dst.y, span.width, span.height);
                SDL_RenderTexture(d->renderer, span.image->texture, NULL, &dst);
                p = span.end;
                math++;
                continue;
            }
            next = span.begin;
        }
        unsigned flags = run_style(rich, p, &next);
        if (p < line->ordinal) next = SDL_min(next, line->ordinal);
        int x = xpos(d, row, view_source(line, p));
        int w = xpos(d, row, view_source(line, next)) - x;
        SDL_Color color = line->level || flags & XIE_RUN_LINK ? accent : ink;
        if (line->kind == XIE_BLOCK_QUOTE || line->marker == MARK_DONE) color = theme.muted;
        if ((flags & XIE_RUN_CALLOUT) || p < line->ordinal) color = accent;
        if (flags & XIE_RUN_CODE) color = theme.syntax[SYNTAX_PROPERTY];
        TTF_Font *font = line->level ? line_font(d, line) : d->styles[flags & 3];
        inline_background(d, flags, x, y, w);
        draw_text(d, font, x, y, line->data + p, next - p, color, w);
        if (flags & (XIE_RUN_LINK | XIE_RUN_UNDERLINE)) rect(d, x, y + d->step - 9, w, 1, color);
        if (flags & XIE_RUN_STRIKE || line->marker == MARK_DONE)
            rect(d, x, y + d->step / 2 - 3, w, 1, color);
        p = next;
    }
}

static const char *basename_of(const char *path)
{
    if (!path) return "Untitled";
    const char *base = path;
    for (const char *p = base; *p; p++)
        if (*p == '/' || *p == '\\') base = p + 1;
    return base;
}

static int tab_width(const Desktop *d)
{
    int columns = SDL_max(1, d->width / 150);
    return SDL_clamp(d->width / SDL_min(columns, (int)d->ntabs), 1, 234);
}

static size_t tab_begin(const Desktop *d)
{
    size_t slots = (size_t)SDL_max(1, d->width / tab_width(d));
    size_t active_index = tab_number(d);
    return active_index < slots ? 0 : active_index - slots + 1;
}

static SDL_Rect tab_close_box(int x, int w)
{
    return (SDL_Rect){x + w - 28, 7, 24, 28};
}

/* SDL_ttf reports a UTF-8 byte boundary. Reserve the ellipsis only when
   the complete name would exceed the space between status and close. */
static size_t tab_prefix(Desktop *d, const char *name, int room, int *used)
{
    size_t n = strlen(name), fit = 0;
    *used = 0;
    if (room <= 0 || !n) return 0;
    if (!TTF_MeasureString(d->font, name, n, room, used, &fit)) return 0;
    if (fit == n) return n;
    room -= width(d, "…", strlen("…"));
    *used = 0;
    if (room <= 0 || !TTF_MeasureString(d->font, name, n, room, used, &fit)) return 0;
    return fit;
}

static void draw_tabs(Desktop *d)
{
    if (d->ntabs < 2) return;
    int w = tab_width(d), x = 0;
    rect(d, 0, 0, d->width, 42, theme.panel);
    for (size_t i = tab_begin(d); i < d->ntabs && x + w <= d->width; i++, x += w) {
        const Tab *t = d->tabs[i];
        if (t == d->tab) {
            rect(d, x, 0, w, 42, paper);
            rect(d, x, 0, w, 3, accent);
        }
        const char *name = basename_of(t->path);
        if (t->external)
            label(d, x + 7, 9, "!", 1, accent);
        else if (!xie_undo_clean(&t->doc.history))
            rect(d, x + 9, 18, 6, 6, accent);
        SDL_Rect close = tab_close_box(x, w);
        SDL_Rect clip = {x + 21, 0, SDL_max(0, w - 50), 42};
        SDL_SetRenderClipRect(d->renderer, &clip);
        SDL_Color color = t == d->tab ? accent : ink;
        int used;
        size_t fit = tab_prefix(d, name, clip.w, &used);
        label(d, clip.x, 7, name, fit, color);
        if (name[fit]) label(d, clip.x + used, 7, "…", strlen("…"), color);
        SDL_SetRenderClipRect(d->renderer, NULL);
        label(d, close.x + 4, close.y, "×", strlen("×"), accent);
    }
}

static int compare_choice(const void *a, const void *b)
{
    const Choice *x = a, *y = b;
    if (x->cost != y->cost) return x->cost - y->cost;
    if (!!x->tab != !!y->tab) return x->tab ? -1 : 1;
    if (x->recent != y->recent) return x->recent > y->recent ? -1 : 1;
    int order = strcmp(x->path, y->path);
    if (order || !x->ref || !y->ref) return order;
    return (x->ref->offset > y->ref->offset) - (x->ref->offset < y->ref->offset);
}

static int score_path(const char *path, const char *query)
{
    int cost = catalog_match(basename_of(path), query);
    if (cost >= 0) return cost;
    cost = catalog_match(path, query);
    return cost < 0 ? -1 : cost + 1000001;
}

static bool inside_root(const char *path, const char *root)
{
    char *full = note_absolute(path);
    if (!full || !root) {
        free(full);
        return false;
    }
    size_t n = strlen(root);
    while (n && (root[n - 1] == '/' || root[n - 1] == '\\')) n--;
#ifdef _WIN32
    bool match = !SDL_strncasecmp(full, root, n);
#else
    bool match = !strncmp(full, root, n);
#endif
    match = match && (full[n] == '/' || full[n] == '\\');
    free(full);
    return match;
}

static bool choices(Desktop *d)
{
    const char *query = d->filename.text.data;
    Catalog *c = &d->catalog;
    if (d->show_outline) {
        d->results = 0;
        for (size_t i = 0; i < d->outline.count; i++) {
            ReaderHeading *h = &d->outline.items[i];
            if (catalog_match(h->title, query) >= 0 || catalog_match(h->id, query) >= 0)
                d->headings[d->results++] = i;
        }
        if (d->selected >= d->results) d->selected = 0;
        return true;
    }
    if (d->global) {
        d->results = 0;
        if (!search_update(c, query, d->paths)) d->notice = "Search failed";
        if (!catalog_busy(c)) d->results = c->search.count;
        if (d->selected >= d->results) d->selected = 0;
        return true;
    }
    if (c->focus) {
        d->results = 0;
        if (catalog_busy(c)) return true;
        if (c->references &&
            xie_grow((void **)&d->choices, &d->choice_cap, c->references, sizeof(Choice)))
            return false;
        for (size_t i = 0; i < c->references; i++) {
            Reference *ref = &c->refs[i];
            int cost = score_path(ref->path, query);
            if (d->graph) {
                if (cost >= 0)
                    d->choices[d->results++] =
                        (Choice){NULL, ref->path, cost, 0, ref, !ref->outgoing, ref->outgoing};
                continue;
            }
            if (cost < 0) cost = catalog_match(ref->context, query);
            if (cost < 0) continue;
            d->choices[d->results++] =
                (Choice){find_tab(d, ref->path), ref->path, cost, 0, ref, 0, 0};
        }
        if (d->results) qsort(d->choices, d->results, sizeof(Choice), compare_choice);
        if (d->graph) {
            size_t nodes = 0;
            for (size_t i = 0; i < d->results; i++) {
                Choice item = d->choices[i];
                if (nodes && !strcmp(d->choices[nodes - 1].path, item.path)) {
                    d->choices[nodes - 1].incoming += item.incoming;
                    d->choices[nodes - 1].outgoing += item.outgoing;
                } else {
                    item.tab = find_tab(d, item.path);
                    d->choices[nodes++] = item;
                }
            }
            d->results = nodes;
        }
        if (d->selected >= d->results) d->selected = 0;
        return true;
    }
    size_t files = catalog_busy(c) ? 0 : c->count;
    if (xie_grow((void **)&d->choices, &d->choice_cap, d->ntabs + files, sizeof(Choice)))
        return false;
    d->results = 0;
    for (size_t i = 0; i < d->ntabs; i++) {
        Tab *tab = d->tabs[i];
        const char *path = tab->path ? tab->path : "Untitled";
        if (d->pending_path &&
            (!tab->path || SDL_strcasecmp(basename_of(path), basename_of(d->pending_path)) ||
             !inside_root(path, c->root)))
            continue;
        int cost = score_path(path, query);
        if (cost < 0) continue;
        size_t last = d->current + 1;
        while (last && d->trail[last - 1].owner != tab) last--;
        d->choices[d->results++] = (Choice){tab, path, cost, last, NULL, 0, 0};
    }
    for (size_t i = 0; i < files; i++) {
        const char *path = c->items[i];
        if (d->pending_path && SDL_strcasecmp(basename_of(path), basename_of(d->pending_path)))
            continue;
        int cost = score_path(path, query);
        if (cost < 0) continue;
        bool duplicate = false;
        for (size_t j = 0; j < d->ntabs; j++) {
            const char *open = d->tabs[j]->path;
            if (open && !SDL_strcasecmp(basename_of(open), basename_of(path)) &&
                note_same(open, path)) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) d->choices[d->results++] = (Choice){NULL, path, cost, 0, NULL, 0, 0};
    }
    qsort(d->choices, d->results, sizeof(Choice), compare_choice);
    if (d->selected >= d->results) d->selected = 0;
    return true;
}

static void locate(Desktop *d, char *fragment, bool local)
{
    if (!fragment || !*fragment) return;
    reader_slug(fragment);
    Edit *e = &d->tab->doc;
    size_t offset = heading_offset(e, fragment);
    if (offset == SIZE_MAX)
        d->notice = "Heading not found";
    else if (move_target(d, offset, local))
        d->follow = d->layout = true;
}

static void jump_to(Desktop *d, size_t offset)
{
    if (!move_target(d, offset, true)) return;
    d->prompt = BODY;
    d->center = d->layout = true;
}

static void jump_line(Desktop *d)
{
    size_t target = view_line_target(&d->view, &d->tab->doc, d->filename.text.data);
    if (target == SIZE_MAX)
        d->notice = "Enter a line number";
    else
        jump_to(d, target);
}

static void choose(Desktop *d)
{
    if (d->pending_path && catalog_busy(&d->catalog)) return;
    if (d->selected >= d->results) return;
    Tab *from = d->tab;
    if (d->show_outline) {
        jump_to(d, d->outline.items[d->headings[d->selected]].offset);
        return;
    }
    if (d->global) {
        Search *s = &d->catalog.search;
        SearchHit h = s->hits[d->selected];
        if ((!find_tab(d, h.path) && !note_exists(h.path)) || !open_doc(d, h.path)) {
            d->notice = "Cannot open search result";
            return;
        }
        if (s->paths) return;
        Edit *e = &d->tab->doc;
        size_t n = strlen(h.preview);
        if (h.begin > e->text.len || n > e->text.len - h.begin ||
            memcmp(e->text.data + h.begin, h.preview, n)) {
            d->notice = "Note changed. Repeat search";
            return;
        }
        if (!move_target(d, h.offset, from == d->tab)) return;
        edit_move(e, h.offset + strlen(s->query), 1);
        d->center = d->follow = d->layout = true;
        return;
    }
    Choice choice = d->choices[d->selected];
    if (choice.ref && !choice.tab && !note_exists(choice.path)) {
        d->notice = "Note removed. Refresh links";
        return;
    }
    if (!(choice.tab ? visit(d, choice.tab) : open_doc(d, choice.path)))
        d->notice = "Cannot open file";
    else if (d->pending_path)
        locate(d, d->fragment, from == d->tab);
    else if (choice.ref && !choice.ref->outgoing && !d->graph) {
        Reference *r = choice.ref;
        Edit *e = &d->tab->doc;
        size_t n = strlen(r->context);
        if (r->begin > e->text.len || n > e->text.len - r->begin ||
            memcmp(e->text.data + r->begin, r->context, n)) {
            d->notice = "Note changed. Refresh links";
            return;
        }
        if (!move_target(d, r->offset, from == d->tab)) return;
        d->follow = d->layout = true;
    }
}

static bool finish_lookup(Desktop *d)
{
    if (!d->pending_path || d->prompt != SWITCH) return true;
    if (!choices(d)) return false;
    if (d->filename.text.len) return true;
    if (d->catalog.status)
        d->notice = "Incomplete scan";
    else if (d->results == 1)
        choose(d);
    else if (!d->results) {
        Tab *from = d->tab;
        if (open_doc(d, d->pending_path))
            locate(d, d->fragment, from == d->tab);
        else
            d->notice = "Cannot open file";
    }
    return true;
}

static void follow_target(Desktop *d, char *url, bool wiki)
{
    if (!wiki && (!SDL_strncasecmp(url, "https://", 8) || !SDL_strncasecmp(url, "http://", 7))) {
        if (!SDL_OpenURL(url)) d->notice = "Cannot open browser";
        return;
    }
    char *fragment = reader_split_target(url, wiki);
    if (reader_decode(url) || (fragment && reader_decode(fragment)) || strchr(url, ':') ||
        strchr(url, '\\') || *url == '/') {
        d->notice = "Unsupported link";
        return;
    }
    if (!*url) {
        locate(d, fragment, true);
        return;
    }
    if (wiki && !note_markdown(url)) {
        if (fragment) {
            memmove(fragment + 3, fragment, strlen(fragment) + 1);
            fragment += 3;
        }
        strcat(url, ".md");
    }
    if (!note_markdown(url)) {
        d->notice = "Not a Markdown note";
        return;
    }
    Tab *from = d->tab;
    bool bare = wiki && !strchr(url, '/');
    bool rooted = wiki && !bare && strncmp(url, "./", 2) && strncmp(url, "../", 3);
    const char *file = d->tab->path;
    char *root = rooted && !d->root ? note_root(file) : NULL;
    const char *base = rooted ? (d->root ? d->root : root) : (file ? file : "");
    if (!base) return;
    size_t n = strlen(base);
    if (!rooted) {
        while (n && base[n - 1] != '/' && base[n - 1] != '\\') n--;
        if (n > 1) n--;
    }
    char *path = note_join(base, n, url);
    free(root);
    if (!path) return;
    if (bare && !note_exists(path) && !find_tab(d, path)) {
        ask_target(d, SWITCH, 0, url);
        if (d->prompt == SWITCH && catalog_busy(&d->catalog)) {
            d->pending_path = path;
            d->fragment = fragment ? SDL_strdup(fragment) : NULL;
            return;
        }
    } else if (open_doc(d, path))
        locate(d, fragment, from == d->tab);
    else
        d->notice = "Cannot open file";
    free(path);
}

static bool show_picture(Desktop *d, size_t index)
{
    if (d->layout || index >= d->count || !d->rows[index].diagram) return false;
    d->viewer = (PictureViewer){.start = d->rows[index].start, .shown = true};
    d->follow = d->drag = false;
    return true;
}

static void follow_inline(Desktop *d, const ViewLine *line, size_t pos);

static void follow_link(Desktop *d, size_t pos)
{
    if (!d->count || d->layout) return;
    size_t index = row_index(d, pos);
    const ViewLine *line = d->rows[index].line;
#ifndef __EMSCRIPTEN__
    int image = picture_original(line, d->tab->doc.text.data, d->tab->path, note_launch);
    if (image) {
        d->notice = image > 0 ? "Opened original" : "Cannot open image";
        return;
    }
#else
    if (d->rows[index].diagram && d->rows[index].diagram->kind == IMAGE_FILE) {
        show_picture(d, index);
        d->viewer.scale = 1;
        return;
    }
    char remote[4097];
    if (picture_remote(line, d->tab->doc.text.data, remote)) {
        if (!SDL_OpenURL(remote)) d->notice = "Cannot open browser";
        return;
    }
#endif
    follow_inline(d, line, pos);
}

static void follow_inline(Desktop *d, const ViewLine *line, size_t pos)
{
    if (line->kind == XIE_BLOCK_CODE) return;
    InlineView tmp = {0};
    const InlineView *rich = &line->rich;
    if (line->expanded) {
        if (inline_build(&tmp, line->data, line->length)) return;
        rich = &tmp;
    }
    for (size_t i = 0; i < rich->nlinks; i++) {
        ViewLink link = rich->links[i];
        if (pos < line->base + link.start || pos >= line->base + link.end) continue;
        if (link.footnote) {
            size_t target;
            if (view_footnote(&d->tab->doc, line->base + link.start, &target))
                jump_to(d, target);
            else
                d->notice = "Footnote target not found";
            break;
        }
        char *url =
            reader_target(d->tab->doc.text.data + line->base + link.target, link.target_len);
        if (url) {
            follow_target(d, url, link.wiki);
            free(url);
        }
        break;
    }
    inline_free(&tmp);
}

static int switch_rows(Desktop *d)
{
    return SDL_min(8, SDL_max(1, (d->height - 100) / d->step));
}

static void draw_choices(Desktop *d)
{
    int rows = switch_rows(d);
    int y = d->height - 42 - rows * d->step;
    rect(d, 0, y - 1, d->width, 1, accent);
    rect(d, 0, y, d->width, rows * d->step, paper);
    if (!d->results) {
        const char *message = d->show_outline             ? "No matching headings"
                              : catalog_busy(&d->catalog) ? "Scanning..."
                                                          : "No matches";
        label(d, 18, y, message, strlen(message), ink);
    }
    size_t start = d->selected / rows * rows;
    for (size_t i = start; i < d->results && i < start + rows; i++, y += d->step) {
        if (i == d->selected) rect(d, 0, y, d->width, d->step, theme.selected);
        if (d->show_outline) {
            ReaderHeading *h = &d->outline.items[d->headings[i]];
            char level[12], line[32];
            snprintf(level, sizeof level, "H%u", h->level);
            snprintf(line, sizeof line, "L%zu", h->line);
            int x = 18 + (d->anchors ? 0 : ((int)h->level - 1) * 20);
            int right = d->width - 18 - width(d, line, strlen(line));
            label(d, right, y, line, strlen(line), accent);
            SDL_Rect clip = {x, y, right - x - 10, d->step};
            SDL_SetRenderClipRect(d->renderer, &clip);
            label(d, x, y, d->anchors ? "#" : level, d->anchors ? 1 : strlen(level), accent);
            const char *name = d->anchors ? h->id : h->title;
            if (!*name) name = "(untitled)";
            label(d, x + (d->anchors ? 20 : 44), y, name, strlen(name), ink);
            SDL_SetRenderClipRect(d->renderer, NULL);
            continue;
        }
        Choice item = d->choices[i];
        if (item.tab && !xie_undo_clean(&item.tab->doc.history)) label(d, 12, y, "*", 1, accent);
        const char *name = basename_of(item.path);
        label(d, 34, y, name, strlen(name), item.tab ? accent : ink);
        int x = 54 + width(d, name, strlen(name));
        if (item.ref) {
            Reference *r = item.ref;
            char info[64];
            snprintf(info, sizeof info, "%s  L%zu   ", r->outgoing ? "OUT" : "IN", r->line);
            label(d, x, y, info, strlen(info), accent);
            x += width(d, info, strlen(info));
            int split = SDL_max(x, d->width * 2 / 3);
            SDL_Rect clip = {x, y, split - x, d->step};
            SDL_SetRenderClipRect(d->renderer, &clip);
            if (*r->context) label(d, x, y, r->context, strlen(r->context), ink);
            SDL_SetRenderClipRect(d->renderer, NULL);
            x = split + 16;
        }
        const char *folder = item.path;
        if (d->catalog.root) {
            size_t n = strlen(d->catalog.root);
            if (n && n < (size_t)(name - folder) && !strncmp(folder, d->catalog.root, n) &&
                (folder[n] == '/' || folder[n - 1] == '/')) {
                folder += n;
                if (*folder == '/') folder++;
            }
        }
        if (name != folder) label(d, x, y, folder, (size_t)(name - folder), theme.muted);
    }
}

static size_t graph_page(const Desktop *d)
{
    return 2 * SDL_clamp((d->height - 160) / 86, 1, 8);
}

/* Graph painting and hit testing share exactly the same row and page geometry. */
static SDL_Rect graph_box(const Desktop *d, size_t index)
{
    size_t page = graph_page(d), first = d->selected / page * page;
    int w = (d->width - 36) / 4, mid = (d->height - 64) / 2;
    int h = d->height < 250 ? 38 : 66;
    if (index == SIZE_MAX) return (SDL_Rect){(d->width - w) / 2, mid - h / 2, w, h};
    size_t side = index % 2;
    int rows = (int)((SDL_min(page, d->results - first) + 1 - side) / 2);
    int step = SDL_min(124, (d->height - 132) / rows);
    int y = mid + ((int)((index - first) / 2) * 2 + 1 - rows) * step / 2;
    return (SDL_Rect){side ? d->width - 18 - w : 18, y - h / 2, w, h};
}

static void graph_arrow(Desktop *d, int x, int y, int dir)
{
    SDL_RenderLine(d->renderer, x, y, x - dir * 7, y - 5);
    SDL_RenderLine(d->renderer, x, y, x - dir * 7, y + 5);
}

static void graph_node(Desktop *d, SDL_Rect box, const char *path, const char *detail, bool center,
                       bool selected)
{
    SDL_Color muted = theme.muted, border = theme.border;
    SDL_Color tint = theme.panel;
    rect(d, box.x, box.y, box.w, box.h, selected || center ? accent : border);
    int edge = selected ? 2 : 1;
    if (!center)
        rect(d, box.x + edge, box.y + edge, box.w - 2 * edge, box.h - 2 * edge,
             selected ? tint : paper);
    SDL_Rect clip = {box.x + 6, box.y + 2, box.w - 12, box.h - 4};
    SDL_SetRenderClipRect(d->renderer, &clip);
    const char *name = basename_of(path);
    int x = box.x + SDL_max(8, (box.w - width(d, name, strlen(name))) / 2);
    label(d, x, box.y + 4, name, strlen(name), center ? paper : ink);
    if (box.h >= 60) {
        x = box.x + SDL_max(8, (box.w - width(d, detail, strlen(detail))) / 2);
        label(d, x, box.y + 32, detail, strlen(detail), center ? tint : muted);
    }
    SDL_SetRenderClipRect(d->renderer, NULL);
}

static void draw_graph(Desktop *d)
{
    rect(d, 0, 0, d->width, d->height - 42, paper);
    char info[128];
    snprintf(info, sizeof info, "Local graph    %zu / %zu", d->results ? d->selected + 1 : 0,
             d->results);
    label(d, 18, 9, info, strlen(info), accent);
    if (d->width > 660) {
        const char *help = "Tab  List      Enter  Open      Esc  Close";
        label(d, d->width - 18 - width(d, help, strlen(help)), 9, help, strlen(help), ink);
    }
    SDL_Rect center = graph_box(d, SIZE_MAX);
    size_t page = graph_page(d), first = d->selected / page * page;
    for (size_t i = first; i < first + page && i < d->results; i++) {
        Choice item = d->choices[i];
        SDL_Rect b = graph_box(d, i);
        int dir = i % 2 ? 1 : -1;
        int x = center.x + (dir > 0 ? center.w : 0), y = center.y + center.h / 2;
        int tx = b.x + (dir < 0 ? b.w : 0), ty = b.y + b.h / 2;
        int port = x + dir * 10;
        SDL_Color color = i == d->selected ? accent : theme.muted;
        SDL_SetRenderDrawColor(d->renderer, color.r, color.g, color.b, 255);
        int side_rows = (int)((SDL_min(page, d->results - first) + 1 - i % 2) / 2);
        y = center.y + 6 + (center.h - 12) * (2 * (int)((i - first) / 2) + 1) / (2 * side_rows);
        SDL_RenderLine(d->renderer, x, y, port, y);
        SDL_RenderLine(d->renderer, port, y, tx - dir * 10, ty);
        SDL_RenderLine(d->renderer, tx - dir * 10, ty, tx, ty);
        if (item.incoming) graph_arrow(d, x, y, -dir);
        if (item.outgoing) graph_arrow(d, tx, ty, dir);
        snprintf(info, sizeof info, "IN %zu   OUT %zu", item.incoming, item.outgoing);
        graph_node(d, b, item.path, info, false, i == d->selected);
    }
    graph_node(d, center, d->tab->path, "Current", true, false);
    const char *status = catalog_busy(&d->catalog) ? "Scanning..." : "No related notes";
    if (d->results) {
        status = d->choices[d->selected].path;
        size_t n = strlen(d->catalog.root);
        if (n && !strncmp(status, d->catalog.root, n)) {
            status += n;
            if (*status == '/') status++;
        }
    }
    label(d, 18, d->height - 80, status, strlen(status), accent);
}

static void update_completion(Desktop *d)
{
    Completion *c = &d->completion;
    Edit *e = &d->tab->doc;
    Catalog *files = &d->catalog;
    size_t begin;
    if (d->prompt || d->tab->mode == VIEW_PREVIEW || !completion_prefix(e, &begin) ||
        d->rows[row_index(d, e->caret)].line->kind == XIE_BLOCK_CODE) {
        completion_clear(c);
        return;
    }
    c->count = 0;
    if (!c->active) {
        if (!start_catalog(d, 0, NULL)) return;
        c->active = true;
    }
    if (catalog_busy(files)) return;
    c->refresh = false;
    if (!c->prepared) {
        for (size_t i = 0; i < d->ntabs; i++) {
            const char *path = d->tabs[i]->path;
            if (!path || !note_markdown(path) || note_exists(path) ||
                !inside_root(path, files->root))
                continue;
            if (xie_grow((void **)&files->items, &files->capacity, files->count + 1,
                         sizeof(char *)))
                goto fail;
            char *full = note_absolute(path);
            if (!full) goto fail;
            files->items[files->count++] = full;
        }
        CompletionFiles inventory = {files->root, files->items, files->count};
        if (files->status || !completion_prepare(c, &inventory, d->tab->path)) goto fail;
    }
    const char *src = e->text.data;
    const char *hash = memchr(src + begin, '#', e->caret - begin);
    c->start = hash ? (size_t)(hash - src) + 1 : begin;
    if (hash) {
        size_t n = c->start - 1 - begin;
        char *name = malloc(n + 4);
        if (!name) goto fail;
        memcpy(name, src + begin, n);
        name[n] = 0;
        CompletionFiles inventory = {files->root, files->items, files->count};
        const char *path = completion_target(&inventory, d->tab->path, name);
        free(name);
        if (!path) return;
        Tab *tab = *path ? find_tab(d, path) : d->tab;
        if (!c->target || strcmp(c->target, path)) {
            size_t len = 0;
            char *disk = tab ? NULL : SDL_LoadFile(path, &len);
            bool loaded = completion_headings(c, path, tab ? tab->doc.text.data : disk,
                                              tab ? tab->doc.text.len : len);
            SDL_free(disk);
            if (!loaded) goto fail;
        }
    }
    char *query = SDL_strndup(src + c->start, e->caret - c->start);
    if (!query) goto fail;
    bool ok = completion_filter(c, query, hash != NULL);
    SDL_free(query);
    if (ok) return;
fail:
    completion_clear(c);
    d->notice = "Completion unavailable";
}

static void draw_completion(Desktop *d, SDL_Rect caret)
{
    Completion *c = &d->completion;
    if (!c->count || (d->composition && *d->composition)) return;
    int below = d->height - 44 - caret.y - d->step, above = caret.y - 4;
    size_t rows = SDL_clamp(SDL_max(below, above) / d->step, 1, 6);
    rows = SDL_min(rows, c->count);
    size_t first = c->selected / rows * rows;
    int h = (int)SDL_min(rows, c->count - first) * d->step;
    int w = SDL_min(d->width - 16, 380);
    int x = SDL_clamp(caret.x, 8, d->width - w - 8);
    int y = below >= h ? caret.y + d->step : caret.y - h - 3;
    rect(d, x - 1, y - 1, w + 2, h + 2, accent);
    rect(d, x, y, w, h, paper);
    SDL_Rect clip = {x, y, w, h};
    SDL_SetRenderClipRect(d->renderer, &clip);
    for (size_t i = first; i < c->count && i < first + rows; i++, y += d->step) {
        const char *value = c->items[i].value;
        if (i == c->selected) rect(d, x, y, w, d->step, theme.selected);
        label(d, x + 10, y, value, strlen(value), i == c->selected ? accent : ink);
    }
    SDL_SetRenderClipRect(d->renderer, NULL);
}

static int tree_top(const Desktop *d)
{
    return (d->ntabs > 1 ? 42 : 0) + 48;
}

static int tree_left(Desktop *d)
{
    return d->right_tree ? d->width - d->tree.width : 0;
}

static bool over_tree(Desktop *d, int x)
{
    return d->tree.shown && x >= tree_left(d) && x < tree_left(d) + d->tree.width;
}

static void draw_tree(Desktop *d)
{
    Tree *t = &d->tree;
    int top = tree_top(d), w = t->width;
    SDL_Color muted = theme.muted;
    int left = tree_left(d);
    rect(d, left, top - 48, w, d->height - top + 6, theme.panel);
    rect(d, d->right_tree ? left : w - 1, top - 48, 1, d->height - top + 6, theme.border);
    SDL_Rect clip = {left, top - 48, w - 4, d->height - top + 6};
    SDL_SetRenderClipRect(d->renderer, &clip);
    const char *title = t->files.root ? basename_of(t->files.root) : "Notes";
    label(d, left + 16, top - 38, title, strlen(title), accent);
    if (!t->visible) {
        const char *message = catalog_busy(&t->files) ? "Scanning..."
                              : t->files.status       ? "Scan failed"
                                                      : "No notes";
        label(d, left + 16, top, message, strlen(message), muted);
    }
    size_t page = SDL_max(1, (d->height - 42 - top) / d->step);
    if (t->first > t->selected) t->first = t->selected;
    if (t->selected >= t->first + page) t->first = t->selected + 1 - page;
    if (t->visible <= page)
        t->first = 0;
    else if (t->first > t->visible - page)
        t->first = t->visible - page;
    for (size_t i = t->first; i < t->visible && i < t->first + page; i++) {
        TreeNode *n = &t->nodes[t->rows[i]];
        int y = top + (int)(i - t->first) * d->step;
        int x = left + 16 + SDL_min(w / 2, (int)n->depth * 17);
        bool current = t->rows[i] == t->current;
        if (i == t->selected && t->focused)
            rect(d, left + 5, y - 2, w - 10, d->step, theme.selected);
        if (current) rect(d, left + 5, y + 1, 3, d->step - 6, accent);
        if (n->folder) {
            int mid = y + d->step / 2 - 4;
            SDL_SetRenderDrawColor(d->renderer, muted.r, muted.g, muted.b, 255);
            if (n->expanded) {
                SDL_RenderLine(d->renderer, x, mid - 2, x + 5, mid + 3);
                SDL_RenderLine(d->renderer, x + 5, mid + 3, x + 10, mid - 2);
            } else {
                SDL_RenderLine(d->renderer, x + 2, mid - 5, x + 7, mid);
                SDL_RenderLine(d->renderer, x + 7, mid, x + 2, mid + 5);
            }
        }
        SDL_Color color = current ? accent : n->folder ? muted : ink;
        if (n->state == NOTE_ADDED)
            color = theme.dark ? (SDL_Color){117, 222, 149, 255} : (SDL_Color){20, 123, 57, 255};
        if (n->state == NOTE_MODIFIED)
            color = theme.dark ? (SDL_Color){255, 208, 94, 255} : (SDL_Color){148, 94, 0, 255};
        label(d, x + 18, y, n->name, n->length, color);
    }
    SDL_SetRenderClipRect(d->renderer, NULL);
}

static bool tree_note(Desktop *d, const char *path, bool keep)
{
    Tab *existing = find_tab(d, path);
    if (existing) return visit(d, existing);
    Tab *old = d->tab;
    bool blank = d->ntabs == 1 && !old->path && !old->doc.text.len && !old->doc.history.count;
    bool replace = (!keep || blank) && !old->external && xie_undo_clean(&old->doc.history) &&
                   (!old->preview_edit || xie_undo_at_checkpoint(&old->doc.history));
#ifdef __EMSCRIPTEN__
    if (d->saving == old) replace = false;
#endif
    return load_tab(d, path, old->mode, true, replace);
}

static void tree_open(Desktop *d, bool toggle, bool keep)
{
    TreeNode *n = tree_selection(&d->tree);
    if (!n) return;
    if (n->folder) {
        if (toggle || !n->expanded)
            tree_toggle(&d->tree);
        else
            tree_move(&d->tree, 1);
    } else if (!note_exists(n->path) && !find_tab(d, n->path)) {
        d->notice = "Note removed. F5 to refresh";
    } else if (!tree_note(d, n->path, keep))
        d->notice = "Cannot open note";
}

static void help_toggle(Desktop *d, bool open);

static bool tree_key(Desktop *d, SDL_Keycode key, bool ctrl, bool shift)
{
    Tree *t = &d->tree;
    if ((ctrl && key == SDLK_E) || key == SDLK_F6 ||
        (!ctrl && shift && key == SDLK_H && (t->focused || d->tab->mode == VIEW_PREVIEW))) {
        bool show = !t->shown || key == SDLK_F6;
        if (show && !t->shown) refresh_tree(d);
        t->shown = show;
        d->rewatch = true;
        focus_tree(d, show && !t->focused);
        d->layout = d->follow = true;
        return true;
    }
    if (!t->shown) return false;
    if (key == SDLK_F5) {
        refresh_tree(d);
        return true;
    }
    if ((ctrl || t->focused || (!d->modal && d->tab->mode == VIEW_PREVIEW)) &&
        (key == SDLK_LEFTBRACKET || key == SDLK_RIGHTBRACKET)) {
        t->preferred = SDL_clamp(t->preferred + (key == SDLK_LEFTBRACKET ? -24 : 24), 132, 600);
        d->layout = d->follow = true;
        return true;
    }
    if (!t->focused) {
        if (key == SDLK_TAB && !ctrl && d->tab->mode == VIEW_PREVIEW) {
            focus_tree(d, true);
            return true;
        }
        return false;
    }
    if (ctrl)
        return key != SDLK_TAB && key != SDLK_N && key != SDLK_O && key != SDLK_F &&
               key != SDLK_P && key != SDLK_W && key != SDLK_G && key != SDLK_B;
    bool gg = t->pending_g;
    t->pending_g = false;
    switch (key) {
    case SDLK_ESCAPE:
    case SDLK_TAB:
        focus_tree(d, false);
        break;
    case SDLK_SLASH:
        if (shift)
            help_toggle(d, true);
        else
            ask_mode(d, SWITCH, 3);
        break;
    case SDLK_J:
    case SDLK_DOWN:
        tree_move(t, 1);
        break;
    case SDLK_K:
    case SDLK_UP:
        tree_move(t, -1);
        break;
    case SDLK_PAGEDOWN:
        tree_move(t, d->page);
        break;
    case SDLK_PAGEUP:
        tree_move(t, -d->page);
        break;
    case SDLK_HOME:
        t->selected = 0;
        break;
    case SDLK_END:
        t->selected = t->visible ? t->visible - 1 : 0;
        break;
    case SDLK_G:
        if (shift)
            t->selected = t->visible ? t->visible - 1 : 0;
        else if (gg)
            t->selected = 0;
        else
            t->pending_g = true;
        break;
    case SDLK_Y: {
        TreeNode *n = tree_selection(t);
        d->follow = false;
        if (!n) break;
        /* Folder nodes borrow the full path of their first descendant. */
        size_t length = n->length + (shift ? 0 : (size_t)(n->name - n->path));
        d->notice = copy_range(d, shift ? n->name : n->path, length)
                        ? (shift ? "Name copied" : "Path copied")
                        : "Copy failed";
        break;
    }
    case SDLK_R:
        d->right_tree = !d->right_tree;
        d->layout = true;
        break;
    case SDLK_H:
    case SDLK_LEFT:
        tree_parent(t);
        break;
    case SDLK_L:
    case SDLK_RIGHT:
        tree_open(d, false, false);
        break;
    case SDLK_T:
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        tree_open(d, true, key == SDLK_T);
        break;
    }
    return true;
}

static int search_rows(const Desktop *d)
{
    return SDL_max(1, (d->height - 134) / (d->paths ? 40 : 72));
}

static void draw_search(Desktop *d)
{
    Catalog *c = &d->catalog;
    Search *s = &c->search;
    SDL_Color muted = theme.muted;
    char summary[180];
    const char *title = d->paths ? "Find by path" : "Search notes";
    label(d, 18, 10, title, strlen(title), accent);
    const char *help = d->paths       ? "Tab  Content"
                       : d->full_line ? "Alt+←/→  Pan     F2  Snippet"
                                      : "Alt+←/→  Pan     Tab  Paths     F2  Full line";
    if (d->width > 540)
        label(d, d->width - 18 - width(d, help, strlen(help)), 10, help, strlen(help), muted);
    rect(d, 0, 46, d->width, 1, theme.border);
    if (catalog_busy(c) || !s->query || !d->results) {
        const char *message = catalog_busy(c) ? "Searching..."
                              : !s->query     ? "Type to search"
                                              : "No matches";
        label(d, 18, 58, message, strlen(message), muted);
    }
    if (catalog_busy(c) || !s->query) return;
    size_t rows = search_rows(d), first = d->selected / rows * rows;
    int step = d->paths ? 40 : 72;
    for (size_t i = first; i < d->results && i < first + rows; i++) {
        SearchHit *h = &s->hits[i];
        int y = 50 + (int)(i - first) * step;
        if (i == d->selected) rect(d, 6, y, d->width - 12, step, theme.selected);
        const char *path = h->path + strlen(c->root);
        if (*path == '/') path++;
        snprintf(summary, sizeof summary, "%zu", h->count);
        int right = d->width - 22 - width(d, summary, strlen(summary));
        label(d, right, y + 5, summary, strlen(summary), accent);
        SDL_Rect clip = {18, y, right - 30, step};
        SDL_SetRenderClipRect(d->renderer, &clip);
        if (d->paths) {
            path = h->path + strlen(c->root);
            size_t pre = h->offset;
            if (*path == '/') path++;
            rect(d, 18 + width(d, path, pre), y + 6, width(d, path + pre, strlen(s->query)), 26,
                 theme.mark);
        }
        label(d, 18, y + 5, path, strlen(path), ink);
        if (!d->paths) {
            snprintf(summary, sizeof summary, "L%zu", h->line);
            label(d, 18, y + 35, summary, strlen(summary), accent);
            int x = 34 + width(d, summary, strlen(summary));
            const char *hit = h->preview + (h->offset - h->begin);
            if (!h->manual_pan) {
                /* Avoid shaping a whole long line just to find the first hit. */
                const char *from = hit;
                int room = right - 12 - x;
                int mark = width(d, hit, strlen(s->query));
                size_t prefix = (size_t)(hit - h->preview);
                if (d->full_line && prefix <= (size_t)d->width &&
                    width(d, h->preview, prefix) <= room - mark) {
                    from = h->preview;
                } else {
                    int before = SDL_clamp(room / 36, 0, 32);
                    for (int j = 0; j < before && from > h->preview; j++)
                        SDL_StepBackUTF8(h->preview, &from);
                    if (width(d, from, (size_t)(hit - from)) > room - mark) from = hit;
                }
                h->pan = (size_t)(from - h->preview);
            }
            const char *start = h->preview + h->pan;
            const char *end = start;
            for (int j = 0; j < (d->full_line ? d->width : 80) && *end; j++)
                SDL_StepUTF8(&end, NULL);
            if (hit >= start && hit < end) {
                int at = x + width(d, start, (size_t)(hit - start));
                rect(d, at, y + 36, width(d, hit, strlen(s->query)), 27, theme.mark);
            }
            label(d, x, y + 35, start, (size_t)(end - start), muted);
        }
        SDL_SetRenderClipRect(d->renderer, NULL);
    }
    snprintf(summary, sizeof summary, "%s    %zu files    %zu hits%s%s%s",
             s->sensitive ? "Aa" : "aA", s->count, s->matches,
             s->shortened && d->full_line ? "    Partial previews" : "",
             s->truncated ? "    First 500 files only" : "", s->skipped ? "    Files skipped" : "");
    label(d, 18, d->height - 78, summary, strlen(summary), accent);
}

/* Clip the projected mask to this wrap or cell before measuring runs. */
static void draw_matches(Desktop *d, const Row *row, size_t begin, size_t end, int x, int y)
{
    const ViewLine *line = d->matched_line;
    if (!line) return;
    for (size_t at = begin; at < end;) {
        const unsigned char *hit = memchr(d->matches + at, 1, end - at);
        if (!hit) break;
        size_t left = (size_t)(hit - d->matches);
        at = left + 1;
        while (at < end && d->matches[at]) at++;
        int a = row ? xpos(d, *row, view_source(line, left))
                    : x + width(d, line->data + begin, left - begin);
        int b = row ? xpos(d, *row, view_source(line, at))
                    : x + width(d, line->data + begin, at - begin);
        rect(d, a, y, SDL_max(2, b - a), d->step - 1, theme.mark);
    }
}

static void draw_grid_row(Desktop *d, size_t index, size_t part, int y, bool modal)
{
    bool draft = modal && d->prompt == CELL;
    GridRow *r = draft ? &d->draft_grid.rows[index] : &d->grid.rows[index];
    ViewLine *line = draft ? &d->cell.view.lines[index] : &d->view.lines[index];
    bool header = index == r->header;
    size_t math = r->math_begin;
    TTF_Font *font = header ? d->styles[1] : d->font;
    SDL_Color border = theme.border;
    SDL_Color fill = header ? theme.panel : (index - r->header) % 2 ? theme.code : paper;
    int origin = modal ? SDL_max(18, (d->width - r->natural) / 2) - d->table_x : d->margin;
    int left = modal ? 18 : d->margin, right = modal ? d->width - 18 : left + d->body_width;
    size_t a = 0, b = 0;
    if (!modal) {
        Edit *e = &d->tab->doc;
        if (e->anchor != e->caret)
            view_selection(line, SDL_min(e->anchor, e->caret), SDL_max(e->anchor, e->caret), &a,
                           &b);
    }
    for (size_t j = 0; j < r->columns; j++) {
        GridCell *c = &r->cells[j];
        int x = origin + (modal ? c->natural : c->x), w = modal ? c->full : c->width;
        if (x + w <= left) continue;
        if (x >= right) break;
        SDL_Rect clip = {SDL_max(x, left), y, SDL_min(x + w, right) - SDL_max(x, left), d->step};
        SDL_SetRenderClipRect(d->renderer, &clip);
        bool selected = draft && index == d->cell.row && j == d->cell.col;
        rect(d, x, y, w, d->step, selected ? theme.selected : fill);
        rect(d, x, y, 1, d->step, border);
        rect(d, x + w - 1, y, 1, d->step, border);
        if (part + 1 == (modal ? line->hard_rows : r->height))
            rect(d, x, y + d->step - 1, w, 1, header ? accent : border);
        if (modal || part < c->count) {
            GridSpan span = c->spans[modal ? 0 : part];
            int tx = origin + span.x;
            if (modal) {
                ViewCell segment = view_cell_part(line, j, part);
                span.begin = segment.left;
                span.end = segment.right;
                int measured = 0;
                if (span.end > span.begin)
                    TTF_GetStringSize(font, line->data + span.begin, span.end - span.begin,
                                      &measured, NULL);
                tx = x + grid_align(c->align, w, measured);
            }
            if (!modal) draw_matches(d, NULL, span.begin, span.end, tx, y);
            size_t from = SDL_max(span.begin, a), to = SDL_min(span.end, b);
            if (to > from)
                rect(d, tx + width(d, line->data + span.begin, from - span.begin), y,
                     width(d, line->data + from, to - from), d->step - 1, theme.selected);
            /* Long unwrapped cells can exceed the renderer's maximum texture
             * width. Shape bounded UTF-8 chunks, rasterizing only visible ones. */
            for (size_t p = span.begin; p < span.end && tx < right;) {
                size_t next = p + SDL_min(span.end - p, (size_t)512);
                /* Only replace complete formulas. Preserve text advances for
                   wrapping, hit testing, hard breaks and full-width scrolling. */
                while (math < r->math_end && d->formulas[math].begin < p) math++;
                if (math < r->math_end) {
                    FormulaSpan f = d->formulas[math];
                    if (f.begin > p)
                        next = SDL_min(next, f.begin);
                    else if (f.end <= span.end) {
                        int room = 0;
                        TTF_GetStringSize(font, line->data + p, f.end - p, &room, NULL);
                        if (room > 0 && tx + room > left) {
                            int w = SDL_min(f.width, room);
                            int h = SDL_max(1, f.height * w / f.width);
                            int fx = tx + (room - w) / 2, fy = y + (d->step - h) / 2;
                            if (!modal && a < b && a < f.end && b > p)
                                rect(d, tx, y, room, d->step - 1, theme.selected);
                            else if (!modal && d->matched_line == line &&
                                     memchr(d->matches + p, 1, f.end - p))
                                rect(d, tx, y, room, d->step - 1, theme.mark);
                            prepare_picture(d, f.image, fx, fy, w, h);
                            SDL_FRect dst = {(float)fx, (float)fy, (float)w, (float)h};
                            SDL_RenderTexture(d->renderer, f.image->texture, NULL, &dst);
                        }
                        tx += room;
                        p = f.end;
                        math++;
                        continue;
                    }
                }
                while (next < span.end && ((unsigned char)line->data[next] & 0xc0) == 0x80) next++;
                unsigned flags = run_style(&line->rich, p, &next);
                int length = 0;
                TTF_GetStringSize(font, line->data + p, next - p, &length, NULL);
                if (tx + length > left) {
                    SDL_Color color = header || (flags & XIE_RUN_LINK) ? accent : ink;
                    if (flags & XIE_RUN_CODE) color = theme.syntax[SYNTAX_PROPERTY];
                    TTF_Font *style = header ? font : d->styles[flags & 3];
                    inline_background(d, flags, tx, y + 2, length);
                    draw_text(d, style, tx, y + 2, line->data + p, next - p, color, length);
                    if (flags & (XIE_RUN_LINK | XIE_RUN_UNDERLINE))
                        rect(d, tx, y + d->step - 6, length, 1, color);
                    if (flags & XIE_RUN_STRIKE) rect(d, tx, y + d->step / 2, length, 1, color);
                }
                tx += length;
                p = next;
            }
            if (!modal && span.end < span.logical_end) {
                if (a < span.logical_end && b > span.end)
                    rect(d, tx, y, width(d, "…", 3), d->step - 1, theme.selected);
                else if (d->matched_line == line &&
                         memchr(d->matches + span.end, 1, span.logical_end - span.end))
                    rect(d, tx, y, width(d, "…", 3), d->step - 1, theme.mark);
                label(d, tx, y + 2, "…", 3, theme.muted);
            }
        }
        SDL_SetRenderClipRect(d->renderer, NULL);
    }
}

static bool toggle_summary(Desktop *d, size_t row)
{
    if (d->layout || row >= d->count || d->tab->mode != VIEW_PREVIEW) return false;
    const ViewLine *line = d->rows[row].line;
    if (!view_toggle(&d->view, line)) return false;
    edit_move(&d->tab->doc, line->start, 0);
    d->layout = true;
    return true;
}

/* The media worker may finish while the viewer is open. Resolve by source
   position after each layout instead of borrowing a cache entry across frames. */
static Diagram *viewing(Desktop *d)
{
    if (!d->viewer.shown || d->layout || !d->count) return NULL;
    Row row = d->rows[row_index(d, d->viewer.start)];
    return row.start == d->viewer.start ? row.diagram : NULL;
}

static float picture_scale(Desktop *d, Diagram *pic)
{
    if (d->viewer.scale > 0) return d->viewer.scale;
    float w = (float)SDL_max(1, d->width - 32) / pic->texture->w;
    float h = (float)SDL_max(1, d->height - 96) / pic->texture->h;
    return SDL_min(1.0f, SDL_min(w, h));
}

static void zoom_picture(Desktop *d, int direction)
{
    Diagram *pic = viewing(d);
    if (!pic) return;
    float before = picture_scale(d, pic);
    float after = SDL_clamp(before * (direction > 0 ? 1.25f : 0.8f), 0.001f, 16.0f);
    d->viewer.x *= after / before;
    d->viewer.y *= after / before;
    d->viewer.scale = after;
}

static void draw_picture(Desktop *d, Diagram *pic)
{
    PictureViewer *v = &d->viewer;
    float scale = picture_scale(d, pic);
    float w = pic->texture->w * scale, h = pic->texture->h * scale;
    SDL_Rect clip = {0, 44, d->width, SDL_max(1, d->height - 88)};
    float dx = SDL_max(0.0f, (w - clip.w) / 2), dy = SDL_max(0.0f, (h - clip.h) / 2);
    v->x = SDL_clamp(v->x, -dx, dx);
    v->y = SDL_clamp(v->y, -dy, dy);
    SDL_FRect dst = {(clip.w - w) / 2 + v->x, clip.y + (clip.h - h) / 2 + v->y, w, h};
    SDL_SetRenderClipRect(d->renderer, &clip);
    prepare_picture(d, pic, (int)dst.x, (int)dst.y, (int)w, (int)h);
    SDL_RenderTexture(d->renderer, pic->texture, NULL, &dst);
    SDL_SetRenderClipRect(d->renderer, NULL);
    char title[112];
    snprintf(title, sizeof title, "%d × %d    %.0f%%    %s", pic->texture->w, pic->texture->h,
             100.0 * scale, v->scale ? "" : "Fit");
    label(d, 18, 8, title, strlen(title), accent);
    const char *hint =
        "+ / -  Zoom     0  Fit     1  Actual size     Drag / arrows  Pan     Esc  Close";
    label(d, 18, d->height - 36, hint, strlen(hint), theme.muted);
}

enum {
    WHEEL_BODY = 1,
    WHEEL_TREE,
    WHEEL_TABS,
    WHEEL_RESULTS,
    WHEEL_HELP,
    WHEEL_PICKER,
    WHEEL_SETTINGS,
    WHEEL_PICTURE,
    WHEEL_TABLE,
    WHEEL_COLUMNS
};

/* Keep sub-row movement local to one control. A reversed gesture starts fresh. */
static int wheel_axis(double *rest, float amount)
{
    if (!(amount > 0 || amount < 0)) return 0;
    if (amount * *rest < 0) *rest = 0;
    /* Bound a single event before conversion and signed coordinate arithmetic. */
    *rest += SDL_clamp(amount, -65536.0f, 65536.0f);
    int steps = (int)*rest;
    *rest -= steps;
    return steps;
}

static int wheel_steps(Desktop *d, int region, float amount)
{
    if (d->wheel_region != region) d->wheel_rest = d->wheel_x_rest = 0;
    d->wheel_region = region;
    return wheel_axis(&d->wheel_rest, amount);
}

static bool picture_event(Desktop *d, SDL_Event *ev)
{
    PictureViewer *v = &d->viewer;
    switch (ev->type) {
    case SDL_EVENT_KEY_DOWN:
        switch (ev->key.key) {
        case SDLK_ESCAPE:
        case SDLK_Q:
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            if (!ev->key.repeat) v->shown = false;
            break;
        case SDLK_PLUS:
        case SDLK_EQUALS:
        case SDLK_KP_PLUS:
            zoom_picture(d, 1);
            break;
        case SDLK_MINUS:
        case SDLK_KP_MINUS:
            zoom_picture(d, -1);
            break;
        case SDLK_0:
        case SDLK_1:
            v->scale = ev->key.key == SDLK_1 ? 1.0f : 0.0f;
            v->x = v->y = 0;
            break;
        case SDLK_LEFT:
        case SDLK_H:
            v->x += 48;
            break;
        case SDLK_RIGHT:
        case SDLK_L:
            v->x -= 48;
            break;
        case SDLK_UP:
        case SDLK_K:
            v->y += 48;
            break;
        case SDLK_DOWN:
        case SDLK_J:
            v->y -= 48;
            break;
        }
        return true;
    case SDL_EVENT_MOUSE_WHEEL: {
        int zoom = wheel_steps(d, WHEEL_PICTURE, ev->wheel.y);
        if (zoom) zoom_picture(d, zoom);
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (ev->button.button == SDL_BUTTON_LEFT) {
            if (ev->button.clicks == 2)
                v->shown = false;
            else
                v->dragging = true;
        }
        return true;
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        v->dragging = false;
        return true;
    case SDL_EVENT_MOUSE_MOTION:
        if (v->dragging) {
            v->x += ev->motion.xrel;
            v->y += ev->motion.yrel;
        }
        return true;
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:
        return true;
    case SDL_EVENT_DROP_FILE:
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        v->shown = false;
        break;
    }
    return false;
}

static bool open_table(Desktop *d)
{
    for (size_t i = d->tab->first; i < d->count && i < d->tab->first + d->page; i++) {
        if (!d->rows[i].grid) continue;
        d->table_header = d->rows[i].grid->header;
        d->table_top = d->table_x = 0;
        d->table = true;
        d->table_g = d->follow = false;
        return true;
    }
    return false;
}

static TableWindow table_window(Desktop *d)
{
    GridRow *r = &d->grid.rows[d->table_header];
    size_t height = (size_t)SDL_max(1, (d->height - 96) / d->step);
    return view_table_window(&d->view, r->header, r->last, height);
}

static void pan_table(Desktop *d, int dx, int dy)
{
    GridRow *r = &d->grid.rows[d->table_header];
    int max_x = SDL_max(0, r->natural - d->width + 36);
    d->table_x = (int)SDL_clamp((Sint64)d->table_x + dx, 0, max_x);
    TableWindow window = table_window(d);
    size_t rows = window.rows, page = window.page;
    size_t last = rows > page ? rows - page : 0;
    if (dy < 0)
        d->table_top -= SDL_min(d->table_top, (size_t)-dy);
    else
        d->table_top = SDL_min(last, d->table_top + (size_t)dy);
}

static void table_column(Desktop *d, bool forward)
{
    GridRow *r = &d->grid.rows[d->table_header];
    size_t lo = 0, hi = r->columns;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int x = r->cells[mid].natural;
        if (x < d->table_x || (forward && x == d->table_x))
            lo = mid + 1;
        else
            hi = mid;
    }
    if (forward)
        d->table_x = lo < r->columns ? r->cells[lo].natural : r->natural;
    else
        d->table_x = lo ? r->cells[lo - 1].natural : 0;
    pan_table(d, 0, 0);
}

static SDL_Rect table_bounds(Desktop *d)
{
    GridRow *r = &d->grid.rows[d->table_header];
    TableWindow window = table_window(d);
    int height = (int)(SDL_min(window.rows, window.page) + window.pinned) * d->step;
    int w = SDL_min(r->natural, SDL_max(0, d->width - 36));
    int y = SDL_max(48, (d->height - height) / 2);
    return (SDL_Rect){(d->width - w) / 2, y, w, SDL_min(height, d->height - 42 - y)};
}

static void table_key(Desktop *d, SDL_KeyboardEvent k)
{
    bool shift = (k.mod & SDL_KMOD_SHIFT) != 0;
    bool gg = d->table_g;
    d->table_g = false;
    int dx = width(d, "0", 1) * (shift ? 10 : 1);
    int half = SDL_max(1, (int)table_window(d).page / 2);
    switch (k.key) {
    case SDLK_ESCAPE:
    case SDLK_Q:
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        if (!k.repeat) d->table = false;
        break;
    case SDLK_H:
    case SDLK_L:
        if (d->compact)
            pan_table(d, k.key == SDLK_L ? dx : -dx, 0);
        else if (shift)
            pan_table(d, (k.key == SDLK_L ? 1 : -1) * SDL_max(1, (d->width - 36) / 2), 0);
        else
            table_column(d, k.key == SDLK_L);
        break;
    case SDLK_LEFT:
        pan_table(d, -dx, 0);
        break;
    case SDLK_RIGHT:
        pan_table(d, dx, 0);
        break;
    case SDLK_J:
    case SDLK_DOWN:
        pan_table(d, 0, 1);
        break;
    case SDLK_K:
    case SDLK_UP:
        pan_table(d, 0, -1);
        break;
    case SDLK_D:
    case SDLK_PAGEDOWN:
        pan_table(d, 0, half);
        break;
    case SDLK_U:
    case SDLK_PAGEUP:
        pan_table(d, 0, -half);
        break;
    case SDLK_HOME:
    case SDLK_0:
        d->table_x = 0;
        break;
    case SDLK_END:
    case SDLK_DOLLAR:
        pan_table(d, SDL_MAX_SINT32, 0);
        break;
    case SDLK_4:
        if (shift) pan_table(d, SDL_MAX_SINT32, 0);
        break;
    case SDLK_G:
        if (shift)
            pan_table(d, 0, SDL_MAX_SINT32);
        else if (gg)
            d->table_top = d->table_x = 0;
        else
            d->table_g = true;
        break;
    }
}

static void draw_table(Desktop *d)
{
    pan_table(d, 0, 0);
    GridRow *r = &d->grid.rows[d->table_header];
    TableWindow window = table_window(d);
    size_t rows = window.rows, page = window.page;
    int title_rows = (int)window.pinned;
    int y = table_bounds(d).y;
    char title[96];
    snprintf(title, sizeof title, "Table    %zu / %zu    %zu columns",
             SDL_min(rows, d->table_top + page), rows, r->columns);
    label(d, 18, 10, title, strlen(title), accent);
    for (int j = 0; j < title_rows; j++) {
        draw_grid_row(d, r->header, (size_t)j, y, true);
        y += d->step;
    }
    for (size_t i = d->table_top; i < rows && i < d->table_top + page; i++) {
        size_t part = i;
        size_t index = view_table_line(&d->view, r->header, r->last, window, &part);
        draw_grid_row(d, index, part, y, true);
        y += d->step;
    }
    const char *help = d->compact
                           ? "h/l  Step    H/L  10 steps    Shift+Wheel  Column    Esc  Close"
                           : "h/l  Column    H/L  Half page    Shift+Wheel  Column    Esc  Close";
    rect(d, 0, d->height - 42, d->width, 42, theme.panel);
    label(d, 18, d->height - 36, help, strlen(help), accent);
}

static void adjust_option(Desktop *d, int delta)
{
    int *value = &d->draft[d->option];
    if (d->option == TREE_WIDTH)
        *value = SDL_clamp(*value + delta * 24, 132, 600);
    else if (d->option == FORMULA_OPTION)
        *value = (*value + FORMULA_MODES + delta) % FORMULA_MODES;
    else if (d->option == TEXT_WIDTH) {
        if (!*value && delta > 0)
            *value = 24;
        else if (*value <= 24 && delta < 0)
            *value = 0;
        else
            *value = SDL_clamp(*value + delta * 4, 0, 10000);
    } else
        *value = !*value;
}

static SDL_Rect theme_box(Desktop *d)
{
    int w = SDL_min(d->width - 20, 376);
    int h = SDL_min(d->height - 16, 88 + (d->options ? DISPLAY_COUNT : theme_count()) * d->step);
    return (SDL_Rect){(d->width - w) / 2, (d->height - h) / 2, w, h};
}

static int theme_first(Desktop *d, SDL_Rect box)
{
    int rows = SDL_max(1, (box.h - 88) / d->step);
    return SDL_max(0, (d->options ? d->option : theme.index) - rows + 1);
}

static void draw_themes(Desktop *d)
{
    SDL_Rect b = theme_box(d);
    rect(d, b.x - 1, b.y - 1, b.w + 2, b.h + 2, theme.border);
    rect(d, b.x, b.y, b.w, b.h, paper);
    const char *title = d->options ? "Display    Tab › Theme" : "Theme    Tab › Display";
    label(d, b.x + 16, b.y + 7, title, strlen(title), accent);
    int top = b.y + 44;
    int count = d->options ? DISPLAY_COUNT : theme_count();
    for (int i = theme_first(d, b); i < count && top + d->step <= b.y + b.h - 44; i++) {
        if (d->options) {
            const char *names[] = {"Line numbers",   "File tree",     "Tree side",
                                   "Search preview", "Remote images", "Tables",
                                   "Tree width",     "Text width",    "Math"};
            const char *on[] = {"On", "Shown", "Right", "Full line", "Auto", "Compact"};
            const char *off[] = {"Off", "Hidden", "Left", "Snippet", "On demand", "Wrap"};
            char size[32];
            const char *value = size;
            if (i == TREE_WIDTH)
                snprintf(size, sizeof size, "< %d px >", d->draft[i]);
            else if (i == TEXT_WIDTH) {
                if (d->draft[i])
                    snprintf(size, sizeof size, "< %d >", d->draft[i]);
                else
                    value = "< Auto >";
            } else if (i == FORMULA_OPTION) {
                const char *modes[] = {"< Auto >", "< Image >", "< Unicode >"};
                value = modes[d->draft[i]];
            } else
                value = d->draft[i] ? on[i] : off[i];
            if (i == d->option) rect(d, b.x, top, b.w, d->step, theme.selected);
            label(d, b.x + 18, top + 2, names[i], strlen(names[i]), ink);
            label(d, b.x + b.w - 18 - width(d, value, strlen(value)), top + 2, value, strlen(value),
                  accent);
            top += d->step;
            continue;
        }
        Theme swatch = theme_get(i);
        if (i == theme.index) rect(d, b.x, top, b.w, d->step, theme.selected);
        label(d, b.x + 18, top + 2, theme_name(i), strlen(theme_name(i)), ink);
        int x = b.x + b.w - 104;
        rect(d, x, top + 4, 88, d->step - 8, swatch.code);
        for (int k = 0; k < 4; k++)
            rect(d, x + 8 + k * 19, top + 11, 14, d->step - 22, swatch.syntax[SYNTAX_KEYWORD + k]);
        top += d->step;
    }
    const char *hint = d->options ? "← →   Enter Apply" : "Enter Apply";
    label(d, b.x + 16, b.y + b.h - 38, hint, strlen(hint), theme.muted);
    label(d, b.x + b.w * 2 / 3, b.y + b.h - 38, "Esc Cancel", 10, theme.muted);
}

static void theme_close(Desktop *d, bool save_changes)
{
    d->themes = false;
    if (save_changes) {
        d->compact = d->draft[TABLE_OPTION];
        d->tree.preferred = d->draft[TREE_WIDTH];
        d->text_width = d->draft[TEXT_WIDTH];
        d->diagrams.formula_mode = d->draft[FORMULA_OPTION];
        d->numbers = d->draft[0];
        d->right_tree = d->draft[2];
        d->full_line = d->draft[3];
        d->diagrams.auto_images = d->draft[4];
        if (d->tree.shown != d->draft[1]) {
            d->tree.shown = d->draft[1];
            if (d->tree.shown)
                refresh_tree(d);
            else if (d->tree.focused)
                focus_tree(d, false);
            d->rewatch = true;
        }
        d->layout = true;
    }
    if (!save_changes)
        apply_theme(d->previous_theme);
    else if (!d->temporary_settings && !theme_save(theme.index))
        d->notice = "Cannot save theme";
    else
        d->notice = theme_name(theme.index);
}

static void theme_open(Desktop *d)
{
    theme_chosen = true;
    d->themes = true;
    d->options = false;
    d->option = 0;
    d->draft[TABLE_OPTION] = d->compact;
    d->draft[TREE_WIDTH] = d->tree.preferred;
    d->draft[TEXT_WIDTH] = d->text_width;
    d->draft[FORMULA_OPTION] = d->diagrams.formula_mode;
    d->draft[0] = d->numbers;
    d->draft[1] = d->tree.shown;
    d->draft[2] = d->right_tree;
    d->draft[3] = d->full_line;
    d->draft[4] = d->diagrams.auto_images;
    d->previous_theme = theme.index;
    d->follow = false;
    completion_clear(&d->completion);
}

static const char *const shortcuts[][3] = {
    {"Ctrl+1 / 2 / 3", "Hybrid / source / preview", "混合 源码 预览"},
    {"F8   Tab", "Theme / display settings", "主题 显示设置"},
    {"F4", "Line numbers", "行号"},
    {"F7", "Vim mode", "模式"},
    {"Ctrl+N / O", "New / open", "新建 打开"},
    {"Ctrl+S", "Save", "保存"},
    {"Ctrl+Shift+S", "Save as", "另存为"},
#ifdef XIE_BROWSER_DOWNLOAD
    {"Ctrl+Shift+M", "Download Markdown", "下载 Markdown"},
#endif
    {"Ctrl+P", "Switch notes", "切换笔记"},
    {"Ctrl+Shift+P", "Filter open tabs", "标签列表 路径筛选"},
    {"Tabs Ctrl+W", "Close selected tab", "标签列表 关闭选中项"},
    {"Preview   gt / gT", "Next / previous tab", "预览 上一标签 下一标签"},
    {"Preview   1–9 / 0", "Tab number / last tab", "预览 标签编号 最后标签"},
    {"Preview   T / x", "Tab picker / close tab", "预览 标签列表 关闭标签"},
    {"Ctrl+Tab", "Next tab", "下一标签"},
    {"Ctrl+W", "Close tab", "关闭标签"},
    {"Ctrl+E", "Toggle file tree", "文件树 显示 隐藏"},
    {"F6 / F5", "Focus tree / refresh", "文件树 焦点 刷新"},
    {"Tree Enter / t", "Reuse tab / open separately", "文件树 打开 复用标签 新标签"},
    {"Tree r", "Move tree to opposite side", "文件树 左右 位置"},
    {"Search Ctrl+N / P", "Next / previous result", "项目搜索 结果 上下"},
    {"Preview q", "Quit", "预览 退出"},
    {"Ctrl+[ / ]", "Adjust tree width", "文件树 宽度"},
    {"Ctrl+F / F3", "Find / next match (preview: n / N)", "查找 搜索 匹配"},
    {"Ctrl+Shift+F", "Search project", "项目搜索 全局搜索"},
    {"Ctrl+Shift+O", "Outline", "大纲 标题"},
    {"Ctrl+L", "Go to line", "跳转行号"},
    {"Ctrl+Enter", "Follow link / open original image", "打开链接 图片 原图"},
    {"Preview Enter", "Inspect picture or table", "预览 图片 表格 全屏"},
    {"Alt+← / →", "Back / forward", "后退 前进"},
    {"Ctrl+B", "Backlinks", "反向链接 入链"},
    {"Ctrl+G", "Incoming / outgoing", "入链 出链 双向链接"},
    {"Ctrl+Shift+G", "Local graph", "局部关系图 图谱"},
    {"Tab / Shift+Tab", "Indent / outdent", "缩进"},
    {"Ctrl+← / →", "Move by word", "单词 移动"},
    {"Ctrl+Bksp / Del", "Delete by word", "单词 删除"},
    {"Ctrl+U / K", "Erase to line start / end", "删除 行首 行尾"},
    {"Insert  Ctrl+A / E", "Line start / end", "插入 行首 行尾"},
    {"Insert  Ctrl+W", "Delete previous word", "插入 删除 单词"},
    {"Preview i  Ctrl+W", "Delete previous word", "预览 混合编辑 删除 单词"},
    {"Ctrl+Z / Y", "Undo / redo", "撤销 重做"},
    {"Tree   y / Y", "Copy path / name", "文件树 复制 路径 文件名"},
#ifdef __EMSCRIPTEN__
    {"Tree   c / q", "Settings / exit instructions", "文件树 设置 退出提示"},
#else
    {"Tree   c / q", "Settings / quit", "文件树 设置 退出"},
#endif
    {"Preview   j / k", "Down / up", "预览 上下 滚动"},
    {"Preview   d / u", "Half page down / up", "预览 翻页"},
    {"Preview   gg / G", "First / last row", "预览 首行 末行"},
    {"Preview   V  y", "Select lines and copy", "预览 整行选择 复制"},
    {"Preview   yy", "Copy current line", "预览 复制 当前行"},
    {"Preview   i / I", "Hybrid / source", "预览 编辑 混合 源码"},
    {"Preview   /", "Search project", "预览 项目搜索"},
    {"Preview   o / f", "Outline / anchors", "预览 大纲 锚点"},
    {"F9 / Ctrl+R", "Edit Markdown table", "表格 编辑 单元格"},
    {"Cell Tab / Shift+Tab", "Next / previous cell", "表格 单元格 切换"},
    {"Cell Ctrl+N / D", "Insert / delete row", "表格 插行 删除行"},
    {"Cell Ctrl+G / K", "Insert / delete column", "表格 插列 删除列"},
    {"Cell Ctrl+L", "Cycle alignment", "表格 对齐"},
    {"Cell Enter / Esc", "Apply / cancel draft", "表格 提交 取消 草稿"},
    {"Table h / l", "Jump between columns", "全屏表格 横移 跳列"},
    {"Table H / L", "Pan half a page", "全屏表格 横移 半页"},
    {"Vim   i / Esc", "Insert / normal", "插入 普通"},
    {"Vim   v / V", "Select text / lines", "选择 整行"},
    {"Vim   /  n  N", "Find / next / previous", "搜索 查找 匹配"},
    {"Vim   :w  :q", "Save / close", "保存 关闭"}};

static SDL_Rect help_box(Desktop *d)
{
    int w = SDL_min(560, d->width - 16), h = SDL_min(d->height - 16, 88 + 16 * d->step);
    return (SDL_Rect){(d->width - w) / 2, (d->height - h) / 2, w, h};
}

static int help_page(Desktop *d)
{
    return SDL_max(1, (help_box(d).h - 88) / d->step);
}

static size_t preedit_offset(const char *text, size_t len, size_t pos, Sint32 units)
{
    /* SDL forwards IMM32 UTF-16 offsets on Windows. Wayland and Cocoa
       convert their native ranges to Unicode code point counts. */
    while (pos < len && units > 0) {
        size_t next = next_byte(text, pos, len);
#ifdef _WIN32
        if (next - pos == 4 && --units == 0) break;
#endif
        units--;
        pos = next;
    }
    return pos;
}

static void set_preedit(char **text, PreeditRange *range, const SDL_TextEditingEvent *edit)
{
    SDL_free(*text);
    *text = edit && edit->text && *edit->text ? SDL_strdup(edit->text) : NULL;
    *range = (PreeditRange){0};
    if (!*text) return;
    size_t n = strlen(*text);
    range->start = edit->start < 0 ? n : preedit_offset(*text, n, 0, edit->start);
    range->end = preedit_offset(*text, n, range->start, edit->length);
}

/* Keep the insertion point visible even if the preedit exceeds the field.
   Some backends use only the rectangle, ignoring SDL's extra cursor offset. */
static void draw_preedit(Desktop *d, SDL_Rect *caret, const char *text, PreeditRange range,
                         int left, int right, SDL_Color background)
{
    size_t len = strlen(text);
    int w = width(d, text, len);
    int start = width(d, text, range.start), end = width(d, text, range.end);
    int limit = SDL_max(left, right - 2);
    int x = SDL_min(caret->x, SDL_max(left, limit - w));
    x = SDL_min(x, limit - start);
    SDL_Rect clip = {left, caret->y, SDL_max(1, right - left), caret->h + 1};
    SDL_SetRenderClipRect(d->renderer, &clip);
    rect(d, x, caret->y, w + 2, caret->h, background);
    if (end > start) rect(d, x + start, caret->y, end - start, caret->h, theme.selected);
    label(d, x, caret->y, text, len, accent);
    rect(d, x, caret->y + caret->h, w, 1, accent);
    caret->x = SDL_clamp(x + start, left, limit);
    rect(d, caret->x, caret->y, 2, caret->h, accent);
    SDL_SetRenderClipRect(d->renderer, NULL);
}

/* SDL positions the IME in window units. Layout uses renderer units. */
static void input_area(Desktop *d, SDL_Rect caret)
{
    if (!d->window) return;
#ifndef __EMSCRIPTEN__
    float x, y, right, bottom;
    if (!SDL_RenderCoordinatesToWindow(d->renderer, caret.x, caret.y, &x, &y) ||
        !SDL_RenderCoordinatesToWindow(d->renderer, caret.x + caret.w, caret.y + caret.h, &right,
                                       &bottom))
        return;
    caret = (SDL_Rect){SDL_roundf(x), SDL_roundf(y), SDL_max(1, SDL_roundf(right - x)),
                       SDL_max(1, SDL_roundf(bottom - y))};
#endif
    SDL_SetTextInputArea(d->window, &caret, 0);
}

static void draw_filter(Desktop *d, SDL_Rect box, const char *title, const char *hint)
{
    const char *query = d->panel_query.len ? d->panel_query.data : "";
    label(d, box.x + 12, box.y + 7, title, strlen(title), accent);
    SDL_Rect input = {box.x + 92, box.y + 5, box.w - 104, 34};
    SDL_SetRenderClipRect(d->renderer, &input);
    const char *ime = d->panel_ime ? d->panel_ime : "";
    int w = width(d, query, d->panel_query.len), pending = width(d, ime, strlen(ime));
    int x = input.x - SDL_max(0, w + pending + 3 - input.w);
    if (!*query && !*ime && !d->panel_typing) {
        label(d, x, box.y + 7, hint, strlen(hint), theme.muted);
    } else {
        label(d, x, box.y + 7, query, d->panel_query.len, ink);
        if (!*ime) rect(d, x + w, box.y + 8, 2, 25, accent);
    }
    SDL_SetRenderClipRect(d->renderer, NULL);
    SDL_Rect caret = {SDL_max(input.x, x + w), box.y + 7, 2, 25};
    if (*ime) draw_preedit(d, &caret, ime, d->panel_range, input.x, input.x + input.w, theme.panel);
    input_area(d, caret);
#ifdef XIE_BROWSER_IME
    browser_ime_position(caret.x, caret.y, caret.h);
#endif
}

static void reset_filter(Desktop *d, bool typing)
{
    d->panel_typing = typing;
    xie_buf_free(&d->panel_query);
    SDL_free(d->panel_ime);
    d->panel_ime = NULL;
}

static void filter_backspace(Desktop *d)
{
    xie_buffer *q = &d->panel_query;
    if (!q->len) return;
    const char *p = q->data + q->len;
    SDL_StepBackUTF8(q->data, &p);
    xie_buf_delete(q, (size_t)(p - q->data), q->len);
}

static void picker_filter(Desktop *d)
{
    d->picker_count = 0;
    if (xie_grow((void **)&d->picker_rows, &d->picker_capacity, d->ntabs, sizeof(size_t))) return;
    for (size_t i = 0; i < d->ntabs; i++) {
        const char *path = d->tabs[i]->path;
        if (d->panel_query.len && catalog_match(path ? path : "Untitled", d->panel_query.data) < 0)
            continue;
        d->picker_rows[d->picker_count++] = i;
    }
    if (d->picked_tab >= d->picker_count) d->picked_tab = d->picker_count ? d->picker_count - 1 : 0;
}

static void dismiss_picker(Desktop *d)
{
    d->picker = false;
    reset_filter(d, false);
    if (d->tree.focused) SDL_StopTextInput(d->window);
}

static void open_picker(Desktop *d, bool typing)
{
    reset_filter(d, typing);
    if (d->tree.focused) SDL_StartTextInput(d->window);
    reader_reset(d);
    completion_clear(&d->completion);
    d->picker = true;
    d->picked_tab = tab_number(d);
    picker_filter(d);
    d->follow = d->drag = false;
}

static SDL_Rect picker_box(Desktop *d)
{
    SDL_Rect b = help_box(d);
    b.h = 88 + (int)SDL_min((size_t)help_page(d), SDL_max(d->picker_count, (size_t)1)) * d->step;
    b.y = (d->height - b.h) / 2;
    return b;
}

static size_t picker_start(Desktop *d)
{
    size_t page = (size_t)help_page(d);
    return d->picked_tab >= page ? d->picked_tab + 1 - page : 0;
}

static void draw_picker(Desktop *d)
{
    picker_filter(d);
    SDL_Rect b = picker_box(d);
    rect(d, b.x - 1, b.y - 1, b.w + 2, b.h + 2, theme.border);
    rect(d, b.x, b.y, b.w, b.h, paper);
    char text[80];
    draw_filter(d, b, "Tabs", d->panel_typing ? "Filter by path" : "/  Filter by path");
    if (!d->picker_count) label(d, b.x + 14, b.y + 46, "No matches", 10, theme.muted);
    size_t start = picker_start(d);
    for (size_t i = start; i < d->picker_count && i - start < (size_t)help_page(d); i++) {
        size_t index = d->picker_rows[i];
        Tab *tab = d->tabs[index];
        int y = b.y + 44 + (int)(i - start) * d->step;
        if (i == d->picked_tab) rect(d, b.x, y, b.w, d->step, theme.selected);
        if (tab == d->tab) rect(d, b.x + 3, y + 3, 3, d->step - 6, accent);
        snprintf(text, sizeof text, "%zu%s", index + 1,
                 tab->external                       ? "!"
                 : xie_undo_clean(&tab->doc.history) ? ""
                                                     : "*");
        label(d, b.x + 14, y + 2, text, strlen(text), accent);
        const char *name = basename_of(tab->path);
        SDL_Rect clip = {b.x + 68, y, b.w - 82, d->step};
        SDL_SetRenderClipRect(d->renderer, &clip);
        label(d, clip.x, y + 2, name, strlen(name), ink);
        if (tab->path && name > tab->path) {
            int x = clip.x + width(d, name, strlen(name)) + 16;
            label(d, x, y + 2, tab->path, (size_t)(name - tab->path), theme.muted);
        }
        SDL_SetRenderClipRect(d->renderer, NULL);
    }
    snprintf(text, sizeof text, "%zu / %zu    Enter  Open    %s  Close    Esc  Cancel",
             d->picker_count, d->ntabs, d->panel_typing ? "Ctrl+W" : "x");
    label(d, b.x + 14, b.y + b.h - 38, text, strlen(text), theme.muted);
}

static void close_selected_tab(Desktop *d, Tab *selected)
{
    if (!confirm_tab_close(d, selected)) return;
    for (size_t i = 0; i < d->ntabs; i++) {
        if (d->tabs[i] == selected) {
            remove_tab_at(d, i);
            return;
        }
    }
}

static SDL_Rect close_box(const Desktop *d)
{
    int w = SDL_clamp(d->width - 16, 1, 460);
    int h = SDL_clamp(d->height - 16, 1, 3 * d->step + 56);
    return (SDL_Rect){(d->width - w) / 2, (d->height - h) / 2, w, h};
}

static SDL_Rect close_button(const Desktop *d, int choice)
{
    SDL_Rect b = close_box(d);
    int w = SDL_max(1, (b.w - 24) / 3);
    return (SDL_Rect){b.x + 12 + w * choice, b.y + b.h - d->step - 22, SDL_max(1, w - 4),
                      d->step + 8};
}

static void draw_close_confirm(Desktop *d)
{
    SDL_Rect b = close_box(d);
    rect(d, b.x - 1, b.y - 1, b.w + 2, b.h + 2, theme.border);
    rect(d, b.x, b.y, b.w, b.h, paper);
    const char *title = "Save changes before closing?";
    label(d, b.x + 14, b.y + 10, title, strlen(title), ink);
    const char *name = d->closing->path ? d->closing->path : "Untitled";
    int used;
    size_t fit = tab_prefix(d, name, b.w - 28, &used);
    if (fit) label(d, b.x + 14, b.y + d->step + 12, name, fit, theme.muted);
    if (fit < strlen(name))
        label(d, b.x + 14 + used, b.y + d->step + 12, "…", strlen("…"), theme.muted);
    static const char *const names[] = {"Cancel", "Discard", "Save"};
    for (int i = 0; i < 3; i++) {
        SDL_Rect r = close_button(d, i);
        const char *s = names[i];
        int w = width(d, s, strlen(s));
        rect(d, r.x, r.y, r.w, r.h, i == d->close_choice ? theme.selected : theme.panel);
        if (i == d->close_choice) rect(d, r.x, r.y + r.h - 2, r.w, 2, accent);
        label(d, r.x + SDL_max(1, (r.w - w) / 2), r.y + 4, s, strlen(s), ink);
    }
}

static void close_written(Desktop *d)
{
    d->prompt = BODY;
#ifdef __EMSCRIPTEN__
    d->close_after_save = d->saving == d->tab ? CLOSE_DOCUMENT : KEEP_OPEN;
#else
    d->close_after_save = KEEP_OPEN;
    if (xie_undo_clean(&d->tab->doc.history)) remove_tab(d);
#endif
}

static void resolve_close(Desktop *d, int choice)
{
    Tab *target = d->closing;
    d->closing = NULL;
    if (!choice) return;
    if (d->picker) dismiss_picker(d);
    if (choice == 1) {
        for (size_t i = 0; i < d->ntabs; i++) {
            if (d->tabs[i] != target) continue;
            remove_tab_at(d, i);
            return;
        }
        return;
    }
#ifdef __EMSCRIPTEN__
    if (d->saving) {
        d->notice = "Saving...";
        return;
    }
#endif
    if (d->tab != target && !visit(d, target)) return;
    if (!target->path) {
        ask(d, SAVE_AS);
        if (d->prompt == SAVE_AS) d->close_after_save = CLOSE_DOCUMENT;
    } else if (save(d))
        close_written(d);
}

static bool close_event(Desktop *d, const SDL_Event *ev)
{
    if (ev->type == SDL_EVENT_KEY_DOWN && !ev->key.repeat) {
        switch (ev->key.key) {
        case SDLK_ESCAPE:
            resolve_close(d, 0);
            break;
        case SDLK_LEFT:
        case SDLK_RIGHT:
        case SDLK_TAB: {
            bool back = ev->key.key == SDLK_LEFT ||
                        (ev->key.key == SDLK_TAB && (ev->key.mod & SDL_KMOD_SHIFT));
            d->close_choice = (d->close_choice + (back ? 2 : 1)) % 3;
            break;
        }
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            resolve_close(d, d->close_choice);
            break;
        }
    } else if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
        SDL_Point p = {(int)ev->button.x, (int)ev->button.y};
        for (int i = 0; i < 3; i++) {
            SDL_Rect r = close_button(d, i);
            if (SDL_PointInRect(&p, &r)) {
                resolve_close(d, i);
                break;
            }
        }
    } else if (ev->type == SDL_EVENT_WINDOW_RESIZED ||
               ev->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
        d->layout = true;
    else
        return ev->type == SDL_EVENT_WINDOW_EXPOSED;
    return true;
}

static void picker_close_tab(Desktop *d)
{
    if (!d->picker_count) return;
    close_selected_tab(d, d->tabs[d->picker_rows[d->picked_tab]]);
    if (d->quit || d->prompt) return;
    picker_filter(d);
    d->picker = true;
}

static void help_toggle(Desktop *d, bool open)
{
    d->help = open;
    d->help_first = 0;
    reset_filter(d, false);
    d->drag = false;
    if (d->tree.focused) {
        if (open)
            SDL_StartTextInput(d->window);
        else
            SDL_StopTextInput(d->window);
    }
}

static void draw_help(Desktop *d)
{
    SDL_Rect box = help_box(d);
    int page = help_page(d), count = 0;
    size_t rows[SDL_arraysize(shortcuts)];
    const char *query = d->panel_query.len ? d->panel_query.data : "";
    for (size_t i = 0; i < SDL_arraysize(shortcuts); i++) {
        if (!*query || SDL_strcasestr(shortcuts[i][0], query) ||
            SDL_strcasestr(shortcuts[i][1], query) || SDL_strcasestr(shortcuts[i][2], query))
            rows[count++] = i;
    }
    d->help_count = count;
    d->help_first = SDL_clamp(d->help_first, 0, SDL_max(0, count - page));
    rect(d, box.x - 1, box.y - 1, box.w + 2, box.h + 2, theme.border);
    rect(d, box.x, box.y, box.w, box.h, paper);
    draw_filter(d, box, "Filter", "Type a shortcut or action");
    if (!count) label(d, box.x + 12, box.y + 46, "No matches", 10, theme.muted);
    int col = SDL_min(226, box.w / 2);
    for (int i = 0; i < page && i + d->help_first < count; i++) {
        int y = box.y + 44 + i * d->step;
        if (i % 2 == 0) rect(d, box.x, y, box.w, d->step, theme.panel);
        const char *const *item = shortcuts[rows[i + d->help_first]];
        bool chinese = *query && SDL_strcasestr(item[2], query);
        for (int j = 0; j < 2; j++) {
            const char *text = item[j && chinese ? 2 : j];
            SDL_Rect clip = {box.x + j * col, y, j ? box.w - col : col, d->step};
            SDL_SetRenderClipRect(d->renderer, &clip);
            label(d, clip.x + 12, y + 2, text, strlen(text), j ? ink : accent);
        }
    }
    SDL_SetRenderClipRect(d->renderer, NULL);
    char footer[96];
    snprintf(footer, sizeof footer, "%d / %d    Esc  Close    ↑ ↓  Scroll    Ctrl+U  Clear",
             SDL_min(count, d->help_first + page), count);
    label(d, box.x + 12, box.y + box.h - 36, footer, strlen(footer), theme.muted);
}

static void draw_draft(Desktop *d, int bottom)
{
    TableEdit *t = &d->cell;
    Grid *grid = &d->draft_grid;
    if (t->rebuild) {
        if (!grid_build(grid, &t->view, d->font, d->styles[1], SDL_max(1, d->width - 36), false)) {
            grid_free(grid);
            return;
        }
        t->rebuild = 0;
    }
    if (t->row >= grid->count || t->col >= grid->rows[t->row].columns) return;
    GridCell *cell = &grid->rows[t->row].cells[t->col];
    int available = SDL_max(1, d->width - 36);
    d->table_x = SDL_max(0, cell->natural - SDL_max(0, available - cell->full) / 2);
    int room = SDL_max(1, (bottom - body_top(d)) / d->step);
    size_t first = t->row;
    int before = room / 2;
    while (first > 2 && t->view.lines[first - 1].hard_rows <= (size_t)before) {
        before -= (int)t->view.lines[--first].hard_rows;
    }
    int y = body_top(d);
    rect(d, 0, y, d->width, SDL_max(0, bottom - y), paper);
    for (size_t i = 0; i < grid->count && room > 0; i = i ? i + 1 : SDL_max(first, (size_t)2)) {
        size_t parts = t->view.lines[i].hard_rows;
        if (i < t->row) parts = SDL_min(parts, (size_t)(room - 1));
        for (size_t part = 0; part < parts && room > 0; part++, room--, y += d->step)
            draw_grid_row(d, i, part, y, true);
    }
}

#ifdef __EMSCRIPTEN__
static int clipboard_left(Desktop *d)
{
    return d->prompt || d->tree.focused || d->modal || d->composition || d->width < 280
               ? d->width
               : d->width - 160;
}

static int actions_left(Desktop *d)
{
    int left = clipboard_left(d);
#ifdef XIE_BROWSER_DOWNLOAD
    if (left < d->width && d->width >= 360) left -= 80;
#endif
    return left;
}

#ifdef XIE_BROWSER_DOWNLOAD
static void download_markdown(Desktop *d)
{
    const char *name = basename_of(d->tab->path);
    if (!note_markdown(name)) name = "Untitled.md";
    xie_buffer out = {0};
    bool ok = !edit_encode(&d->tab->doc, &out) && browser_download(name, out.data, out.len);
    xie_buf_free(&out);
    d->notice = ok ? "Download requested" : "Download unavailable";
}
#endif
#endif

#if defined(__EMSCRIPTEN__) && !defined(XIE_WEB_HEADLESS)
static const char *browser_copy(void *context);
static const char *browser_cut(void *context);

/* Keyboard, menus and accessibility commands can all dispatch copy/cut.
   An empty listener would overwrite the system clipboard with an empty string. */
static void browser_selection(Desktop *d)
{
    static bool copying, cutting;
    Edit *e = active(d);
    bool copy = e->anchor != e->caret && !d->tree.focused && !d->help && !d->picker && !d->themes &&
                !d->closing && !d->viewer.shown && !d->table && !d->composition &&
                (!d->modal || d->prompt || d->vim.mode == VIM_INSERT);
    bool cut = copy && (d->prompt || d->tab->mode != VIEW_PREVIEW);
    if (copy != copying) {
        if (copy)
            copy_js(browser_copy, d);
        else
            remove_copy_js();
        copying = copy;
    }
    if (cut != cutting) {
        if (cut)
            cut_js(browser_cut, d);
        else
            remove_cut_js();
        cutting = cut;
    }
}
#endif

static bool paint(Desktop *d)
{
    theme_dirty = false;
    Edit *e = &d->tab->doc;
    size_t cursor = d->modal ? vim_cursor(&d->vim, e) : d->line_select ? d->line_cursor : e->caret;
    /* Preedit replaces the selection from its lower byte offset. Preserve
       both endpoints until SDL commits or cancels the composition. */
    if (d->composition && !d->prompt) cursor = SDL_min(e->anchor, e->caret);
    bool reflow =
        !d->layout && (d->media_ready || d->tab->mode != d->view.mode || view_moved(&d->view, e));
    size_t before = reflow ? row_index(d, cursor) : 0;
    size_t first = d->tab->first;
    bool pinned = reflow && before >= first && before - first < (size_t)d->page;
    /* The caret can be off screen after scrolling. Keep the first visible source
       position and the intra-block row when an earlier image changes height. */
    bool pin_top = reflow && d->media_ready && !pinned && first < d->count;
    size_t top = pin_top ? d->rows[first].start : 0;
    size_t part = pin_top ? d->rows[first].part : 0;
    d->media_ready = false;
    if ((reflow || d->layout) && !layout(d)) return false;
    if (d->completion.refresh) update_completion(d);
    size_t current = row_index(d, cursor);
    if (d->center) {
        size_t hit = e->anchor == e->caret ? current : row_index(d, e->anchor);
        d->tab->first = view_center_first(d->count, (size_t)d->page, hit);
        d->center = false;
    } else if (pinned) {
        size_t distance = before - first;
        d->tab->first = current > distance ? current - distance : 0;
    } else if (pin_top) {
        size_t base = row_index(d, top);
        base -= d->rows[base].part;
        while (part && base + 1 < d->count && d->rows[base + 1].part) {
            base++;
            part--;
        }
        d->tab->first = base;
    }
    if (d->follow) {
        if (current < d->tab->first) d->tab->first = current;
        if (current >= d->tab->first + d->page) d->tab->first = current + 1 - d->page;
        d->follow = false;
    }
    SDL_SetRenderDrawColor(d->renderer, paper.r, paper.g, paper.b, 255);
    SDL_RenderClear(d->renderer);
    if (d->viewer.shown) {
        Diagram *pic = viewing(d);
        if (pic) {
            draw_picture(d, pic);
            goto present;
        }
        d->viewer.shown = false;
    }
    if (d->table) {
        draw_table(d);
        goto present;
    }
    size_t a = SDL_min(e->anchor, e->caret), b = SDL_max(e->anchor, e->caret);
    bool graph_visible = d->prompt == SWITCH && (d->graph || d->global);
    if (!graph_visible) draw_tabs(d);
    const ViewLine *previous = NULL;
    const xie_buffer *query = &d->tab->query.text;
    d->matched_line = NULL;
    SDL_Rect caret = {d->margin, body_top(d), 2, d->step - 6};
    for (size_t i = d->tab->first; !graph_visible && i < d->count && i < d->tab->first + d->page;
         i++) {
        Row row = d->rows[i];
        int y = body_top(d) + (int)(i - d->tab->first) * d->step;
        if (d->numbers && !row.left && !row.part) {
            char number[32];
            snprintf(number, sizeof number, "%zu", row.line->number);
            int x = d->margin - 16 - width(d, number, strlen(number));
            label(d, x, y, number, strlen(number),
                  row.line == d->rows[current].line ? accent : theme.muted);
        }
        if (d->line_select && a <= row.end && b > row.start)
            rect(d, d->margin - 6, y, 3, d->step, accent);
        if (row.diagram) {
            int remaining = row.diagram->height - (int)row.part * d->step;
            prepare_picture(d, row.diagram, d->margin, y, row.diagram->width,
                            SDL_min(d->step, remaining));
            diagram_draw(row.diagram, d->renderer, d->margin, y, d->step, row.part);
            continue;
        }
        if (row.line->kind == XIE_BLOCK_CODE)
            rect(d, d->margin, y, d->body_width, d->step, theme.code);
        if (d->tab->show_matches && query->len && previous != row.line) {
            previous = row.line;
            d->matched_line =
                view_matches(e, row.line, query->data, query->len, &d->matches, &d->match_capacity)
                    ? row.line
                    : NULL;
        }
        if (!row.grid) draw_matches(d, &row, row.left, row.right, 0, y);
        if (!row.grid && a != b && a <= row.end && b > row.start) {
            size_t from, to;
            view_selection(row.line, a, b, &from, &to);
            int left = xpos(d, row, view_source(row.line, from));
            int right = xpos(d, row, view_source(row.line, to));
            rect(d, left, y, SDL_max(3, right - left), d->step, theme.selected);
        }
        if (row.grid)
            draw_grid_row(d, row.line - d->view.lines, row.part, y, false);
        else
            draw_row(d, row, y);
        if (i == current && !d->prompt && !d->tree.focused) {
            caret.x = xpos(d, row, cursor);
            caret.y = y;
            rect(d, caret.x, y, 2, caret.h, accent);
            if (d->modal && d->vim.mode != VIM_INSERT) {
                int w = xpos(d, row, edit_step(e, cursor, 1)) - caret.x;
                rect(d, caret.x, y + caret.h - 3, SDL_max(8, w), 3, accent);
            }
        }
    }
    d->matched_line = NULL;
    int bottom = d->height - 42;
    if (d->tree.shown && !graph_visible) draw_tree(d);
    if (d->prompt == SWITCH) {
        if (!choices(d)) return false;
        if (d->global)
            draw_search(d);
        else if (d->graph)
            draw_graph(d);
        else
            draw_choices(d);
    }
    if (d->prompt == CELL) draw_draft(d, bottom - (d->notice ? d->step : 0));
    rect(d, 0, bottom, d->width, 42, theme.panel);
    if (d->prompt) {
        Edit *field = active(d);
        const char *title = d->prompt == EX     ? ":"
                            : d->prompt == LINE ? "Line"
                            : d->prompt == SWITCH
                                ? (d->show_outline    ? (d->anchors ? "Anchor" : "Outline")
                                   : d->global        ? "Search"
                                   : d->catalog.focus ? (d->graph          ? "Graph"
                                                         : d->catalog.both ? "Links"
                                                                           : "Refs")
                                                      : "Jump")
                            : d->prompt == FIND ? "Find"
                            : d->prompt == OPEN ? "Open"
                                                : "Save as";
        char position[64];
        if (d->prompt == CELL) {
            SDL_snprintf(position, sizeof position, "%zu,%zu", d->cell.row ? d->cell.row : 1,
                         d->cell.col + 1);
            title = position;
        }
        label(d, 18, bottom + 6, title, strlen(title), accent);
        int offset = width(d, field->text.data, field->caret);
        int other = width(d, field->text.data, field->anchor);
        int insertion = d->composition && field->anchor < field->caret ? other : offset;
        int x = SDL_min(112, d->width - insertion - 15);
        SDL_Rect clip = {110, bottom, d->width - 110, 42};
        SDL_SetRenderClipRect(d->renderer, &clip);
        rect(d, x + SDL_min(offset, other), bottom + 5, abs(offset - other), caret.h,
             theme.selected);
        label(d, x, bottom + 6, field->text.data, field->text.len, ink);
        SDL_SetRenderClipRect(d->renderer, NULL);
        caret.x = x + insertion;
        caret.y = bottom + 6;
        rect(d, caret.x, caret.y, 2, caret.h, accent);
        if (d->notice) {
            rect(d, 0, bottom - d->step, d->width, d->step, paper);
            label(d, 18, bottom - d->step, d->notice, strlen(d->notice), accent);
        }
    } else {
        char status[512];
        const char *mode = d->tab->mode == VIEW_HYBRID   ? "Hybrid"
                           : d->tab->mode == VIEW_SOURCE ? "Source"
                                                         : "Preview";
        char modal[48] = "";
        if (d->line_select)
            SDL_strlcpy(modal, "SELECT LINES  ", sizeof modal);
        else if (d->pending_reader)
            snprintf(modal, sizeof modal, "%c…  ", d->pending_reader);
        else if (d->tab->preview_edit)
            SDL_strlcpy(modal, "Esc :w :q  ", sizeof modal);
        if (d->modal) {
            const Vim *v = &d->vim;
            const char *names[] = {"NORMAL", "INSERT", "VISUAL", "V-LINE"};
            char count[12] = "", repeat[12] = "";
            if (v->count) snprintf(count, sizeof count, "%u", v->count);
            if (v->repeat) snprintf(repeat, sizeof repeat, "%u", v->repeat);
            snprintf(modal, sizeof modal, "%s  %s%c%s%s  ", names[v->mode], repeat,
                     v->op ? v->op : ' ', count, v->g ? "g" : "");
        }
        if (d->tab->mode == VIEW_PREVIEW && !*modal && !d->tree.focused) {
            for (size_t i = d->tab->first; i < d->count && i < d->tab->first + d->page; i++) {
                if (!d->rows[i].grid) continue;
                if (d->rows[i].grid->natural > d->body_width)
                    SDL_strlcpy(modal, "Enter  Full table    ", sizeof modal);
                break;
            }
        }
        char progress[8] = "";
        if (d->tab->mode == VIEW_PREVIEW)
            snprintf(progress, sizeof progress, "%u%%  ", view_progress(d->count, current));
        snprintf(status, sizeof(status), "%s%s%s%s    %s    %zu / %zu    %s    %s", modal, progress,
                 d->tab->external              ? "! Disk changed  "
                 : xie_undo_clean(&e->history) ? ""
                                               : "* ",
                 d->tab->path ? d->tab->path : "Untitled", mode, current + 1, d->count,
                 e->eol == XIE_EOL_CRLF ? "CRLF" : "LF",
                 d->notice          ? d->notice
                 : d->diagram_error ? "Preview unavailable — showing source"
                 : d->tree.focused  ? "Tab  Editor    /  Search    F5  Refresh"
                 : d->tab->mode == VIEW_PREVIEW && d->rows[current].line->remote
                     ? (d->rows[current].line->remote == 2 ? "Loading image"
                                                           : "Enter  Load remote image")
                     : "Ctrl+F  Find");
#ifdef __EMSCRIPTEN__
        int left = clipboard_left(d);
        if (left < d->width) {
            bool selected = e->caret != e->anchor;
            bool writable = d->tab->mode != VIEW_PREVIEW && d->private_clipboard;
            rect(d, left, bottom + 9, 1, 24, accent);
            label(d, left + 17, bottom + 6, "复制", strlen("复制"), selected ? accent : ink);
            label(d, left + 97, bottom + 6, "粘贴", strlen("粘贴"), writable ? accent : ink);
            int start = actions_left(d);
            if (start < left) label(d, start + 17, bottom + 6, "下载", strlen("下载"), accent);
            SDL_Rect clip = {0, bottom, start - 6, 42};
            SDL_SetRenderClipRect(d->renderer, &clip);
        }
#endif
        label(d, 18, bottom + 6, status, strlen(status), accent);
#ifdef __EMSCRIPTEN__
        if (left < d->width) SDL_SetRenderClipRect(d->renderer, NULL);
#endif
    }
    if (!d->prompt) draw_completion(d, caret);
    if (d->composition)
        draw_preedit(d, &caret, d->composition, d->input_range, d->prompt ? 110 : d->margin,
                     d->prompt ? d->width - 4 : d->margin + d->body_width,
                     d->prompt ? theme.panel : paper);
    if (d->window && !d->help && !d->picker) {
        input_area(d, caret);
#ifdef XIE_BROWSER_IME
        browser_ime_position(caret.x, caret.y, caret.h);
#endif
    }
present:
#if defined(__EMSCRIPTEN__) && !defined(XIE_WEB_HEADLESS)
    browser_selection(d);
#endif
    if (d->themes) draw_themes(d);
    if (d->picker) draw_picker(d);
    if (d->help) draw_help(d);
    if (d->closing) draw_close_confirm(d);
    if (d->capture) {
        SDL_Surface *frame = SDL_RenderReadPixels(d->renderer, NULL);
        if (!frame) return false;
        bool ok = SDL_SaveBMP(frame, d->capture);
        SDL_DestroySurface(frame);
        if (!ok) return false;
    }
    return SDL_RenderPresent(d->renderer);
}

static void repeat_find(Desktop *d, bool reverse)
{
    d->tab->show_matches = true;
    if (!edit_find(&d->tab->doc, d->tab->query.text.data, reverse))
        d->notice = "No match";
    else {
        reader_reset(d);
        d->center = true;
    }
    d->follow = true;
}

static void vim_input(Desktop *d, int ch)
{
    Edit *e = &d->tab->doc;
    d->notice = NULL;
    d->follow = true;
    if (d->tab->mode == VIEW_PREVIEW && d->vim.mode == VIM_NORMAL && !d->vim.op && !d->vim.g) {
        if (ch == 'c' || ch == 'f' || ch == 'o') {
            vim_reset(&d->vim);
            if (ch == 'c')
                theme_open(d);
            else
                ask_mode(d, SWITCH, ch == 'o' ? 4 : 5);
            return;
        }
    }
    VimResult result = vim_key(&d->vim, e, ch, d->tab->mode == VIEW_PREVIEW, SDL_GetTicks());
    switch (result) {
    case VIM_CHANGED:
        d->layout = true;
        break;
    case VIM_DELETED:
    case VIM_YANKED:
        if (result == VIM_DELETED)
            d->layout = true;
        else
            d->notice = "Yanked";
        if (result == VIM_YANKED && !d->temporary_settings && d->vim.reg)
            copy_range(d, d->vim.reg, strlen(d->vim.reg));
        break;
    case VIM_COMMAND:
        ask(d, EX);
        break;
    case VIM_SEARCH:
        ask(d, FIND);
        break;
    case VIM_NEXT:
    case VIM_PREVIOUS:
        repeat_find(d, result == VIM_PREVIOUS);
        break;
    case VIM_LINK:
        follow_link(d, vim_cursor(&d->vim, e));
        break;
    case VIM_READONLY:
        d->notice = "Read only";
        break;
    case VIM_ERROR:
        d->notice = "Command unavailable";
        break;
    default:
        break;
    }
}

static void vim_written(Desktop *d, bool close)
{
    d->prompt = BODY;
    if (!close) return;
#ifdef __EMSCRIPTEN__
    d->close_after_save = d->saving == d->tab ? FINISH_EDIT : KEEP_OPEN;
#else
    if (d->tab->preview_edit)
        return_preview(d, false);
    else if (xie_undo_clean(&d->tab->doc.history))
        close_tab(d);
#endif
}

static void vim_command(Desktop *d)
{
    const char *s = d->filename.text.data;
    d->prompt = BODY;
    if (!d->modal && !d->tab->preview_edit) return;
    if (d->tab->preview_edit && *s == ':') s++;
    if (!*s) return;
    if (!strcmp(s, "w") || !strcmp(s, "write") || !strcmp(s, "wq") || !strcmp(s, "x")) {
        bool close = !strcmp(s, "wq") || !strcmp(s, "x");
#ifdef __EMSCRIPTEN__
        /* Undo may temporarily match the previous save while a newer snapshot
           is pending. Do not let :x exit through its clean-document shortcut. */
        if (d->saving == d->tab) {
            d->notice = "Saving...";
            return;
        }
#endif
        if (!strcmp(s, "x") && !d->tab->external && xie_undo_clean(&d->tab->doc.history)) {
            if (d->tab->preview_edit)
                return_preview(d, false);
            else
                close_tab(d);
        } else if (!d->tab->path) {
            ask(d, SAVE_AS);
            d->close_after_save = close ? FINISH_EDIT : KEEP_OPEN;
        } else if (save(d))
            vim_written(d, close);
    } else if (!strncmp(s, "w ", 2) || !strncmp(s, "wq ", 3)) {
        bool close = s[1] == 'q';
        const char *path = s + (close ? 3 : 2);
        if (!*path || strpbrk(path, "\r\n"))
            d->notice = "Invalid filename";
        else if (save_as(d, path))
            vim_written(d, close);
    } else if (!strcmp(s, "q") || !strcmp(s, "quit") || !strcmp(s, "q!")) {
#ifdef __EMSCRIPTEN__
        if (d->saving == d->tab) {
            d->notice = "Saving...";
            return;
        }
#endif
        if (d->tab->preview_edit)
            return_preview(d, !strcmp(s, "q!"));
        else if (!strcmp(s, "q!"))
            remove_tab(d);
        else if (d->tab->external || !xie_undo_clean(&d->tab->doc.history))
            d->notice = "Unsaved changes. Use :w or :q!";
        else
            close_tab(d);
    } else if (d->tab->preview_edit) {
        d->notice = "Use :w, :wq, :q or :q!";
    } else if (!strcmp(s, "qa")) {
        d->quit = may_quit(d);
    } else if (!strcmp(s, "set novim")) {
        set_modal(d, false);
        input_preference(d, true);
    } else if (!strcmp(s, "set nu") || !strcmp(s, "set number") || !strcmp(s, "set nonu") ||
               !strcmp(s, "set nonumber")) {
        d->numbers = s[5] == 'u';
        d->layout = true;
    } else if (!strcmp(s, "bn") || !strcmp(s, "bp")) {
        size_t i = tab_number(d);
        size_t next = s[1] == 'n' ? (i + 1) % d->ntabs : (i ? i - 1 : d->ntabs - 1);
        if (!visit(d, d->tabs[next])) d->notice = "Cannot switch tab";
    } else if (!strcmp(s, "new")) {
        if (!open_doc(d, NULL)) d->notice = "Cannot create tab";
    } else if (!strncmp(s, "e ", 2) && s[2]) {
        if (!open_path(d, s + 2)) d->notice = "Cannot open file";
    } else if (*s >= '0' && *s <= '9')
        jump_line(d);
    else
        d->notice = "Unknown command";
}

static bool vim_special(Desktop *d, SDL_KeyboardEvent k, bool ctrl)
{
    if (k.key == SDLK_ESCAPE) {
        completion_clear(&d->completion);
        vim_input(d, 27);
        return true;
    }
    if (d->vim.mode == VIM_INSERT) return false;
    if (k.mod & SDL_KMOD_ALT) return false;
    if (ctrl) {
        if (k.key == SDLK_R) {
            vim_input(d, 18);
            return true;
        }
        if (k.key == SDLK_O || k.key == SDLK_I) {
            navigate(d, k.key == SDLK_I);
            return true;
        }
        if (k.key != SDLK_C) vim_reset(&d->vim);
        return false;
    }
    switch (k.key) {
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        vim_input(d, '\r');
        break;
    case SDLK_UP:
        vim_input(d, 'k');
        break;
    case SDLK_DOWN:
        vim_input(d, 'j');
        break;
    case SDLK_LEFT:
    case SDLK_BACKSPACE:
        vim_input(d, 'h');
        break;
    case SDLK_RIGHT:
        vim_input(d, 'l');
        break;
    case SDLK_HOME:
        vim_input(d, '0');
        break;
    case SDLK_END:
        vim_input(d, '$');
        break;
    case SDLK_DELETE:
        vim_input(d, 'x');
        break;
    case SDLK_TAB:
        break;
    case SDLK_PAGEUP:
    case SDLK_PAGEDOWN:
    case SDLK_F3:
        vim_reset(&d->vim);
        return false;
    default:
        return false;
    }
    return true;
}

static void reader_position(Desktop *d, size_t at)
{
    Edit *e = &d->tab->doc;
    d->follow = true;
    if (!d->line_select) {
        edit_move(e, at, 0);
        return;
    }
    d->line_cursor = at;
    size_t left = xie_buf_line_begin(&e->text, SDL_min(at, d->line_origin));
    size_t right = SDL_max(at, d->line_origin);
    const char *lf = strchr(e->text.data + right, '\n');
    right = lf ? (size_t)(lf - e->text.data) + 1 : e->text.len;
    edit_move(e, at < d->line_origin ? right : left, 0);
    edit_move(e, at < d->line_origin ? left : right, 1);
}

static void reader_scroll(Desktop *d, bool down, size_t amount)
{
    size_t pos = d->line_select ? d->line_cursor : d->tab->doc.caret;
    size_t row = row_index(d, pos);
    size_t target = down ? row + SDL_min(amount, d->count - 1 - row) : row - SDL_min(amount, row);
    /* A picture can occupy multiple rows with one source offset. */
    while (target != row && row_index(d, d->rows[target].start) == row) {
        if (down ? target == d->count - 1 : target == 0) return;
        if (down)
            target++;
        else
            target--;
    }
    if (target != row) reader_position(d, d->rows[target].start);
}

static bool begin_cell(Desktop *d)
{
    Edit *e = &d->tab->doc;
    if (!d->count || !cell_begin(&d->cell, d->rows[row_index(d, e->caret)].line, e, d->view.math))
        return false;
    d->drag = false;
    d->prompt = CELL;
    d->close_after_save = KEEP_OPEN;
    d->notice =
        "Tab Next   Enter Apply   Esc Cancel   Ctrl+N/D Row +/-   Ctrl+G/K Column +/-   Ctrl+L Align";
    return true;
}

static void reader_input(Desktop *d, const char *text)
{
    Edit *e = &d->tab->doc;
    size_t cursor = d->line_select ? d->line_cursor : e->caret;
    char pending = d->pending_reader;
    d->pending_reader = 0;
    d->notice = NULL;
    int ch = *text && !text[1] ? *text : 0;
    if (ch >= '0' && ch <= '9') {
        size_t tab = ch == '0' ? d->ntabs - 1 : (size_t)(ch - '1');
        if (tab < d->ntabs)
            visit(d, d->tabs[tab]);
        else
            d->notice = "No such tab";
        return;
    }
    switch (ch) {
    case 't':
    case 'T':
        if (pending == 'g') {
            size_t index = tab_number(d);
            if (ch == 't')
                index = (index + 1) % d->ntabs;
            else
                index = index ? index - 1 : d->ntabs - 1;
            visit(d, d->tabs[index]);
        } else if (ch == 'T')
            open_picker(d, false);
        break;
    case 96: /* grave accent */
        if (d->alternate) visit(d, d->alternate);
        break;
    case 'n':
    case 'N':
        repeat_find(d, ch == 'N');
        break;
    case 'x':
        close_tab(d);
        break;
    case 'q':
#ifdef __EMSCRIPTEN__
        d->notice = "Save changes, then close the browser tab to exit";
#else
        d->quit = may_quit(d);
#endif
        break;
    case '[':
    case ']':
        break; /* Handled on key down. */
    case 'V':
        d->line_select = !d->line_select;
        d->line_origin = cursor;
        reader_position(d, cursor);
        break;
    case 'g':
        if (pending == 'g')
            reader_position(d, 0);
        else
            d->pending_reader = 'g';
        break;
    case 'G':
        reader_position(d, d->rows[d->count - 1].start);
        break;
    case 'j':
    case 'k':
        reader_scroll(d, ch == 'j', 1);
        break;
    case 'd':
    case 'u':
        reader_scroll(d, ch == 'd', SDL_max(1, d->page / 2));
        break;
    case 'y': {
        if (!d->line_select && e->anchor != e->caret) {
            size_t start = SDL_min(e->anchor, e->caret);
            size_t length = SDL_max(e->anchor, e->caret) - start;
            d->notice = copy_range(d, e->text.data + start, length) ? "Copied" : "Copy failed";
            break;
        }
        if (!d->line_select && pending != 'y') {
            d->pending_reader = 'y';
            break;
        }
        if (!d->line_select) {
            d->line_select = true;
            d->line_origin = cursor;
            reader_position(d, cursor);
        }
        size_t a = SDL_min(e->anchor, e->caret), b = SDL_max(e->anchor, e->caret);
        bool ok = b > a && copy_range(d, e->text.data + a, b - a);
        d->notice = a == b ? "Empty line" : ok ? "Lines copied" : "Copy failed";
        if (ok || a == b) {
            reader_reset(d);
            reader_position(d, cursor);
        }
        break;
    }
    case 'i':
    case 'I':
        d->close_after_save = KEEP_OPEN;
        d->tab->preview_edit = true;
        preview_checkpoint(d->tab);
        reader_reset(d);
        edit_move(e, cursor, 0);
        if (ch == 'i' && begin_cell(d)) d->layout = true;
        d->tab->mode = ch == 'i' ? VIEW_HYBRID : VIEW_SOURCE;
        d->follow = true;
        break;
    case 'o':
    case 'f':
        ask_mode(d, SWITCH, ch == 'o' ? 4 : 5);
        break;
    case 'c':
        theme_open(d);
        break;
    case ':':
        ask(d, LINE);
        break;
    case '/':
        ask_mode(d, SWITCH, 3);
        break;
    default:
        d->notice = "Read only";
        break;
    }
}

static bool editing_shortcut(Desktop *d, SDL_KeyboardEvent k, const char *platform)
{
    bool control = (k.mod & SDL_KMOD_CTRL) != 0;
    bool alt = (k.mod & SDL_KMOD_ALT) != 0;
    bool mac = !strcmp(platform, "macOS");
    bool web = !strcmp(platform, "Emscripten");
    bool command = (mac || web) && (k.mod & SDL_KMOD_GUI);
    bool insert = !d->prompt && d->modal && d->vim.mode == VIM_INSERT;
    bool hybrid = !d->prompt && !d->modal && d->tab->preview_edit && d->tab->mode == VIEW_HYBRID;
    if (d->tree.focused || (!d->prompt && d->modal && !insert) || (!control && !alt && !command) ||
        (alt && (control || command)))
        return false;
    bool forward = false, erase = false;
    EditUnit unit = EDIT_WORD;
    switch (k.key) {
    case SDLK_LEFT:
    case SDLK_RIGHT:
        /* Browsers expose Option and Alt identically. Keep history in the viewer. */
        if (alt && ((!mac && !(web && (insert || hybrid))) || (d->prompt == SWITCH && d->global)))
            return false;
        if (command) unit = EDIT_LINE;
        forward = k.key == SDLK_RIGHT;
        break;
    case SDLK_UP:
    case SDLK_DOWN:
        if (!command || d->prompt == SWITCH) return false;
        unit = EDIT_DOCUMENT;
        forward = k.key == SDLK_DOWN;
        break;
    case SDLK_BACKSPACE:
    case SDLK_DELETE:
        if (command) unit = EDIT_LINE;
        forward = k.key == SDLK_DELETE;
        erase = true;
        break;
    case SDLK_W:
        if (!control || command || d->prompt || d->tab->mode == VIEW_PREVIEW) return false;
        if (!insert && !hybrid) return false;
        erase = true;
        break;
    case SDLK_A:
    case SDLK_E:
        if ((!insert && !hybrid) || !control || command || d->tab->mode == VIEW_PREVIEW)
            return false;
        unit = EDIT_LINE;
        forward = k.key == SDLK_E;
        break;
    case SDLK_U:
    case SDLK_K:
        if (!control) return false;
        unit = EDIT_LINE;
        forward = k.key == SDLK_K;
        erase = true;
        break;
    default:
        return false;
    }
    Edit *e = active(d);
    if (erase && !d->prompt && d->tab->mode == VIEW_PREVIEW) {
        d->notice = "Read only";
        return true;
    }
    completion_clear(&d->completion);
    reader_reset(d);
    if (erase) {
        if (edit_erase_unit(e, unit, forward, SDL_GetTicks()))
            d->notice = "Delete failed";
        else if (!d->prompt)
            d->layout = true;
        else if (d->prompt == SWITCH)
            d->selected = 0;
    } else {
        edit_move(e, edit_boundary(e, unit, forward), (k.mod & SDL_KMOD_SHIFT) != 0);
    }
    return true;
}

static bool cell_key(Desktop *d, SDL_KeyboardEvent k, bool ctrl, bool shift)
{
    TableEdit *t = &d->cell;
    bool ok = true;
    if (k.key == SDLK_ESCAPE || k.key == SDLK_RETURN || k.key == SDLK_KP_ENTER) {
        if (k.repeat) return true;
        if (k.key != SDLK_ESCAPE && !cell_commit(t, &d->tab->doc, SDL_GetTicks())) {
            d->notice = "Invalid cell. Escape literal pipes or use <br> for line breaks";
            return true;
        }
        grid_free(&d->draft_grid);
        cell_free(t);
        d->prompt = BODY;
        d->layout = d->follow = true;
        SDL_free(d->composition);
        d->composition = NULL;
    } else if (!ctrl && k.key == SDLK_TAB)
        ok = cell_move(t, shift ? -1 : 1, 0);
    else if (k.key == SDLK_UP || k.key == SDLK_DOWN)
        ok = cell_move(t, 0, k.key == SDLK_UP ? -1 : 1);
    else if (ctrl && k.key == SDLK_N)
        ok = cell_structure(t, ROW_ADD);
    else if (ctrl && k.key == SDLK_D)
        ok = cell_structure(t, ROW_REMOVE);
    else if (ctrl && k.key == SDLK_G)
        ok = cell_structure(t, COLUMN_ADD);
    else if (ctrl && k.key == SDLK_K)
        ok = cell_structure(t, COLUMN_REMOVE);
    else if (ctrl && k.key == SDLK_L)
        ok = cell_structure(t, COLUMN_ALIGN);
    else {
        if (k.mod & SDL_KMOD_ALT) return true;
        /* Keep tab switches and document commands out of the private draft. */
        switch (k.key) {
        case SDLK_LEFT:
        case SDLK_RIGHT:
        case SDLK_HOME:
        case SDLK_END:
        case SDLK_BACKSPACE:
        case SDLK_DELETE:
        case SDLK_A:
        case SDLK_C:
        case SDLK_V:
        case SDLK_X:
        case SDLK_Z:
        case SDLK_Y:
            return false;
        default:
            return true;
        }
    }
    if (!ok) d->notice = "Check cell separators, header and column count";
    return true;
}

static void key(Desktop *d, SDL_KeyboardEvent k)
{
    bool ctrl = (k.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
    bool shift = (k.mod & SDL_KMOD_SHIFT) != 0;
#ifdef XIE_BROWSER_DOWNLOAD
    if (ctrl && shift && k.key == SDLK_M && !(k.mod & SDL_KMOD_ALT)) {
        if (!k.repeat && !d->prompt && !d->composition) download_markdown(d);
        return;
    }
#endif
    Edit *e = active(d);
    size_t a = SDL_min(e->caret, e->anchor), b = SDL_max(e->caret, e->anchor);
    d->notice = NULL;
    d->follow = !d->prompt;
    /* Some browsers intercept Ctrl+C/V before the canvas receives a key.
       Route alternate clipboard keys through the same edit and preview guards. */
    if ((!d->modal || d->prompt) && !d->tree.focused && !(k.mod & SDL_KMOD_ALT) &&
        k.key == SDLK_INSERT && ctrl != shift) {
        k.key = ctrl ? SDLK_C : SDLK_V;
        k.mod = SDL_KMOD_CTRL;
        ctrl = true;
        shift = false;
    }
    if (!d->prompt && k.key == SDLK_ESCAPE) d->tab->show_matches = false;
    if (d->prompt == CELL && cell_key(d, k, ctrl, shift)) return;
    if (!d->prompt && !d->modal && !d->tree.focused &&
        ((ctrl && k.key == SDLK_R) || k.key == SDLK_F9) && d->tab->mode == VIEW_HYBRID) {
        if (!layout(d) || !begin_cell(d)) d->notice = "Place the cursor in a Markdown table";
        return;
    }
    if (d->tree.focused && !d->prompt && !ctrl && !shift && !(k.mod & SDL_KMOD_ALT) &&
        (k.key == SDLK_C || k.key == SDLK_Q)) {
        if (!k.repeat) {
            if (k.key == SDLK_C)
                theme_open(d);
            else
                d->quit = may_quit(d);
        }
        return;
    }
    if (k.key == SDLK_F8 && !d->prompt && !k.repeat) {
        theme_open(d);
        return;
    }
    if (editing_shortcut(d, k, SDL_GetPlatform())) return;
    if (!d->prompt && tree_key(d, k.key, ctrl, shift)) return;
    if (!d->prompt && !d->tree.focused && k.key == SDLK_F7 && !k.repeat) {
        set_modal(d, !d->modal);
        input_preference(d, true);
        return;
    }
    if (!d->prompt && !d->tree.focused && d->modal && vim_special(d, k, ctrl)) return;
    if (!d->prompt && !d->modal && d->tab->mode == VIEW_PREVIEW) {
        if (!ctrl && !shift && d->line_select &&
            (k.key == SDLK_UP || k.key == SDLK_DOWN || k.key == SDLK_PAGEUP ||
             k.key == SDLK_PAGEDOWN)) {
            d->pending_reader = 0;
            reader_scroll(d, k.key == SDLK_DOWN || k.key == SDLK_PAGEDOWN,
                          k.key == SDLK_UP || k.key == SDLK_DOWN ? 1 : (size_t)d->page);
            return;
        }
        if (k.key == SDLK_ESCAPE && d->line_select) {
            reader_reset(d);
            edit_move(e, d->line_cursor, 0);
            return;
        }
        if (k.key == SDLK_UP || k.key == SDLK_DOWN || k.key == SDLK_PAGEUP ||
            k.key == SDLK_PAGEDOWN || k.key == SDLK_RETURN || k.key == SDLK_KP_ENTER)
            d->pending_reader = 0;
        if ((ctrl && k.key != SDLK_C) || k.key == SDLK_ESCAPE || k.key == SDLK_HOME ||
            k.key == SDLK_END || k.key == SDLK_LEFT || k.key == SDLK_RIGHT || k.key == SDLK_F3 ||
            (shift && (k.key == SDLK_UP || k.key == SDLK_DOWN || k.key == SDLK_PAGEUP ||
                       k.key == SDLK_PAGEDOWN)))
            reader_reset(d);
    }
    if (!d->prompt && !ctrl && !k.repeat && d->tab->mode == VIEW_PREVIEW &&
        (k.key == SDLK_RETURN || k.key == SDLK_KP_ENTER) && !d->layout && d->count) {
        size_t row = row_index(d, d->tab->doc.caret);
        const ViewLine *line = d->rows[row].line;
        if (line->remote && picture_remote(line, d->tab->doc.text.data, d->diagrams.requested)) {
            d->layout = true;
            return;
        }
        if (show_picture(d, row) || toggle_summary(d, row) || open_table(d)) return;
    }
    Completion *c = &d->completion;
    if (c->active) {
        if (!ctrl && !shift && c->count && (k.key == SDLK_UP || k.key == SDLK_DOWN)) {
            c->selected = (c->selected + (k.key == SDLK_DOWN ? 1 : c->count - 1)) % c->count;
            return;
        }
        if (!ctrl && !shift && c->count && k.key == SDLK_TAB) {
            if (!completion_insert(c, e, SDL_GetTicks())) d->notice = "Completion failed";
            completion_clear(c);
            d->layout = true;
            return;
        }
        if (k.key == SDLK_ESCAPE) {
            completion_clear(c);
            return;
        }
        if (k.key == SDLK_BACKSPACE || k.key == SDLK_DELETE)
            c->refresh = true;
        else if (ctrl || k.key == SDLK_LEFT || k.key == SDLK_RIGHT || k.key == SDLK_UP ||
                 k.key == SDLK_DOWN || k.key == SDLK_HOME || k.key == SDLK_END ||
                 k.key == SDLK_PAGEUP || k.key == SDLK_PAGEDOWN || k.key == SDLK_TAB ||
                 k.key == SDLK_RETURN || k.key == SDLK_KP_ENTER || k.key == SDLK_F3)
            completion_clear(c);
    }
    if (!d->prompt && ctrl && shift && k.key == SDLK_O) {
        d->follow = false;
        if (!k.repeat) ask_mode(d, SWITCH, 4);
    } else if (!d->prompt && ctrl && k.key == SDLK_L) {
        d->follow = false;
        ask(d, LINE);
    } else if (!d->prompt && k.key == SDLK_F4) {
        if (!k.repeat) d->numbers = !d->numbers;
        d->layout = true;
    } else if (d->prompt == SWITCH && d->show_outline && !ctrl && k.key == SDLK_TAB) {
        d->anchors = !d->anchors;
    } else if (!d->prompt && ctrl && (k.key == SDLK_RETURN || k.key == SDLK_KP_ENTER)) {
        if (!k.repeat) follow_link(d, e->caret);
    } else if (ctrl && (k.key == SDLK_B || k.key == SDLK_G)) {
        d->follow = false;
        if (!d->tab->path)
            d->notice = "Save this note first";
        else if (!k.repeat) {
            ask_mode(d, SWITCH, k.key == SDLK_B ? 1 : 2);
            d->graph = d->prompt == SWITCH && shift && k.key == SDLK_G;
        }
    } else if (ctrl && shift && k.key == SDLK_F) {
        d->follow = false;
        if (!k.repeat) ask_mode(d, SWITCH, 3);
    } else if (d->prompt == SWITCH && d->global && !ctrl && k.key == SDLK_TAB) {
        d->paths = !d->paths;
        d->selected = d->results = 0;
    } else if (d->prompt == SWITCH && d->global && k.key == SDLK_F2) {
        d->full_line = !d->full_line;
        if (!catalog_busy(&d->catalog))
            for (size_t i = 0; i < d->catalog.search.count; i++)
                d->catalog.search.hits[i].manual_pan = false;
    } else if (d->prompt == SWITCH && d->global && !d->paths && (k.mod & SDL_KMOD_ALT) &&
               (k.key == SDLK_LEFT || k.key == SDLK_RIGHT)) {
        if (d->selected >= d->results) return;
        if (catalog_busy(&d->catalog) || d->selected >= d->catalog.search.count) return;
        SearchHit *h = &d->catalog.search.hits[d->selected];
        if (!h->preview) return;
        const char *line = h->preview;
        const char *p = line + h->pan;
        for (int i = 0; i < 8; i++) {
            if (k.key == SDLK_LEFT) {
                if (p == line) break;
                SDL_StepBackUTF8(line, &p);
            } else {
                const char *next = p;
                SDL_StepUTF8(&next, NULL);
                if (!*next) break;
                p = next;
            }
        }
        h->pan = (size_t)(p - line);
        h->manual_pan = true;
    } else if (d->prompt == SWITCH && d->catalog.both && !ctrl && k.key == SDLK_TAB) {
        d->graph = !d->graph;
        d->selected = d->results = 0;
    } else if (d->prompt == SWITCH && d->global && ctrl && !shift &&
               (k.key == SDLK_N || k.key == SDLK_P)) {
        if (d->results)
            d->selected = (d->selected + (k.key == SDLK_N ? 1 : d->results - 1)) % d->results;
    } else if (!d->prompt && ctrl && shift && k.key == SDLK_P) {
        if (!k.repeat) open_picker(d, true);
    } else if (ctrl && k.key == SDLK_P) {
        d->follow = false;
        if (!k.repeat) ask(d, SWITCH);
    } else if (d->prompt == SWITCH && (k.key == SDLK_UP || k.key == SDLK_DOWN)) {
        if (d->results)
            d->selected = k.key == SDLK_UP ? (d->selected ? d->selected - 1 : d->results - 1)
                                           : (d->selected + 1) % d->results;
    } else if (d->prompt == SWITCH && (k.key == SDLK_RETURN || k.key == SDLK_KP_ENTER)) {
        choose(d);
    } else if (ctrl && k.key == SDLK_TAB) {
        size_t index = tab_number(d);
        index = shift ? (index ? index - 1 : d->ntabs - 1) : (index + 1) % d->ntabs;
        visit(d, d->tabs[index]);
    } else if (ctrl && k.key == SDLK_W) {
        if (!k.repeat) close_tab(d);
    } else if ((k.mod & SDL_KMOD_ALT) && (k.key == SDLK_LEFT || k.key == SDLK_RIGHT)) {
        navigate(d, k.key == SDLK_RIGHT);
    } else if (ctrl && (k.key == SDLK_1 || k.key == SDLK_2 || k.key == SDLK_3)) {
        if (d->tab->preview_edit) {
            end_preview_edit(d->tab);
            if (d->prompt == EX) d->prompt = BODY;
            d->close_after_save = KEEP_OPEN;
        }
        d->tab->mode = k.key == SDLK_1 ? VIEW_HYBRID : k.key == SDLK_2 ? VIEW_SOURCE : VIEW_PREVIEW;
        if (d->tab->mode == VIEW_PREVIEW) vim_reset(&d->vim);
        xie_undo_break(&d->tab->doc.history);
    } else if (d->tab->mode == VIEW_PREVIEW && e == &d->tab->doc &&
               ((ctrl &&
                 (k.key == SDLK_X || k.key == SDLK_V || k.key == SDLK_Z || k.key == SDLK_Y)) ||
                k.key == SDLK_BACKSPACE || k.key == SDLK_DELETE || k.key == SDLK_TAB ||
                k.key == SDLK_RETURN || k.key == SDLK_KP_ENTER)) {
        d->notice = "Read only";
    } else if (ctrl && k.key == SDLK_F) {
        ask(d, FIND);
    } else if (ctrl && k.key == SDLK_O) {
        ask(d, OPEN);
    } else if (ctrl && (k.key == SDLK_N || k.key == SDLK_T)) {
        if (!k.repeat && !open_doc(d, NULL)) d->notice = "Cannot create tab";
    } else if (k.key == SDLK_ESCAPE) {
        if (!d->prompt && d->tab->preview_edit) {
            if (!k.repeat) ask(d, EX);
            return;
        }
        d->close_after_save = KEEP_OPEN;
        if (d->prompt == SWITCH && d->global) {
            if (catalog_busy(&d->catalog)) SDL_SetAtomicInt(&d->catalog.cancelled, 1);
            if (d->search_from_tree && d->tree.shown) focus_tree(d, true);
        }
        d->prompt = BODY;
        edit_move(e, e->caret, 0);
    } else if (ctrl && k.key == SDLK_S) {
        if (shift || !d->tab->path)
            ask(d, SAVE_AS);
        else
            save(d);
    } else if (ctrl && k.key == SDLK_A) {
        edit_move(e, 0, 0);
        edit_move(e, e->text.len, 1);
    } else if (ctrl && (k.key == SDLK_C || k.key == SDLK_X)) {
        if (a == b) return;
        if (!copy_range(d, e->text.data + a, b - a))
            d->notice = "Copy failed";
        else if (k.key == SDLK_X) {
            edit_erase(e, 0, SDL_GetTicks());
            d->layout = true;
        }
    } else if (ctrl && k.key == SDLK_V) {
#ifdef __EMSCRIPTEN__
        const char *source = d->system_paste ? d->system_paste : d->private_clipboard;
        char *paste = source ? SDL_strdup(source) : NULL;
        if (!paste || !*paste) d->notice = "Page clipboard empty. Copy with Ctrl+Insert first";
#else
        char *paste = SDL_GetClipboardText();
#endif
        if (paste && d->prompt == CELL && strpbrk(paste, "\r\n"))
            d->notice = "Paste one line or use <br>";
        else if (paste && *paste) {
            xie_undo_break(&e->history);
            edit_replace(e, paste, SDL_GetTicks());
            xie_undo_break(&e->history);
            d->layout = true;
        }
        SDL_free(paste);
    } else if (ctrl && (k.key == SDLK_Z || k.key == SDLK_Y)) {
        edit_history(e, shift || k.key == SDLK_Y);
        d->layout = true;
    } else if (k.key == SDLK_LEFT || k.key == SDLK_RIGHT) {
        int right = k.key == SDLK_RIGHT;
        size_t pos = !shift && a != b ? (right ? b : a) : edit_step(e, e->caret, right);
        if (d->tab->mode == VIEW_PREVIEW && !d->prompt && (shift || a == b)) {
            Row row = d->rows[row_index(d, e->caret)];
            size_t visible = view_visible(row.line, e->caret);
            while (pos != e->caret && pos >= row.line->start && pos <= row.line->end &&
                   view_visible(row.line, pos) == visible) {
                size_t next = edit_step(e, pos, right);
                if (next == pos) break;
                pos = next;
            }
        }
        edit_move(e, pos, shift);
    } else if (k.key == SDLK_HOME || k.key == SDLK_END) {
        bool end = k.key == SDLK_END;
        size_t pos = end ? e->text.len : 0;
        if (!ctrl && !d->prompt) {
            Row row = d->rows[row_index(d, e->caret)];
            pos = end ? row.end : row.start;
        }
        edit_move(e, pos, shift);
    } else if (!d->prompt && (k.key == SDLK_UP || k.key == SDLK_DOWN || k.key == SDLK_PAGEUP ||
                              k.key == SDLK_PAGEDOWN)) {
        size_t i = row_index(d, e->caret);
        size_t step = k.key == SDLK_UP || k.key == SDLK_DOWN ? 1 : (size_t)d->page;
        size_t next = k.key == SDLK_UP || k.key == SDLK_PAGEUP ? i - SDL_min(step, i)
                                                               : SDL_min(i + step, d->count - 1);
        edit_move(e, hit(d, next, xpos(d, d->rows[i], e->caret)), shift);
    } else if (k.key == SDLK_BACKSPACE || k.key == SDLK_DELETE) {
        if (d->prompt)
            edit_erase(e, k.key == SDLK_DELETE, SDL_GetTicks());
        else
            edit_body(d, NULL, k.key == SDLK_DELETE);
    } else if (k.key == SDLK_RETURN || k.key == SDLK_KP_ENTER || k.key == SDLK_F3) {
        if (d->prompt == EX) {
            vim_command(d);
        } else if (d->prompt == LINE) {
            jump_line(d);
        } else if (d->prompt == OPEN || d->prompt == SAVE_AS) {
            const char *name = d->filename.text.data;
            if (!*name || strpbrk(name, "\r\n")) return;
            if (d->prompt == SAVE_AS) {
                if (save_as(d, name)) {
                    if (d->close_after_save == CLOSE_DOCUMENT)
                        close_written(d);
                    else {
                        bool close = d->close_after_save == FINISH_EDIT;
                        d->close_after_save = KEEP_OPEN;
                        vim_written(d, close);
                    }
                }
            } else if (!open_path(d, name)) {
                d->notice = "Cannot open file";
            }
        } else if (d->prompt == FIND || k.key == SDLK_F3) {
            if (d->modal && d->prompt == FIND) d->prompt = BODY;
            repeat_find(d, shift);
        } else {
            edit_replace(e, "\n", SDL_GetTicks());
            d->layout = true;
        }
    } else if (k.key == SDLK_TAB && !d->prompt) {
        if (edit_indent(e, shift, SDL_GetTicks())) d->notice = "Indent failed";
        d->layout = true;
    }
}

static bool dispatch_event(Desktop *d, SDL_Event *ev)
{
    if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_MOTION ||
        ev->type == SDL_EVENT_MOUSE_WHEEL || ev->type == SDL_EVENT_KEY_DOWN ||
        ev->type == SDL_EVENT_WINDOW_FOCUS_LOST || ev->type == SDL_EVENT_WINDOW_RESIZED)
        d->anchor_click = false;
    if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_WHEEL ||
        (ev->type == SDL_EVENT_KEY_DOWN &&
         (ev->key.key != SDLK_G ||
          ev->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_SHIFT | SDL_KMOD_ALT))))
        d->tree.pending_g = false;
    if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_KEY_DOWN ||
        ev->type == SDL_EVENT_WINDOW_FOCUS_LOST || ev->type == SDL_EVENT_WINDOW_RESIZED ||
        ev->type == SDL_EVENT_TEXT_INPUT)
        d->wheel_region = 0;
    if (ev->type == SDL_EVENT_WINDOW_FOCUS_LOST && (d->composition || d->panel_ime)) {
        set_preedit(&d->composition, &d->input_range, NULL);
        set_preedit(&d->panel_ime, &d->panel_range, NULL);
        d->drag = false;
        return true;
    }
    if (d->closing) return close_event(d, ev);
    if (d->prompt == CELL) {
        switch (ev->type) {
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_DROP_FILE:
        case SDL_EVENT_MOUSE_MOTION:
            return true;
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            d->notice = "Apply or cancel the table draft first";
            return true;
        }
    }
    if (d->viewer.shown && picture_event(d, ev)) return true;
    if (d->picker) {
        if (ev->type == SDL_EVENT_MOUSE_MOTION) return false;
        xie_buffer *q = &d->panel_query;
        picker_filter(d);
        size_t count = d->picker_count;
        switch (ev->type) {
        case SDL_EVENT_KEY_DOWN: {
            if (d->panel_ime && *d->panel_ime) return true;
            bool ctrl = (ev->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
            switch (ev->key.key) {
            case SDLK_ESCAPE:
                dismiss_picker(d);
                break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                if (count && visit(d, d->tabs[d->picker_rows[d->picked_tab]])) dismiss_picker(d);
                break;
            case SDLK_DOWN:
                if (count) d->picked_tab = (d->picked_tab + 1) % count;
                break;
            case SDLK_UP:
                if (count) d->picked_tab = d->picked_tab ? d->picked_tab - 1 : count - 1;
                break;
            case SDLK_HOME:
                d->picked_tab = 0;
                break;
            case SDLK_END:
                if (count) d->picked_tab = count - 1;
                break;
            case SDLK_X:
                if (!ctrl && !d->panel_typing && !ev->key.repeat) picker_close_tab(d);
                break;
            case SDLK_W:
                if (ctrl && !ev->key.repeat) picker_close_tab(d);
                break;
            case SDLK_BACKSPACE:
                filter_backspace(d);
                d->picked_tab = 0;
                break;
            case SDLK_U:
                if (ctrl) {
                    reset_filter(d, true);
                    d->picked_tab = 0;
                }
                break;
            }
            return true;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            int steps = wheel_steps(d, WHEEL_PICKER, ev->wheel.y);
            if (steps > 0 && d->picked_tab) d->picked_tab--;
            if (steps < 0 && d->picked_tab + 1 < count) d->picked_tab++;
            return true;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            SDL_Rect b = picker_box(d);
            SDL_Point p = {(int)ev->button.x, (int)ev->button.y};
            if (!SDL_PointInRect(&p, &b))
                dismiss_picker(d);
            else if (p.y < b.y + 44)
                d->panel_typing = true;
            else if (p.y < b.y + b.h - 44) {
                size_t index = picker_start(d) + (size_t)((p.y - b.y - 44) / d->step);
                if (index < count && visit(d, d->tabs[d->picker_rows[index]])) dismiss_picker(d);
            }
            return true;
        }
        case SDL_EVENT_TEXT_EDITING:
            set_preedit(&d->panel_ime, &d->panel_range, &ev->edit);
            return true;
        case SDL_EVENT_TEXT_INPUT: {
            const char *text = ev->text.text;
            SDL_free(d->panel_ime);
            d->panel_ime = NULL;
            if (!d->panel_typing && !strcmp(text, "T"))
                dismiss_picker(d);
            else if (!d->panel_typing && !SDL_strcasecmp(text, "x"))
                return true;
            else if (!d->panel_typing && !strcmp(text, "j")) {
                if (count) d->picked_tab = (d->picked_tab + 1) % count;
            } else if (!d->panel_typing && !strcmp(text, "k")) {
                if (count) d->picked_tab = d->picked_tab ? d->picked_tab - 1 : count - 1;
            } else {
                if ((d->panel_typing || strcmp(text, "/")) &&
                    xie_buf_insert(q, q->len, text, strlen(text)))
                    return false;
                d->panel_typing = true;
                d->picked_tab = 0;
            }
            return true;
        }
        case SDL_EVENT_DROP_FILE:
            dismiss_picker(d);
            break;
        default:
            break;
        }
    }
    if (d->help) {
        xie_buffer *q = &d->panel_query;
        switch (ev->type) {
        case SDL_EVENT_KEY_DOWN:
            if (d->panel_ime && *d->panel_ime) return true;
            switch (ev->key.key) {
            case SDLK_ESCAPE:
            case SDLK_F1:
                help_toggle(d, false);
                break;
            case SDLK_DOWN:
                d->help_first++;
                break;
            case SDLK_UP:
                d->help_first--;
                break;
            case SDLK_PAGEDOWN:
                d->help_first += help_page(d);
                break;
            case SDLK_PAGEUP:
                d->help_first -= help_page(d);
                break;
            case SDLK_HOME:
                d->help_first = 0;
                break;
            case SDLK_END:
                d->help_first = (int)SDL_arraysize(shortcuts);
                break;
            case SDLK_BACKSPACE:
                filter_backspace(d);
                d->panel_typing = q->len != 0;
                d->help_first = 0;
                break;
            case SDLK_U:
                if (ev->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) {
                    xie_buf_free(q);
                    d->panel_typing = false;
                    d->help_first = 0;
                }
                break;
            }
            return true;
        case SDL_EVENT_MOUSE_WHEEL:
            d->help_first -= wheel_steps(d, WHEEL_HELP, 3 * ev->wheel.y);
            return true;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            SDL_Rect b = help_box(d);
            SDL_Point p = {(int)ev->button.x, (int)ev->button.y};
            if (!SDL_PointInRect(&p, &b))
                help_toggle(d, false);
            else if (p.y < b.y + 44)
                d->panel_typing = true;
            return true;
        }
        case SDL_EVENT_TEXT_EDITING:
            set_preedit(&d->panel_ime, &d->panel_range, &ev->edit);
            return true;
        case SDL_EVENT_TEXT_INPUT: {
            const char *text = ev->text.text;
            SDL_free(d->panel_ime);
            d->panel_ime = NULL;
            if (!strcmp(text, "?"))
                help_toggle(d, false);
            else if (!d->panel_typing && !SDL_strcasecmp(text, "j"))
                d->help_first++;
            else if (!d->panel_typing && !SDL_strcasecmp(text, "k"))
                d->help_first--;
            else {
                if (d->panel_typing || strcmp(text, "/")) {
                    if (xie_buf_insert(q, q->len, text, strlen(text))) return false;
                }
                d->panel_typing = true;
                d->help_first = 0;
            }
            return true;
        }
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_DROP_FILE:
            return false;
        default:
            break;
        }
    }
    if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.key == SDLK_F1 && !d->themes) {
        if (!ev->key.repeat) help_toggle(d, true);
        return true;
    }
    if (d->themes) {
        int delta = 0;
        switch (ev->type) {
        case SDL_EVENT_KEY_DOWN:
            switch (ev->key.key) {
            case SDLK_ESCAPE:
                theme_close(d, false);
                break;
            case SDLK_C:
                /* Tree focus disables text input, so no text event follows. */
                if (d->tree.focused && !ev->key.repeat &&
                    !(ev->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_SHIFT | SDL_KMOD_ALT)))
                    theme_close(d, false);
                break;
            case SDLK_TAB:
                if (!ev->key.repeat) d->options = !d->options;
                break;
            case SDLK_SPACE:
            case SDLK_LEFT:
            case SDLK_RIGHT:
                if (d->options && (!ev->key.repeat || d->option >= TREE_WIDTH))
                    adjust_option(d, ev->key.key == SDLK_LEFT ? -1 : 1);
                break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                theme_close(d, true);
                break;
            case SDLK_UP:
            case SDLK_K:
                delta = -1;
                break;
            case SDLK_DOWN:
            case SDLK_J:
                delta = 1;
                break;
            default:
                break;
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            delta = -wheel_steps(d, WHEEL_SETTINGS, ev->wheel.y);
            delta = SDL_clamp(delta, -1, 1);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            SDL_Rect box = theme_box(d);
            SDL_Point p = {(int)ev->button.x, (int)ev->button.y};
            if (!SDL_PointInRect(&p, &box))
                theme_close(d, false);
            else if (p.y < box.y + 44)
                d->options = !d->options;
            else if (p.y >= box.y + box.h - 44)
                theme_close(d, p.x < box.x + box.w * 2 / 3);
            else {
                int i = theme_first(d, box) + (p.y - box.y - 44) / d->step;
                if (d->options) {
                    if (i < DISPLAY_COUNT) {
                        d->option = i;
                        adjust_option(d, p.x < box.x + box.w - 18 - width(d, "< 00", 4) ? -1 : 1);
                    }
                } else if (i < theme_count()) {
                    apply_theme(i);
                    theme_close(d, true);
                }
            }
            break;
        }
        case SDL_EVENT_TEXT_INPUT:
            if (strcmp(ev->text.text, "c")) return false;
            theme_close(d, false);
            return true;
        case SDL_EVENT_TEXT_EDITING:
        case SDL_EVENT_MOUSE_MOTION:
            return false;
        default:
            goto normal_event;
        }
        if (delta && d->options)
            d->option = (d->option + DISPLAY_COUNT + delta) % DISPLAY_COUNT;
        else if (delta)
            apply_theme((theme.index + theme_count() + delta) % theme_count());
        return true;
    }
normal_event:
    if (d->table) {
        switch (ev->type) {
        case SDL_EVENT_KEY_DOWN:
            table_key(d, ev->key);
            return true;
        case SDL_EVENT_MOUSE_WHEEL:
            if (SDL_GetModState() & SDL_KMOD_SHIFT) {
                int steps = wheel_steps(d, WHEEL_COLUMNS, ev->wheel.y ? -ev->wheel.y : ev->wheel.x);
                if (steps) table_column(d, steps > 0);
            } else {
                int dy = -wheel_steps(d, WHEEL_TABLE, ev->wheel.y);
                pan_table(d, wheel_axis(&d->wheel_x_rest, ev->wheel.x * 32), dy);
            }
            return true;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            SDL_Rect box = table_bounds(d);
            SDL_Point point = {(int)ev->button.x, (int)ev->button.y};
            if (ev->button.button == SDL_BUTTON_LEFT && !SDL_PointInRect(&point, &box))
                d->table = false;
            return true;
        }
        case SDL_EVENT_TEXT_INPUT:
        case SDL_EVENT_TEXT_EDITING:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_MOTION:
            return false;
        case SDL_EVENT_DROP_FILE:
            d->table = false;
            break;
        }
    }
    switch (ev->type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        d->quit = may_quit(d);
        break;
    case SDL_EVENT_DROP_FILE:
        vim_reset(&d->vim);
#ifdef __EMSCRIPTEN__
        if (picture_name(ev->drop.data)) {
            const char *name = basename_of(ev->drop.data);
            char *markup = NULL;
            if (d->tab->mode == VIEW_PREVIEW || d->prompt ||
                SDL_asprintf(&markup, "\n\n![[%s]]\n\n", name) < 0 ||
                !browser_import_image(d->tab, ev->drop.data, name)) {
                d->notice = "Cannot import image. Check name, size and editing mode";
            } else if (edit_replace(&d->tab->doc, markup, SDL_GetTicks())) {
                browser_discard_image(d->tab, name);
                d->notice = "Cannot insert image";
            } else {
                d->notice = "Image imported. Ctrl+S to save in browser";
                d->layout = d->follow = true;
            }
            SDL_free(markup);
            break;
        }
        if (!note_markdown(ev->drop.data) || !open_doc(d, ev->drop.data)) {
            d->notice = "Drop a UTF-8 Markdown file";
            break;
        }
        {
            char *copy = SDL_strdup(basename_of(ev->drop.data));
            SDL_free(d->tab->path);
            d->tab->path = NULL;
            if (copy && (note_exists(copy) || find_tab(d, copy))) {
                SDL_free(copy);
            } else
                d->tab->path = copy;
            SDL_free(d->tab->disk);
            d->tab->disk = NULL;
            d->tab->disk_size = 0;
            d->tab->doc.history.save_id = ~(unsigned long long)0;
            d->notice = "Imported copy. Ctrl+S to save in browser";
        }
#else
        if (!open_path(d, ev->drop.data)) d->notice = "Cannot open file";
#endif
        break;
    case SDL_EVENT_TEXT_EDITING:
        if (d->tree.focused) return false;
        if (!d->prompt &&
            (d->tab->mode == VIEW_PREVIEW || (d->modal && d->vim.mode != VIM_INSERT))) {
            set_preedit(&d->composition, &d->input_range, NULL);
            break;
        }
        if (!d->prompt && (d->composition || (ev->edit.text && *ev->edit.text))) d->follow = true;
        set_preedit(&d->composition, &d->input_range, &ev->edit);
        break;
    case SDL_EVENT_TEXT_INPUT:
        if (d->tree.focused) return false;
        SDL_free(d->composition);
        d->composition = NULL;
        if (!d->prompt && d->tab->mode == VIEW_PREVIEW && !strcmp(ev->text.text, "?")) {
            help_toggle(d, true);
            break;
        }
        if (!d->prompt && d->modal && d->vim.mode != VIM_INSERT) {
            const char *text = ev->text.text;
            if (*text && !text[1]) vim_input(d, (unsigned char)*text);
            break;
        }
        if (!d->prompt && d->tab->mode == VIEW_PREVIEW) {
            reader_input(d, ev->text.text);
            break;
        }
        if (d->prompt ? edit_replace(active(d), ev->text.text, SDL_GetTicks())
                      : edit_body(d, ev->text.text, 0))
            d->notice = "Input failed";
        else
            d->notice = NULL;
        if (d->prompt == SWITCH) d->selected = 0;
        if (!d->prompt && (d->completion.active || strpbrk(ev->text.text, "[#")))
            d->completion.refresh = true;
        if (!d->prompt) d->follow = true;
        break;
    case SDL_EVENT_KEY_DOWN:
        if (!d->composition || !*d->composition) key(d, ev->key);
        break;
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        d->layout = d->follow = true;
        break;
    case SDL_EVENT_MOUSE_WHEEL: {
        if (!d->prompt && d->ntabs > 1 && ev->wheel.mouse_y >= 0 && ev->wheel.mouse_y < 42) {
            int delta = wheel_steps(d, WHEEL_TABS, ev->wheel.y ? ev->wheel.y : -ev->wheel.x);
            if (!delta) return false;
            size_t index = tab_number(d);
            size_t next = delta > 0 ? (index ? index - 1 : d->ntabs - 1) : (index + 1) % d->ntabs;
            visit(d, d->tabs[next]);
            break;
        }
        if (!d->prompt && (ev->wheel.mouse_y < 0 || ev->wheel.mouse_y >= d->height - 42)) {
            d->wheel_region = 0;
            return false;
        }
        if (!d->prompt && over_tree(d, (int)ev->wheel.mouse_x)) {
            int steps = wheel_steps(d, WHEEL_TREE, ev->wheel.y);
            if (!steps) return false;
            tree_move(&d->tree, -steps);
            break;
        }
        if (d->prompt == SWITCH) {
            int steps = wheel_steps(d, WHEEL_RESULTS, ev->wheel.y);
            if (steps > 0 && d->selected) d->selected--;
            if (steps < 0 && d->selected + 1 < d->results) d->selected++;
            break;
        }
        int delta = wheel_steps(d, WHEEL_BODY, ev->wheel.y * 3);
        if (!delta || !d->count) return false;
        size_t height = (size_t)SDL_max(d->page, 1);
        size_t last = d->count > height ? d->count - height : 0;
        if (delta > 0)
            d->tab->first -= SDL_min(d->tab->first, (size_t)delta);
        else if (d->tab->first < last)
            d->tab->first += SDL_min(last - d->tab->first, (size_t)(-delta));
        d->follow = false;
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        bool follow = d->drag && d->anchor_click && ev->button.button == SDL_BUTTON_LEFT;
        d->anchor_click = d->drag = false;
        if (follow && !d->layout && !d->prompt && d->tab->mode == VIEW_PREVIEW &&
            ev->button.y >= body_top(d) && ev->button.y < d->height - 42) {
            size_t i = d->tab->first + (size_t)((ev->button.y - body_top(d)) / d->step);
            if (i < d->count && hit_cell(d, i, (int)ev->button.x, true) == d->anchor_pos &&
                view_anchor_hit(d->rows[i].line, &d->tab->doc, d->anchor_pos))
                follow_inline(d, d->rows[i].line, d->anchor_pos);
        }
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_MOTION: {
        bool down = ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        if (down) completion_clear(&d->completion);
        if (down && ev->button.button != SDL_BUTTON_LEFT) return false;
        if (!down && !d->drag) return false;
        int x = (int)(down ? ev->button.x : ev->motion.x);
        int y = (int)(down ? ev->button.y : ev->motion.y);
        if (down && y >= d->height - 42) {
#ifdef __EMSCRIPTEN__
            int left = clipboard_left(d);
#ifdef XIE_BROWSER_DOWNLOAD
            if (x >= actions_left(d) && x < left && y < d->height) {
                download_markdown(d);
                return true;
            }
#endif
            if (x >= left && x < d->width && y < d->height) {
                bool copy = x < left + 80;
                Edit *doc = &d->tab->doc;
                if (copy && doc->caret == doc->anchor)
                    d->notice = "Select text first";
                else {
                    key(d,
                        (SDL_KeyboardEvent){.key = copy ? SDLK_C : SDLK_V, .mod = SDL_KMOD_CTRL});
                    if (copy && !d->notice) d->notice = "Copied in page";
                }
                return true;
            }
#endif
            return false;
        }
        if (down && !d->prompt && over_tree(d, x) && y >= tree_top(d) - 48) {
            focus_tree(d, true);
            if (y >= tree_top(d)) {
                size_t row = d->tree.first + (size_t)((y - tree_top(d)) / d->step);
                if (row < d->tree.visible) {
                    d->tree.selected = row;
                    tree_open(d, true, true);
                }
            }
            break;
        }
        if (down && d->tree.focused) focus_tree(d, false);
        if (down && d->prompt == SWITCH) {
            if (d->global) {
                int rows = search_rows(d);
                int row = (y - 50) / (d->paths ? 40 : 72);
                size_t index = d->selected / rows * rows + (size_t)row;
                if (y >= 50 && row < rows && index < d->results) {
                    d->selected = index;
                    choose(d);
                }
                break;
            }
            if (d->graph) {
                size_t page = graph_page(d), first = d->selected / page * page;
                for (size_t j = first; j < d->results && j < first + page; j++) {
                    SDL_Rect box = graph_box(d, j);
                    SDL_Point point = {x, y};
                    if (!SDL_PointInRect(&point, &box)) continue;
                    d->selected = j;
                    choose(d);
                    break;
                }
                break;
            }
            int rows = switch_rows(d);
            int top = d->height - 42 - rows * d->step;
            if (y >= top) {
                size_t i = d->selected / rows * rows + (size_t)((y - top) / d->step);
                if (i < d->results) {
                    d->selected = i;
                    choose(d);
                }
                break;
            }
        }
        if (down && d->ntabs > 1 && y >= 0 && y < 42 && x >= 0 && x < d->width) {
            int w = tab_width(d);
            size_t index = tab_begin(d) + (size_t)(x / w);
            if (index < d->ntabs && x / w < d->width / w) {
                SDL_Rect close = tab_close_box(x - x % w, w);
                SDL_Point point = {x, y};
                if (SDL_PointInRect(&point, &close))
                    close_selected_tab(d, d->tabs[index]);
                else
                    visit(d, d->tabs[index]);
            }
            break;
        }
        size_t i = d->tab->first + (size_t)(SDL_max(y - body_top(d), 0) / d->step);
        i = SDL_min(i, d->count - 1);
        if (down) reader_reset(d);
        if (down && d->modal && d->vim.mode != VIM_INSERT) vim_reset(&d->vim);
        d->close_after_save = KEEP_OPEN;
        d->prompt = BODY;
        const ViewLine *line = d->rows[i].line;
        if (down && d->rows[i].diagram) {
            Diagram *pic = d->rows[i].diagram;
            int py = y - body_top(d) - (int)(i - d->tab->first) * d->step;
            if (x >= d->margin && x < d->margin + pic->width && py >= 0 && py < d->step &&
                py + (int)d->rows[i].part * d->step < pic->height) {
                if (SDL_GetModState() & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) {
                    follow_link(d, d->rows[i].start);
                    break;
                }
                if (ev->button.clicks == 2 && show_picture(d, i)) break;
            } else if (SDL_GetModState() & (SDL_KMOD_CTRL | SDL_KMOD_GUI))
                break;
        }
        if (down && d->tab->mode == VIEW_HYBRID &&
            (line->marker == MARK_TASK || line->marker == MARK_DONE)) {
            int left = d->margin + inset(d, line);
            bool box_hit = !d->rows[i].left && x >= left - 30 && x < left;
            if (line->ordinal) {
                size_t pos = hit_cell(d, i, x, true), box = line->base + line->ordinal + 1;
                box_hit = pos >= box && pos - box < 3;
            }
            if (box_hit) {
                if (view_toggle_task(&d->view, line, &d->tab->doc, SDL_GetTicks()) < 0)
                    d->notice = "Task update failed";
                d->layout = true;
                break;
            }
        }
        if (down && (SDL_GetModState() & (SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
            size_t pos = hit_cell(d, i, x, true);
            if (pos != SIZE_MAX && y >= body_top(d) &&
                y < body_top(d) + (int)(i - d->tab->first + 1) * d->step)
                follow_link(d, pos);
            break;
        }
        if (down && !(SDL_GetModState() & SDL_KMOD_SHIFT) && toggle_summary(d, i)) break;
        if (down && d->tab->mode == VIEW_PREVIEW && !(SDL_GetModState() & SDL_KMOD_SHIFT) &&
            y >= body_top(d) && y < body_top(d) + (int)(i - d->tab->first + 1) * d->step &&
            line->rich.nlinks) {
            d->anchor_pos = hit_cell(d, i, x, true);
            d->anchor_click = view_anchor_hit(line, &d->tab->doc, d->anchor_pos);
        }
        edit_move(&d->tab->doc, hit(d, i, x), !down || (SDL_GetModState() & SDL_KMOD_SHIFT));
        d->drag = true;
        break;
    }
    case SDL_EVENT_WINDOW_EXPOSED:
        break;
    default:
        return false;
    }
    return true;
}

#ifndef __EMSCRIPTEN__
static bool display_scale(Desktop *d)
{
    float scale = SDL_GetWindowDisplayScale(d->window);
    if (scale <= 0) scale = 1;
    d->layout = d->follow = true;
    return SDL_SetRenderScale(d->renderer, scale, scale);
}
#endif

static bool event(Desktop *d, SDL_Event *ev)
{
#ifndef __EMSCRIPTEN__
    if (ev->type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) return display_scale(d);
    if (!SDL_ConvertEventToRenderCoordinates(d->renderer, ev)) return false;
#endif
    bool redraw = dispatch_event(d, ev);
#ifdef __EMSCRIPTEN__
    /* Cancel on the first divergence, including undo. A later redo can make
       the tab clean again, but must not revive a stale close request. */
    if (d->saving && d->close_after_save != KEEP_OPEN &&
        history_position(d->saving) != d->saving_id)
        d->close_after_save = KEEP_OPEN;
#endif
    return redraw;
}

#ifdef __EMSCRIPTEN__
static bool browser_paste(Desktop *d, const char *text)
{
    if (!text || !*text || d->tree.focused || d->help || d->picker || d->themes || d->closing ||
        d->viewer.shown || d->table || d->composition ||
        (d->modal && !d->prompt && d->vim.mode != VIM_INSERT))
        return false;
    SDL_Event paste = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_V, .mod = SDL_KMOD_CTRL}};
    d->system_paste = text;
    bool redraw = event(d, &paste);
    d->system_paste = NULL;
    return redraw;
}
#endif

static TTF_Font *open_font(const char **path)
{
#ifdef __EMSCRIPTEN__
    *path = "/font.otf";
    return TTF_OpenFont(*path, 19);
#else
    const char *custom = SDL_getenv("XIE_FONT");
    if (custom && *custom) {
        *path = custom;
        return TTF_OpenFont(custom, 19);
    }
    SystemFonts fonts = system_fonts();
    for (size_t i = 0; i < SDL_arraysize(fonts.paths); i++) {
        if (!fonts.paths[i]) continue;
        TTF_Font *f = TTF_OpenFont(fonts.paths[i], 19);
        if (f) {
            *path = fonts.paths[i];
            return f;
        }
    }
    return NULL;
#endif
}

/* One fallback face for each size, shared by the body styles and H6.
   Attach after copying the primary fonts so all ten faces use the same
   fallback for measuring, hit testing and painting. */
static void attach_emoji(Desktop *d)
{
#ifdef __EMSCRIPTEN__
    d->emoji[0] = TTF_OpenFont("/NotoEmoji.ttf", 19);
#else
    const char *base = SDL_GetBasePath();
    char *path = NULL;
    if (!base || SDL_asprintf(&path, "%sNotoEmoji.ttf", base) < 0) return;
    d->emoji[0] = TTF_OpenFont(path, 19);
    SDL_free(path);
#endif
    if (!d->emoji[0]) return;
    for (int i = 0; i < 4; i++) TTF_AddFallbackFont(d->styles[i], d->emoji[0]);
    for (int i = 0; i < 6; i++) {
        int slot = 5 - i;
        if (slot) {
            d->emoji[slot] = TTF_CopyFont(d->emoji[0]);
            if (!d->emoji[slot] || !TTF_SetFontSize(d->emoji[slot], (float)(19 + slot))) continue;
        }
        TTF_AddFallbackFont(d->heads[i], d->emoji[slot]);
    }
}

static bool smoke_emoji(Desktop *d)
{
    SDL_Color white = {255, 255, 255, 255};
    for (int i = 0; i < 10; i++) {
        TTF_Font *font = i < 4 ? d->styles[i] : d->heads[i - 4];
        if (!TTF_FontHasGlyph(font, 0x1F4DD) || !TTF_FontHasGlyph(font, 0x1F600))
            return SDL_SetError("Missing emoji on face %d", i);
        SDL_Surface *a = TTF_RenderText_Blended(font, "📝", 0, white);
        SDL_Surface *b = TTF_RenderText_Blended(font, "😀", 0, white);
        bool distinct = a && b && (a->w != b->w || a->h != b->h);
        if (a && b && !distinct) {
            for (int y = 0; y < a->h && !distinct; y++)
                distinct =
                    memcmp((Uint8 *)a->pixels + y * a->pitch, (Uint8 *)b->pixels + y * b->pitch,
                           a->w * SDL_BYTESPERPIXEL(a->format)) != 0;
        }
        int width = 0;
        bool measured = a && TTF_GetStringSize(font, "📝", 0, &width, NULL) && width == a->w;
        SDL_DestroySurface(a);
        SDL_DestroySurface(b);
        if (!distinct || !measured) return SDL_SetError("Emoji raster or metrics on face %d", i);
    }
    return true;
}

static bool check_refs(Desktop *d, SDL_Keycode shortcut, size_t count)
{
    key(d, (SDL_KeyboardEvent){.key = shortcut, .mod = SDL_KMOD_CTRL});
    if (d->prompt != SWITCH || !d->catalog.worker || !d->catalog.focus || !paint(d) || d->results)
        return false;
    SDL_WaitThread(d->catalog.worker, NULL);
    d->catalog.worker = NULL;
    if (d->catalog.status || !paint(d) || d->results != count) {
        SDL_Log("references: expected %zu, got %zu, status %d", count, d->results,
                d->catalog.status);
        return false;
    }
    return true;
}

static bool smoke_filtered_tabs(Desktop *d, Tab *a, Tab *b, Tab *c)
{
    SDL_Event input = {.type = SDL_EVENT_TEXT_INPUT};
    SDL_KeyboardEvent picker = {.key = SDLK_P, .mod = SDL_KMOD_CTRL | SDL_KMOD_SHIFT};
    SDL_Event close = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_W, .mod = SDL_KMOD_CTRL}};
    key(d, picker);
    input.text.text = "周划";
    if (!event(d, &input) || !paint(d) || !d->picker || d->picker_count != 1 ||
        d->tabs[d->picker_rows[0]] != b)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_Event click = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
    SDL_Rect box = picker_box(d);
    click.button.x = (float)(box.x + 30);
    click.button.y = (float)(box.y + 48);
    if (!event(d, &click) || d->picker || d->tab != b || !visit(d, a))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, picker);
    input.text.text = "x";
    if (!event(d, &input) || !paint(d) || strcmp(d->panel_query.data, "x") || d->ntabs != 3)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    input.text.text = "未命中";
    if (!event(d, &input) || !paint(d) || d->picker_count || !event(d, &close) || d->ntabs != 3 ||
        d->tab != a || !d->picker)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_Event back = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_BACKSPACE}};
    SDL_Event clear = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_U, .mod = SDL_KMOD_CTRL}};
    if (!event(d, &back) || strcmp(d->panel_query.data, "x未命") || !event(d, &clear))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    input.text.text = "UNTITLED";
    /* A checkout path such as /Users/runner/work/editor/editor/build/tab-fixtures
       can also fuzzy-match UNTITLED. The new tab is last in opening order. */
    size_t named = (catalog_match(a->path, input.text.text) >= 0) +
                   (catalog_match(b->path, input.text.text) >= 0);
    SDL_Event end = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_END}};
    if (!event(d, &input) || !paint(d) || d->picker_count != named + 1 || !event(d, &end) ||
        d->picked_tab != named || d->tabs[d->picker_rows[d->picked_tab]] != c)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (!event(d, &close) || !paint(d) || d->picker_count != named || !d->picker || d->tab != a ||
        strcmp(d->panel_query.data, "UNTITLED"))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_Event cancel = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_ESCAPE}};
    if (!event(d, &cancel) || d->picker || d->panel_query.len)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    return (d->ntabs == 2 && d->tab == a) || SDL_SetError("%s:%d check failed", __func__, __LINE__);
}

static bool discard_first_only(Desktop *d)
{
    return d->tab == d->tabs[0];
}

static void smoke_history(Desktop *d, SDL_Keycode arrow)
{
    SDL_Keymod mod = SDL_KMOD_ALT;
    if (!strcmp(SDL_GetPlatform(), "macOS")) mod |= SDL_KMOD_GUI;
    key(d, (SDL_KeyboardEvent){.key = arrow, .mod = mod});
}

static bool smoke_tabs(Desktop *d)
{
    Tab *a = d->tab;
    if (!a || !a->path || d->ntabs != 1 || d->count < 24)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (!check_refs(d, SDLK_B, 1) || !d->choices[0].ref || d->choices[0].ref->line != 2 ||
        !strstr(d->choices[0].ref->context, "磁盘"))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
    edit_move(&a->doc, 0, 0);
    if (edit_replace(&a->doc, "草稿", 100))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    edit_move(&a->doc, 0, 0);
    edit_move(&a->doc, 6, 1);
    a->first = 4;
    a->mode = VIEW_SOURCE;
    d->layout = true;
    key(d, (SDL_KeyboardEvent){.key = SDLK_P, .mod = SDL_KMOD_CTRL});
    if (d->prompt != SWITCH || !paint(d) || d->results != 1)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
    if (!paint(d) || d->tab != a || a->first != 4 || a->doc.caret != 6)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_P, .mod = SDL_KMOD_CTRL});
    if (!d->catalog.worker) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_WaitThread(d->catalog.worker, NULL);
    d->catalog.worker = NULL;
    if (d->catalog.status || d->catalog.count != 3 || !paint(d) || d->results != 3)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_Event input = {.type = SDL_EVENT_TEXT_INPUT};
    input.text.text = "周划";
    if (!event(d, &input) || !paint(d) || d->results != 2)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (!strcmp(d->choices[0].path, d->choices[1].path))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_DOWN});
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    Tab *b = d->tab;
    if (b == a || d->ntabs != 2 || !paint(d))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (edit_replace(&b->doc, "B", 200) || !open_doc(d, NULL))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    Tab *c = d->tab;
    if (c == b || d->ntabs != 3 || !paint(d))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (confirm_quit(d, discard_first_only) || d->tab != c || d->ntabs != 3 ||
        xie_undo_clean(&a->doc.history) || xie_undo_clean(&b->doc.history))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    smoke_history(d, SDLK_LEFT);
    if (d->tab != b || b->doc.text.data[0] != 'B')
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    size_t visits_before = d->visits, cursor_before = d->current;
    Tab *alternate_before = d->alternate;
    if (confirm_quit(d, discard_first_only) || d->tab != b || d->alternate != alternate_before ||
        d->visits != visits_before || d->current != cursor_before || d->current + 1 >= d->visits ||
        d->trail[d->current + 1].owner != c || xie_undo_clean(&b->doc.history))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    smoke_history(d, SDLK_LEFT);
    if (!paint(d) || d->tab != a || a->first != 4 || a->doc.anchor || a->doc.caret != 6 ||
        a->mode != VIEW_SOURCE || xie_undo_clean(&a->doc.history))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    smoke_history(d, SDLK_RIGHT);
    if (d->tab != b || !open_doc(d, "./one/../one/a.md") || d->tab != a || d->ntabs != 3)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
    if (!xie_undo_clean(&a->doc.history) || xie_undo_clean(&b->doc.history))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (!smoke_filtered_tabs(d, a, b, c)) return false;
    if (!open_doc(d, NULL)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    c = d->tab;
    if (!visit(d, a)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_TAB, .mod = SDL_KMOD_CTRL | SDL_KMOD_SHIFT});
    if (d->tab != c) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_W, .mod = SDL_KMOD_CTRL});
    if (d->ntabs != 2 || d->tab != a || !paint(d))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    for (size_t i = 0; i < d->visits; i++)
        if (d->trail[i].owner != a && d->trail[i].owner != b)
            return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (save_as(d, b->path) || strcmp(a->path, "one/a.md"))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    const char *links = "[[周计划#目标|本周]]\n[[two/周计划]]\n[返回](../one/a.md?view=raw#标题)\n"
                        "[[新笔记]]\n`[[忽略]]`\n# 标题\n";
    edit_move(&a->doc, 0, 0);
    if (edit_replace(&a->doc, links, 300))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    edit_move(&a->doc, strlen("[["), 0);
    d->layout = true;
    if (!paint(d)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_KeyboardEvent go = {.key = SDLK_RETURN, .mod = SDL_KMOD_CTRL};
    key(d, go);
    if (!d->tab->path || !note_same(d->tab->path, "one/周计划.md") ||
        d->tab->doc.caret != strlen("first\n"))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (!visit(d, a) || !paint(d)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    follow_link(d, strstr(links, "two") - links);
    if (!d->tab->path || !note_same(d->tab->path, "two/周计划.md"))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (!visit(d, a) || !paint(d)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    follow_link(d, strstr(links, "返回") - links);
    if (d->tab != a || a->doc.caret != (size_t)(strstr(links, "# 标题") - links))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (!paint(d)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    smoke_history(d, SDLK_LEFT);
    if (d->tab != a || a->doc.caret != strlen("[[") || !paint(d))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    smoke_history(d, SDLK_RIGHT);
    if (d->tab != a || a->doc.caret != (size_t)(strstr(links, "# 标题") - links) || !paint(d))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    follow_link(d, strstr(links, "忽略") - links);
    if (d->tab != a || d->prompt) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    follow_link(d, strstr(links, "新笔记") - links);
    if (d->prompt != SWITCH || !d->catalog.worker)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_WaitThread(d->catalog.worker, NULL);
    d->catalog.worker = NULL;
    if (d->catalog.count || !finish_lookup(d) || d->tab == a || !d->tab->path ||
        strcmp(d->tab->path, "one/新笔记.md") || note_exists(d->tab->path) || d->tab->doc.text.len)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    Tab *draft = d->tab;
    if (!open_doc(d, "third.md") || edit_replace(&d->tab->doc, "[[周计划|周]]", 400))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    Tab *third = d->tab;
    third->mode = VIEW_PREVIEW;
    if (!paint(d)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    int edge = xpos(d, d->rows[0], third->doc.text.len);
    if (hit_cell(d, 0, edge + 1, true) != SIZE_MAX)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    size_t pos = hit_cell(d, 0, edge - 1, true);
    if (pos == SIZE_MAX) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    follow_link(d, pos);
    if (!d->catalog.worker) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_WaitThread(d->catalog.worker, NULL);
    d->catalog.worker = NULL;
    if (d->catalog.count != 2 || !finish_lookup(d) || d->results != 2 || d->tab != third ||
        d->prompt != SWITCH)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
    if (d->prompt || d->tab != third || note_exists(third->path))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    /* Only the open tab knows this target and its unsaved heading. */
    char unsaved[64] = "新笔记#草稿";
    if (edit_replace(&draft->doc, "start\n# 草稿\n", 401))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    follow_target(d, unsaved, true);
    if (d->prompt != SWITCH || !d->catalog.worker)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_WaitThread(d->catalog.worker, NULL);
    d->catalog.worker = NULL;
    if (d->catalog.count || !finish_lookup(d) || d->tab != draft || d->prompt ||
        draft->doc.caret != strlen("start\n") || note_exists(draft->path))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    Tab *target = find_tab(d, "one/周计划.md");
    if (!target || !visit(d, target) || !check_refs(d, SDLK_B, 1) || d->choices[0].tab != a)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    choose(d);
    if (d->tab != a || a->doc.caret != 0 || !check_refs(d, SDLK_G, 4))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    unsigned seen = 0;
    Tab *other = find_tab(d, "two/周计划.md");
    if (!other) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    for (size_t i = 0; i < d->results; i++) {
        Choice item = d->choices[i];
        if (!item.ref->outgoing && item.tab == other) seen |= 1;
        if (item.ref->outgoing && item.tab == other) seen |= 2;
        if (item.ref->outgoing && item.tab == target) seen |= 4;
        if (item.ref->outgoing && item.tab == draft) seen |= 8;
    }
    if (seen != 15) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_TAB});
    if (!paint(d) || !d->graph || d->results != 3)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    for (size_t i = 0; i < d->results; i++) {
        Choice item = d->choices[i];
        if (item.outgoing != 1 || item.incoming != (size_t)(item.tab == other))
            return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    }
    key(d, (SDL_KeyboardEvent){.key = SDLK_DOWN});
    if (!paint(d) || d->selected != 1)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    Tab *selected = d->choices[1].tab;
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    if (!selected || d->tab != selected || d->prompt)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    smoke_history(d, SDLK_LEFT);
    if (d->tab != a || !paint(d)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_G, .mod = SDL_KMOD_CTRL | SDL_KMOD_SHIFT});
    if (!d->catalog.worker || !d->graph || d->prompt != SWITCH)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_WaitThread(d->catalog.worker, NULL);
    d->catalog.worker = NULL;
    if (!paint(d) || d->results != 3) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_Event filter = {.type = SDL_EVENT_TEXT_INPUT};
    filter.text.text = "周划";
    if (!event(d, &filter) || !paint(d) || d->results != 2 ||
        d->choices[0].tab == d->choices[1].tab)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_Rect box = graph_box(d, 1);
    selected = d->choices[1].tab;
    SDL_Event click = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = (float)(box.x + box.w / 2);
    click.button.y = (float)(box.y + box.h / 2);
    if (!event(d, &click) || d->tab != selected || d->prompt || !visit(d, a))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (!check_refs(d, SDLK_G, 4)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_TAB});
    if (!paint(d) || !d->graph) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_TAB});
    if (!paint(d) || d->graph || d->results != 4)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
    key(d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
    if (!visit(d, target) || !check_refs(d, SDLK_B, 0))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (!visit(d, a)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_Y, .mod = SDL_KMOD_CTRL});
    if (!visit(d, target) || !check_refs(d, SDLK_B, 1))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    if (!visit(d, third)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    edit_move(&third->doc, third->doc.text.len, 0);
    if (edit_replace(&third->doc, "\n`[[one/周计划]]`\n~~~\n[[one/周计划]]\n~~~\n", 900))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    return visit(d, target) && check_refs(d, SDLK_B, 1) && d->choices[0].tab == a;
}

static bool type_sample(Desktop *d, const char *text, size_t count)
{
    SDL_Event input = {.type = SDL_EVENT_TEXT_INPUT};
    input.text.text = text;
    if (!event(d, &input) || !paint(d)) return false;
    if (d->catalog.worker) {
        SDL_WaitThread(d->catalog.worker, NULL);
        d->catalog.worker = NULL;
        if (!paint(d)) return false;
    }
    if (d->completion.count == count) return true;
    SDL_Log("completion for %s expected %zu, found %zu", text, count, d->completion.count);
    return false;
}

static bool smoke_completion(Desktop *d)
{
    Tab *a = d->tab;
    Edit *e = &a->doc;
    Completion *c = &d->completion;
    edit_move(e, 0, 0);
    edit_move(e, e->text.len, 1);
    if (!type_sample(d, "参考 [[", 3) || !type_sample(d, "周划", 2)) return false;
    if (strcmp(c->items[0].value, "周计划") || strcmp(c->items[1].value, "two/周计划"))
        return false;
    SDL_Event composition = {.type = SDL_EVENT_TEXT_EDITING};
    composition.edit.text = "zhou";
    SDL_Event tab = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_TAB}};
    if (!event(d, &composition) || !event(d, &tab) || !paint(d) ||
        strcmp(e->text.data, "参考 [[周划") || c->count != 2)
        return false;
    composition.edit.text = "";
    if (!event(d, &composition)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_DOWN});
    if (!event(d, &tab) || !paint(d) || strcmp(e->text.data, "参考 [[two/周计划]]")) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
    if (!paint(d) || strcmp(e->text.data, "参考 [[周划")) return false;
    edit_move(e, 0, 0);
    edit_move(e, e->text.len, 1);
    if (!type_sample(d, "[[周计划#目", 1) || !event(d, &tab) || !paint(d) ||
        strcmp(e->text.data, "[[周计划#目标]]"))
        return false;
    if (!open_doc(d, "one/周计划.md")) return false;
    Tab *b = d->tab;
    edit_move(&b->doc, b->doc.text.len, 0);
    if (edit_replace(&b->doc, "# 目标\n# 草稿\n", 100) || !visit(d, a)) return false;
    edit_move(e, strlen("[[周计划"), 0);
    edit_move(e, strlen("[[周计划#目标"), 1);
    if (!type_sample(d, "#目", 2)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_DOWN});
    if (!event(d, &tab) || !paint(d) || strcmp(e->text.data, "[[周计划#目标-1]]")) return false;
    edit_move(e, 3, 0);
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN, .mod = SDL_KMOD_CTRL});
    if (d->tab != b || b->doc.caret != strlen("first\n# 目标\n")) return false;
    edit_move(&b->doc, b->doc.text.len, 0);
    if (!type_sample(d, "[[#草", 1) || strcmp(c->items[0].value, "草稿")) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
    if (c->active || !type_sample(d, "稿]]\n[[不存在", 0) || !type_sample(d, "继续", 0))
        return false;
    if (!strstr(b->doc.text.data, "[[#草稿]]\n[[不存在继续")) return false;
    if (!type_sample(d, "]]\n`[[周", 0) || c->active) return false;
    return type_sample(d, "`\n~~~\n[[周", 0) && !c->active;
}

static bool panel_key(Desktop *d, SDL_Keycode code)
{
    SDL_Event ev = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = code}};
    return event(d, &ev) && paint(d);
}

static bool smoke_settings(Desktop *d)
{
    int left = d->margin, body = d->body_width;
    size_t lines = d->count;
    if (!panel_key(d, SDLK_F1) || !d->help || !panel_key(d, SDLK_PAGEDOWN) || !d->help_first)
        return false;
    SDL_Event text = {.type = SDL_EVENT_TEXT_INPUT};
    int total = d->help_count;
    text.text.text = "should not be inserted";
    if (!event(d, &text) || !paint(d) || d->help_first || d->help_count || total < 20) return false;
    SDL_Event clear = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_U, .mod = SDL_KMOD_CTRL}};
    if (!event(d, &clear) || !paint(d) || d->help_count != total || d->panel_query.len)
        return false;
    SDL_Event ime = {.type = SDL_EVENT_TEXT_EDITING};
    ime.edit.text = "biao";
    ime.edit.start = 2;
    if (!event(d, &ime) || !paint(d) || !d->panel_ime || d->panel_query.len) return false;
    SDL_Rect area;
    int cursor = -1;
    if (!SDL_GetTextInputArea(d->window, &area, &cursor) ||
        area.x + cursor != help_box(d).x + 92 + width(d, "bi", 2))
        return false;
    text.text.text = "表格";
    if (!event(d, &text) || !paint(d) || d->panel_ime || d->help_count < 5 ||
        d->help_count >= total || !panel_key(d, SDLK_BACKSPACE) ||
        strcmp(d->panel_query.data, "表"))
        return false;
    if (!panel_key(d, SDLK_ESCAPE) || d->help || d->panel_query.len || !d->tree.focused ||
        SDL_TextInputActive(d->window) || !xie_undo_clean(&d->tab->doc.history))
        return false;
    SDL_Event horizontal = {.wheel = {.type = SDL_EVENT_MOUSE_WHEEL, .x = 1}};
    if (!panel_key(d, SDLK_F8) || !panel_key(d, SDLK_TAB) || !d->options ||
        !event(d, &horizontal) || d->option || !panel_key(d, SDLK_SPACE) || !d->draft[0] ||
        !panel_key(d, SDLK_ESCAPE) || d->numbers)
        return false;
    int preferred = d->tree.preferred;
    if (!panel_key(d, SDLK_F8) || !panel_key(d, SDLK_TAB) || !panel_key(d, SDLK_UP) ||
        !panel_key(d, SDLK_UP) || d->option != TEXT_WIDTH || !panel_key(d, SDLK_LEFT) ||
        d->draft[TEXT_WIDTH] != 84 || !panel_key(d, SDLK_UP) || !panel_key(d, SDLK_RIGHT) ||
        d->draft[TREE_WIDTH] != preferred + 24 || !panel_key(d, SDLK_ESCAPE) ||
        d->text_width != 88 || d->tree.preferred != preferred)
        return false;
    if (!panel_key(d, SDLK_F8) || !panel_key(d, SDLK_TAB) || !panel_key(d, SDLK_UP) ||
        !panel_key(d, SDLK_UP))
        return false;
    for (int i = 0; i < 17; i++)
        if (!panel_key(d, SDLK_LEFT)) return false;
    if (d->draft[TEXT_WIDTH] || !panel_key(d, SDLK_UP) || !panel_key(d, SDLK_RIGHT) ||
        !panel_key(d, SDLK_RETURN) || d->text_width || d->tree.preferred != preferred + 24 ||
        d->body_width != d->width - d->tree.width - 36)
        return false;
    if (!panel_key(d, SDLK_F8) || !panel_key(d, SDLK_TAB) || !panel_key(d, SDLK_UP) ||
        !panel_key(d, SDLK_UP))
        return false;
    for (int i = 0; i < 17; i++)
        if (!panel_key(d, SDLK_RIGHT)) return false;
    if (!panel_key(d, SDLK_UP) || !panel_key(d, SDLK_LEFT) || !panel_key(d, SDLK_RETURN) ||
        d->text_width != 88 || d->tree.preferred != preferred)
        return false;
    if (!panel_key(d, SDLK_F8) || !panel_key(d, SDLK_TAB) || !panel_key(d, SDLK_DOWN) ||
        !panel_key(d, SDLK_DOWN) || !panel_key(d, SDLK_RIGHT) || !panel_key(d, SDLK_RETURN))
        return false;
    return d->right_tree && !d->themes && d->tree.focused && d->margin + d->tree.width == left &&
           d->body_width == body && d->count == lines && !over_tree(d, 20) &&
           over_tree(d, d->width - 20);
}

static bool smoke_tree(Desktop *d)
{
    Tree *t = &d->tree;
    Tab *a = d->tab;
    int margin = d->margin;
    key(d, (SDL_KeyboardEvent){.key = SDLK_E, .mod = SDL_KMOD_CTRL});
    if (!t->files.worker || !t->shown || !t->focused || !paint(d)) return false;
    SDL_WaitThread(t->files.worker, NULL);
    t->files.worker = NULL;
    if (!tree_build(t, a->path) || !paint(d)) return false;
    if (t->files.status || t->count != 5 || t->visible != 4 || t->selected != 1 ||
        t->current != t->rows[1] || d->margin <= margin)
        return false;
    SDL_Event input = {.type = SDL_EVENT_TEXT_INPUT};
    input.text.text = "j";
    if (event(d, &input) || !xie_undo_clean(&a->doc.history)) return false;
    if (!panel_key(d, SDLK_C) || !d->themes || !panel_key(d, SDLK_C) || d->themes || !t->focused ||
        t->selected != 1)
        return false;
    if (!panel_key(d, SDLK_Q) || !d->quit) return false;
    d->quit = false;
    if (!smoke_settings(d)) return false;
    size_t selected = t->selected;
    SDL_Event question = {
        .key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_SLASH, .mod = SDL_KMOD_SHIFT}};
    if (!event(d, &question) || !d->help || !SDL_TextInputActive(d->window) ||
        !panel_key(d, SDLK_ESCAPE) || d->help || !t->focused || SDL_TextInputActive(d->window))
        return false;
    if (!panel_key(d, SDLK_SLASH) || d->prompt != SWITCH || !d->global || t->focused ||
        !SDL_TextInputActive(d->window) || !panel_key(d, SDLK_TAB) || !d->paths)
        return false;
    input.text.text = "a.md";
    if (!event(d, &input) || strcmp(d->filename.text.data, "a.md") || !panel_key(d, SDLK_ESCAPE) ||
        d->prompt != BODY || !t->focused || t->selected != selected ||
        SDL_TextInputActive(d->window) || !xie_undo_clean(&a->doc.history))
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_Y});
    if (!d->private_clipboard || strcmp(d->private_clipboard, tree_selection(t)->path))
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_Y, .mod = SDL_KMOD_SHIFT});
    if (!d->private_clipboard || strcmp(d->private_clipboard, "a.md")) return false;
    int width_before = t->width;
    if (!panel_key(d, SDLK_G) || !t->pending_g || !panel_key(d, SDLK_RIGHTBRACKET) ||
        t->pending_g || t->width <= width_before || !panel_key(d, SDLK_G) ||
        t->selected != selected || !t->pending_g)
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_LEFT});
    key(d, (SDL_KeyboardEvent){.key = SDLK_H});
    if (t->visible != 2 || t->selected || !tree_selection(t)->folder) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_Y, .mod = SDL_KMOD_SHIFT});
    if (!d->private_clipboard || strcmp(d->private_clipboard, "one")) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_J});
    key(d, (SDL_KeyboardEvent){.key = SDLK_RIGHT});
    if (t->visible != 3 || t->selected != 1) return false;
    SDL_Event wheel = {.type = SDL_EVENT_MOUSE_WHEEL};
    wheel.wheel.mouse_x = (float)(d->width - 20);
    wheel.wheel.mouse_y = (float)d->height - 4;
    wheel.wheel.y = -1;
    event(d, &wheel);
    if (t->selected != 1 || a->first) return false;
    wheel.wheel.mouse_y = (float)tree_top(d) + 5;
    wheel.wheel.y = -0.5f;
    event(d, &wheel);
    if (t->selected != 1 || a->first) return false;
    wheel.wheel.mouse_x = (float)d->margin + 2;
    wheel.wheel.y = -0.25f;
    event(d, &wheel);
    wheel.wheel.mouse_x = (float)(d->width - 20);
    wheel.wheel.y = -0.5f;
    event(d, &wheel);
    if (t->selected != 1 || a->first) return false;
    if (!t->focused) return false;
    focus_tree(d, false);
    if (!event(d, &wheel) || t->selected != 2 || a->first || t->focused) return false;
    focus_tree(d, true);
    key(d, (SDL_KeyboardEvent){.key = SDLK_T});
    if (!paint(d) || d->ntabs != 2 || t->focused || !d->tab->path ||
        !note_same(d->tab->path, "two/周计划.md"))
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_F6});
    key(d, (SDL_KeyboardEvent){.key = SDLK_G});
    key(d, (SDL_KeyboardEvent){.key = SDLK_G});
    if (t->selected || !t->focused) return false;
    SDL_Event click = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = (float)(tree_left(d) + 45);
    click.button.y = (float)tree_top(d) + 5;
    if (!event(d, &click) || !paint(d) || t->visible != 5) return false;
    click.button.y += d->step;
    if (!event(d, &click) || !paint(d) || d->tab != a || d->ntabs != 2 || t->focused) return false;
    Tab *other = d->tabs[1];
    a->mode = VIEW_PREVIEW;
    key(d, (SDL_KeyboardEvent){.key = SDLK_LEFTBRACKET});
    if (!paint(d) || t->width != width_before || t->focused) return false;
    input.text.text = "q";
    if (!event(d, &input) || !d->quit) return false;
    d->quit = false;
    input.text.text = "j";
    if (!panel_key(d, SDLK_TAB) || !t->focused || !panel_key(d, SDLK_R) || d->right_tree ||
        !panel_key(d, SDLK_R) || !d->right_tree)
        return false;
    if (tree_note(d, "missing-tree-test.md", false) || d->tab != a || d->ntabs != 2) return false;
    a->external = true;
    if (!tree_note(d, "one/周计划.md", false) || d->ntabs != 3 || d->tabs[0] != a) return false;
    remove_tab(d);
    if (d->tab != a || d->ntabs != 2 || !a->external || !panel_key(d, SDLK_F6)) return false;
    a->external = false;
    t->selected = 2;
    if (!panel_key(d, SDLK_RETURN) || d->ntabs != 2 || d->tabs[0] != d->tab ||
        d->tabs[1] != other || d->tab->mode != VIEW_PREVIEW ||
        !note_same(d->tab->path, "one/周计划.md") || find_tab(d, "one/a.md"))
        return false;
    navigate(d, false);
    if (d->tab != other) return false;
    navigate(d, true);
    if (d->tab != d->tabs[0] || !panel_key(d, SDLK_F6)) return false;
    t->selected = 1;
    if (!panel_key(d, SDLK_L) || d->ntabs != 2 || !note_same(d->tab->path, "one/a.md"))
        return false;
    a = d->tab;
    a->mode = VIEW_HYBRID;
    key(d, (SDL_KeyboardEvent){.key = SDLK_E, .mod = SDL_KMOD_CTRL});
    if (!paint(d) || t->shown || d->margin != margin) return false;
    if (!event(d, &input) || xie_undo_clean(&a->doc.history) || a->doc.text.data[0] != 'j')
        return false;
    if (!tree_note(d, "one/周计划.md", false) || d->ntabs != 3 || d->tabs[0] != a || !visit(d, a) ||
        a->doc.text.data[0] != 'j')
        return false;
    SDL_Event drop = {.type = SDL_EVENT_DROP_FILE};
    drop.drop.data = "two";
    if (!event(d, &drop) || !t->files.worker || !t->focused || !t->shown) return false;
    SDL_WaitThread(t->files.worker, NULL);
    t->files.worker = NULL;
    return tree_build(t, a->path) && paint(d) && t->visible == 1 &&
           note_same(t->files.root, "two") && d->tab == a && a->doc.text.data[0] == 'j' &&
           !xie_undo_clean(&a->doc.history);
}

static bool finish_search(Desktop *d)
{
    for (int pass = 0; pass < 3; pass++) {
        if (!paint(d)) return false;
        if (!d->catalog.worker) return true;
        SDL_WaitThread(d->catalog.worker, NULL);
        d->catalog.worker = NULL;
    }
    return false;
}

static bool smoke_preview_budget(void)
{
    const size_t span = 16 * 1024 * 1024;
    char *line = malloc(span + 64);
    if (!line) return false;
    memset(line, 'x', span);
    strcpy(line + span, "中文TARGET尾部");
    Snapshot note = {"vault/huge.md", line};
    Catalog c = {.root = "vault", .items = &note.path, .count = 1, .open = &note, .opened = 1};
    bool ok = search_update(&c, "TARGET", false) && c.worker;
    if (ok) {
        SDL_WaitThread(c.worker, NULL);
        c.worker = NULL;
        Search *s = &c.search;
        ok = s->shortened && !s->preview_bytes && s->count == 1 && s->matches == 1;
        if (ok) {
            SearchHit h = s->hits[0];
            ok = h.shortened && h.preview && h.offset == span + strlen("中文") &&
                 h.begin == span - 30 && !strcmp(h.preview + 30, "中文TARGET尾部");
        }
    }
    search_free(&c.search);
    free(line);
    return ok;
}

static bool smoke_search(Desktop *d)
{
    Tab *a = d->tab;
    Edit *doc = &a->doc;
    edit_move(doc, 0, 0);
    edit_move(doc, doc->text.len, 1);
    if (!smoke_preview_budget()) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    char draft[4600] = "草稿\n正文 Note NOTE note\n";
    size_t prefix = strlen(draft);
    memset(draft + prefix, 'x', 2048);
    strcpy(draft + prefix + 2048, "中文MARKER结尾\n");
    size_t tail = strlen(draft);
    for (int i = 0; i < 80; i++) memcpy(draft + tail + 2 * i, "z\n", 2);
    if (edit_replace(doc, draft, 100))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    d->layout = true;
    if (!paint(d)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_KeyboardEvent shortcut = {.key = SDLK_F, .mod = SDL_KMOD_CTRL | SDL_KMOD_SHIFT};
    key(d, shortcut);
    if (!d->global || d->prompt != SWITCH || !finish_search(d))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_Event input = {.type = SDL_EVENT_TEXT_INPUT};
    input.text.text = "no";
    if (!event(d, &input) || !paint(d) || !d->catalog.worker)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    input.text.text = "te";
    if (!event(d, &input) || !finish_search(d))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    Search *s = &d->catalog.search;
    if (d->results != 1 || s->sensitive || s->matches != 3 || s->hits[0].line != 2 ||
        !note_same(s->hits[0].path, a->path) || strcmp(s->query, "note"))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_F2});
    key(d, (SDL_KeyboardEvent){.key = SDLK_RIGHT, .mod = SDL_KMOD_ALT});
    if (!paint(d) || s->hits[0].pan != strlen("正文 Note ") || !d->full_line)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_LEFT, .mod = SDL_KMOD_ALT});
    if (s->hits[0].pan) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_A, .mod = SDL_KMOD_CTRL});
    input.text.text = "MARKER";
    if (!event(d, &input) || !finish_search(d) || d->results != 1)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SearchHit *hit = &s->hits[0];
    size_t at = 2048 + strlen("中文");
    if (hit->offset != prefix + at || hit->pan < at - 40 || hit->pan > at)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_F2});
    if (!paint(d) || hit->manual_pan || hit->pan < at - 40)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    size_t initial = hit->pan;
    key(d, (SDL_KeyboardEvent){.key = SDLK_LEFT, .mod = SDL_KMOD_ALT});
    if (!paint(d) || !hit->manual_pan || hit->pan + 8 != initial)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    /* The beginning and end must land on different visual rows. */
    char wrapped[192];
    memset(wrapped, 'x', 160);
    strcpy(wrapped + 160, "中文MARKER");
    key(d, (SDL_KeyboardEvent){.key = SDLK_A, .mod = SDL_KMOD_CTRL});
    input.text.text = wrapped;
    if (!event(d, &input) || !finish_search(d) || d->results != 1)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    if (d->prompt || doc->anchor != prefix + 2048 - 160 || doc->caret != prefix + at + 6 ||
        !paint(d) || row_index(d, doc->anchor) >= row_index(d, doc->caret))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    size_t match = row_index(d, doc->anchor);
    if (match <= (size_t)d->page / 2 || match != a->first + (size_t)d->page / 2 || d->center)
        return SDL_SetError("Search row %zu, viewport %zu + %d", match, a->first, d->page);
    key(d, shortcut);
    if (!finish_search(d)) return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_A, .mod = SDL_KMOD_CTRL});
    input.text.text = "NOTE";
    if (!event(d, &input) || !finish_search(d) || d->results != 1 || !s->sensitive ||
        s->matches != 1)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    if (d->prompt || d->tab != a || doc->anchor != strlen("草稿\n正文 Note ") ||
        doc->caret != doc->anchor + 4 || !paint(d))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, shortcut);
    input.text.text = "text";
    if (!event(d, &input) || !finish_search(d) || d->results)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_A, .mod = SDL_KMOD_CTRL});
    input.text.text = "周计划";
    if (!event(d, &input) || !finish_search(d) || d->results)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_TAB});
    if (!finish_search(d) || !d->paths || d->results != 2 ||
        !strcmp(s->hits[0].path, s->hits[1].path))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    size_t tabs = d->ntabs;
    key(d, (SDL_KeyboardEvent){.key = SDLK_N, .mod = SDL_KMOD_CTRL});
    if (d->selected != 1 || d->ntabs != tabs || d->prompt != SWITCH)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_P, .mod = SDL_KMOD_CTRL});
    if (d->selected || !d->global || !d->paths)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
    if (d->prompt || doc->caret != doc->anchor + 4)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    key(d, shortcut);
    input.text.text = "来源";
    if (!event(d, &input) || !finish_search(d) || d->results != 1 || s->hits[0].line != 2)
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    SDL_Event click = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = 80;
    click.button.y = 73;
    if (!event(d, &click) || !paint(d) || d->tab == a || !d->tab->path ||
        !note_same(d->tab->path, "two/周计划.md") ||
        d->tab->doc.anchor != strlen("second\n磁盘 [") ||
        d->tab->doc.caret != d->tab->doc.anchor + strlen("来源"))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    smoke_history(d, SDLK_LEFT);
    if (d->tab != a || xie_undo_clean(&doc->history))
        return SDL_SetError("%s:%d check failed", __func__, __LINE__);
    Catalog paths = {0};
    paths.root = note_join("", 0, "vault");
    paths.items = calloc(501, sizeof(char *));
    bool ok = paths.root && paths.items;
    for (size_t i = 0; ok && i < 501; i++) {
        char name[32];
        snprintf(name, sizeof name, "vault/test-%zu.md", i);
        paths.items[i] = note_join("", 0, name);
        ok = paths.items[i] != NULL;
        paths.count++;
    }
    if (ok && search_update(&paths, "test", true) && paths.worker) {
        SDL_WaitThread(paths.worker, NULL);
        paths.worker = NULL;
        ok = paths.search.truncated && paths.search.count == 500 && paths.search.matches == 500;
    } else
        ok = false;
    catalog_free(&paths);
    return ok;
}

static bool vim_text(Desktop *d, const char *text)
{
    SDL_Event ev = {.type = SDL_EVENT_TEXT_INPUT};
    ev.text.text = text;
    return event(d, &ev) && paint(d);
}

#ifndef __EMSCRIPTEN__
static bool links_visible(Desktop *d)
{
    return d->prompt == SWITCH && !d->show_outline && !d->global && d->catalog.focus &&
           d->tab->path && note_same(d->catalog.focus, d->tab->path);
}

static void refresh_links(Desktop *d)
{
    if (!d->links_dirty || catalog_busy(&d->catalog) || catalog_busy(&d->refreshed)) return;
    d->links_dirty = false;
    if (!links_visible(d)) return;
    /* Keep the visible catalog alive while its successor owns the parse cache. */
    d->refreshing = d->request;
    d->refreshed.cache = d->catalog.cache;
    d->catalog.cache = (XieLinkCache){0};
    if (!start_into(d, &d->refreshed, d->catalog.both ? 2 : 1)) {
        d->notice = "Cannot refresh links";
        catalog_free(&d->refreshed);
    }
}

static bool publish_links(Desktop *d)
{
    if (d->refreshing != d->request || !links_visible(d)) {
        catalog_free(&d->refreshed);
        return true;
    }
    if (d->links_dirty || d->refreshed.status) {
        if (d->refreshed.status) d->notice = "Incomplete link refresh";
        d->catalog.cache = d->refreshed.cache;
        d->refreshed.cache = (XieLinkCache){0};
        catalog_free(&d->refreshed);
        return true;
    }
    Choice previous = {0};
    if (d->selected < d->results) previous = d->choices[d->selected];
    Catalog old = d->catalog;
    d->catalog = d->refreshed;
    d->refreshed = (Catalog){0};
    bool ok = choices(d);
    if (ok && previous.ref) {
        size_t distance = SIZE_MAX;
        for (size_t i = 0; i < d->results; i++) {
            Reference *ref = d->choices[i].ref;
            if (strcmp(ref->path, previous.path)) continue;
            if (d->graph) {
                d->selected = i;
                break;
            }
            if (ref->outgoing != previous.ref->outgoing ||
                strcmp(ref->context, previous.ref->context))
                continue;
            size_t a = ref->offset, b = previous.ref->offset;
            size_t delta = a > b ? a - b : b - a;
            if (delta < distance) {
                d->selected = i;
                distance = delta;
            }
        }
    }
    catalog_free(&old);
    return ok;
}

static bool reset_watch(Desktop *d)
{
    /* Retire the entire mailbox when a path, tab identity or save baseline changes.
       Queued SDL events carry no pointers, so an old wakeup is harmless. */
    watch_stop(d->watch);
    d->watch = NULL;
    d->rewatch = false;
    if (!d->disk_event) d->disk_event = SDL_RegisterEvents(1);
    const char **paths = calloc(d->ntabs, sizeof(*paths));
    if (!paths || !d->disk_event) {
        free(paths);
        return false;
    }
    d->watching_links = links_visible(d);
    const char *root = d->watching_links ? d->catalog.root
                       : d->tree.shown   ? d->tree.files.root
                                         : NULL;
    bool any = root != NULL;
    for (size_t i = 0; i < d->ntabs; i++) {
        paths[i] = d->tabs[i]->path;
        any |= paths[i] != NULL;
    }
    if (any) d->watch = watch_start(root, paths, d->ntabs, d->disk_event);
    free(paths);
    return !any || d->watch;
}

static bool disk_update(Desktop *d)
{
    DiskBatch batch = watch_take(d->watch);
    if (!batch.files) return false;
    bool changed = batch.names || d->reconcile_links;
    d->reconcile_links = false;
    if (batch.names && d->tree.shown && d->tree.files.root) {
        if (!tree_scan(&d->update, NULL, d->tree.files.root)) d->notice = "Cannot refresh notes";
    }
#if !defined(_WIN32) && !defined(__APPLE__)
    /* inotify needs subscriptions for newly created directories. */
    if (batch.names && (d->tree.shown || d->watching_links)) d->rewatch = true;
#endif
    for (size_t i = 0; i < batch.count && i < d->ntabs; i++) {
        Tab *t = d->tabs[i];
        DiskFile *f = &batch.files[i];
        if (!t->path) continue;
        if ((!f->data && !t->disk && !note_exists(t->path)) ||
            (f->data && t->disk && f->size == t->disk_size && !memcmp(f->data, t->disk, f->size))) {
            t->external = false;
            continue;
        }
        Edit next;
        if (!f->data || !xie_undo_clean(&t->doc.history) ||
            (t == d->tab && (d->prompt == CELL || (d->composition && *d->composition))) ||
            edit_init(&next, f->data, f->size)) {
            t->external = true;
            continue;
        }
        edit_move(&next, t->doc.anchor, 0);
        edit_move(&next, t->doc.caret, 1);
        folds_free(&t->folds);
        edit_free(&t->doc);
        t->doc = next;
        if (t->preview_edit) preview_checkpoint(t);
        SDL_free(t->disk);
        t->disk = f->data;
        f->data = NULL;
        t->disk_size = f->size;
        t->external = false;
        changed = true;
        if (t == d->tab) {
            d->layout = true;
            d->follow = d->drag = d->table = false;
            completion_clear(&d->completion);
            vim_reset(&d->vim);
            reader_reset(d);
            d->notice = "Reloaded from disk";
        }
    }
    watch_release(batch);
    if (changed && links_visible(d)) d->links_dirty = true;
    return true;
}

#define wait_disk(d) wait_disk_at(d, __LINE__)
static bool wait_disk_at(Desktop *d, int line)
{
    Uint64 start = SDL_GetTicks(), end = start + 3000;
    SDL_Event ev;
    for (;;) {
        Uint64 now = SDL_GetTicks();
        if (now >= end || !SDL_WaitEventTimeout(&ev, (Sint32)(end - now))) {
            SDL_Log("desktop-watch: no disk batch at desktop.c:%d after %llu ms", line,
                    (unsigned long long)(SDL_GetTicks() - start));
            return false;
        }
        if (ev.type == d->disk_event && disk_update(d)) return true;
    }
}

static bool watch_tree_result(Tree *tree)
{
    if (!tree->files.worker) return false;
    SDL_WaitThread(tree->files.worker, NULL);
    tree->files.worker = NULL;
    return tree_build(tree, NULL);
}

static bool smoke_watch_tree(Desktop *d)
{
    char dir[80], sub[100], path[120], added[120];
    snprintf(dir, sizeof dir, "watch-dir-%llu", (unsigned long long)SDL_GetTicksNS());
    snprintf(sub, sizeof sub, "%s/sub", dir);
    snprintf(path, sizeof path, "%s/b.md", sub);
    snprintf(added, sizeof added, "%s/a.md", sub);
    if (note_exists(dir) || !SDL_CreateDirectory(sub)) return false;
    bool ok = false;
    Tree *t = &d->tree;
    t->shown = true;
    if (!SDL_SaveFile(path, "b", 1) || !tree_scan(t, NULL, dir) || !watch_tree_result(t) ||
        t->count != 2 || !reset_watch(d) || !wait_disk(d))
        goto finish;
    tree_toggle(t);
    tree_move(t, 1);
    if (!tree_selection(t) || strcmp(tree_selection(t)->name, "b.md")) goto finish;
    if (!SDL_SaveFile(added, "a", 1) || !wait_disk(d) || !watch_tree_result(&d->update))
        goto finish;
    tree_replace(t, &d->update);
    if (t->visible != 3 || !tree_selection(t) || strcmp(tree_selection(t)->name, "b.md"))
        goto finish;
    if (!SDL_RemovePath(added) || !wait_disk(d) || !watch_tree_result(&d->update)) goto finish;
    tree_replace(t, &d->update);
    ok = t->visible == 2 && tree_selection(t) && !strcmp(tree_selection(t)->name, "b.md");
finish:
    watch_stop(d->watch);
    d->watch = NULL;
    SDL_RemovePath(added);
    SDL_RemovePath(path);
    SDL_RemovePath(sub);
    SDL_RemovePath(dir);
    return ok;
}

#define wait_refresh(d) wait_refresh_at(d, __LINE__)
static bool wait_refresh_at(Desktop *d, int line)
{
    if (!wait_disk_at(d, line)) return false;
    refresh_links(d);
    if (!d->refreshed.worker) return false;
    SDL_WaitThread(d->refreshed.worker, NULL);
    d->refreshed.worker = NULL;
    return !d->refreshed.status && publish_links(d) && paint(d);
}

static bool smoke_watch_links(Desktop *d)
{
    char dir[96], source[128], target[128], added[128];
    snprintf(dir, sizeof dir, "watch-notes-%llu", (unsigned long long)SDL_GetTicksNS());
    snprintf(source, sizeof source, "%s/sub/b.md", dir);
    snprintf(added, sizeof added, "%s/sub/a.md", dir);
    snprintf(target, sizeof target, "%s/Home.md", dir);
    char sub[112];
    snprintf(sub, sizeof sub, "%s/sub", dir);
    if (note_exists(dir) || !SDL_CreateDirectory(sub)) return false;
    const char *before = d->root;
    d->root = dir;
    bool ok = false;
    /* Reference filtering also matches full paths as subsequences. Keep the
       query specific to the second line even under a directory named keep. */
    const char query[] = "keep:正文";
    const char original[] = "keep:正文 [[Home]]";
    const char updated[] = "other [[Home]]\nkeep:正文 [[Home]]";
    const char *stage = "initial scan";
    if (!SDL_SaveFile(target, "home", 4) || !SDL_SaveFile(source, original, sizeof original - 1) ||
        !open_doc(d, target) || !check_refs(d, SDLK_G, 1) || d->tree.shown || !reset_watch(d) ||
        !wait_refresh(d) || d->results != 1)
        goto finish;
    stage = "filter and add";
    if (score_path(d->choices[0].path, query) >= 0 || edit_replace(&d->filename, query, 1) ||
        !paint(d) || d->results != 1 || !SDL_SaveFile(added, original, sizeof original - 1) ||
        !wait_refresh(d) || d->results != 2 || d->selected != 1 ||
        !note_same(d->choices[1].path, source) || strcmp(d->filename.text.data, query) ||
        d->catalog.cache.parsed != 1)
        goto finish;
    stage = "move filtered reference";
    if (!SDL_SaveFile(source, updated, sizeof updated - 1) || !wait_refresh(d) || d->results != 2 ||
        d->selected != 1 || d->choices[1].ref->line != 2)
        goto finish;
    stage = "remove filtered reference";
    if (!SDL_RemovePath(added) || !wait_refresh(d) || d->results != 1 || d->selected ||
        !note_same(d->choices[0].path, source))
        goto finish;
    stage = "graph updates";
    edit_move(&d->filename, 0, 0);
    edit_move(&d->filename, d->filename.text.len, 1);
    if (edit_replace(&d->filename, "", 2)) goto finish;
    key(d, (SDL_KeyboardEvent){.key = SDLK_TAB});
    if (!paint(d) || !d->graph || d->results != 1 || d->choices[0].incoming != 2 ||
        !SDL_SaveFile(added, original, sizeof original - 1) || !wait_refresh(d) || !d->graph ||
        d->results != 2 || d->selected != 1 || !note_same(d->choices[1].path, source) ||
        d->choices[1].incoming != 2)
        goto finish;
    if (!SDL_RemovePath(added) || !wait_refresh(d) || d->results != 1) goto finish;
    stage = "superseded worker";
    /* Finish a superseded worker after a new request has already published. */
    d->links_dirty = true;
    refresh_links(d);
    if (!d->refreshed.worker || !check_refs(d, SDLK_B, 2)) goto finish;
    SDL_WaitThread(d->refreshed.worker, NULL);
    d->refreshed.worker = NULL;
    if (!publish_links(d) || d->catalog.both || d->results != 2) goto finish;
    key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
    stage = "external draft conflict";
    Tab *home = d->tab;
    if (!open_doc(d, source)) goto finish;
    Tab *draft = d->tab;
    edit_move(&draft->doc, 0, 0);
    if (edit_replace(&draft->doc, "draft [[Home]]\n", 30) || !visit(d, home) ||
        !check_refs(d, SDLK_B, 3) || !reset_watch(d) || !wait_refresh(d) ||
        !SDL_SaveFile(source, "changed", 7) || !wait_refresh(d) || !draft->external ||
        d->results != 3 || !strstr(d->choices[0].ref->context, "draft") ||
        xie_undo_clean(&draft->doc.history))
        goto finish;
    ok = true;
finish:
    if (!ok)
        SDL_Log("desktop-watch links: %s, results=%zu selected=%zu", stage, d->results,
                d->selected);
    watch_stop(d->watch);
    d->watch = NULL;
    catalog_free(&d->refreshed);
    d->root = before;
    SDL_RemovePath(added);
    SDL_RemovePath(source);
    SDL_RemovePath(target);
    SDL_RemovePath(sub);
    SDL_RemovePath(dir);
    return ok;
}

static bool smoke_watch(Desktop *d)
{
    char path[96], temp[96];
    Uint64 id = SDL_GetTicksNS();
    snprintf(path, sizeof path, "watch-%llu.md", (unsigned long long)id);
    snprintf(temp, sizeof temp, "watch-%llu.tmp", (unsigned long long)id);
    if (note_exists(path) || note_exists(temp)) return false;
    bool ok = false;
    Tab *front = d->tab;
    if (!smoke_watch_tree(d)) return false;
    tree_free(&d->tree);
    if (!SDL_SaveFile(path, "old", 3) || !open_doc(d, path)) goto finish;
    Tab *a = d->tab;
    edit_move(&a->doc, 2, 0);
    a->first = 7;
    if (!visit(d, front) || !reset_watch(d) || !wait_disk(d)) goto finish;
    if (!SDL_SaveFile(temp, "新", 3) || !SDL_RenamePath(temp, path) || !wait_disk(d) ||
        a->first != 7 || a->doc.caret || strcmp(a->doc.text.data, "新") || d->tab != front)
        goto finish;
    if (!visit(d, a) || !SDL_RemovePath(path) || !wait_disk(d) || !a->external ||
        strcmp(a->doc.text.data, "新"))
        goto finish;
    if (!SDL_SaveFile(path, "abc", 3) || !wait_disk(d) || a->external ||
        strcmp(a->doc.text.data, "abc") || !paint(d))
        goto finish;
    if (edit_replace(&a->doc, "!", 10) || !SDL_SaveFile(path, "xyz", 3) || !wait_disk(d) ||
        !a->external || strcmp(a->doc.text.data, "!abc") || memcmp(a->disk, "abc", 3) ||
        xie_undo_clean(&a->doc.history))
        goto finish;
    ok = SDL_SaveFile(path, "abc", 3) && wait_disk(d) && !a->external && save(d) &&
         reset_watch(d) && wait_disk(d) && a->doc.history.count && !a->external;
finish:
    watch_stop(d->watch);
    d->watch = NULL;
    SDL_RemovePath(path);
    SDL_RemovePath(temp);
    return ok;
}
#undef wait_disk
#undef wait_refresh
#endif

static bool smoke_tab_strip(Desktop *d)
{
    Tab *first = d->tab;
    if (d->ntabs != 1 || !paint(d)) return false;
    size_t caret = first->doc.caret, anchor = first->doc.anchor, top = first->first;
    const char *name = "中文周计划与项目进度记录和下一阶段安排.md";
    int used, room = width(d, "中文周…", strlen("中文周…"));
    size_t fit = tab_prefix(d, name, room, &used);
    if (!fit || fit >= strlen(name) || !edit_valid_text(name, fit) ||
        used + width(d, "…", strlen("…")) > room || tab_prefix(d, "a.md", 200, &used) != 4)
        return SDL_SetError("Tab title truncation");
    size_t count = (size_t)(d->width / 150) + 4;
    for (size_t i = 1; i < count; i++)
        if (!open_doc(d, NULL)) return false;
    Tab *last = d->tab;
    last->path = SDL_strdup(name);
    if (!last->path || !paint(d) || !tab_begin(d) ||
        tab_begin(d) + (size_t)(d->width / tab_width(d)) != count)
        return false;
    SDL_Event wheel = {
        .wheel = {.type = SDL_EVENT_MOUSE_WHEEL, .mouse_x = 12, .mouse_y = 20, .y = -0.5f}};
    event(d, &wheel);
    if (d->tab != last) return false;
    if (!event(d, &wheel) || !paint(d) || d->tab != first || tab_begin(d) || first->first != top ||
        first->doc.caret != caret || first->doc.anchor != anchor)
        return false;
    wheel.wheel.y = 1;
    if (!event(d, &wheel) || !paint(d) || d->tab != last) return false;
    int w = tab_width(d);
    size_t start = tab_begin(d);
    Tab *left = d->tabs[start];
    SDL_Rect box = tab_close_box(0, w);
    SDL_Event click = {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN,
                                  .button = SDL_BUTTON_LEFT,
                                  .x = (float)(box.x - 1),
                                  .y = 20}};
    if (!event(d, &click) || !paint(d) || d->tab != left || d->ntabs != count) return false;
    if (!visit(d, last) || !paint(d) || tab_begin(d) != start) return false;
    last->mode = VIEW_PREVIEW;
    if (!vim_text(d, "V") || !d->line_select) return false;
    click.button.x = (float)(box.x + box.w / 2);
    if (!event(d, &click) || !paint(d) || d->tab != last || d->ntabs != count - 1 || d->alternate ||
        d->picker || !d->line_select || d->trail[d->current].owner != last)
        return false;
    if (!visit(d, first)) return false;
    while (d->ntabs > 1) {
        size_t before = d->ntabs;
        close_selected_tab(d, d->tabs[before - 1]);
        if (d->tab != first || d->ntabs != before - 1 || d->quit) return false;
    }
    return paint(d) && first->first == top && first->doc.caret == caret &&
           first->doc.anchor == anchor;
}

static bool smoke_picker(Desktop *d)
{
    Tab *a = d->tab;
    a->mode = VIEW_PREVIEW;
    if (!open_doc(d, NULL)) return false;
    Tab *b = d->tab;
    b->mode = VIEW_PREVIEW;
    if (!open_doc(d, NULL)) return false;
    Tab *c = d->tab;
    c->mode = VIEW_PREVIEW;
    if (a == b || b == c || d->ntabs != 3 || !paint(d)) return false;
    if (!vim_text(d, "1") || d->tab != a || !vim_text(d, "0") || d->tab != c || !vim_text(d, "g") ||
        !vim_text(d, "t") || d->tab != a || !vim_text(d, "g") || !vim_text(d, "T") || d->tab != c ||
        d->picker || !vim_text(d, "`") || d->tab != a || !vim_text(d, "2") || d->tab != b)
        return false;
    if (!vim_text(d, "?") || !d->help || !vim_text(d, "j") || d->help_first != 1 ||
        !vim_text(d, "k") || d->help_first || !vim_text(d, "/") || !vim_text(d, "k") ||
        !d->panel_typing || !d->help_count || strcmp(d->panel_query.data, "k") ||
        !panel_key(d, SDLK_BACKSPACE) || !vim_text(d, "cTrL+sHiFt+F") || d->help_count != 1 ||
        !vim_text(d, "?") || d->help || b->doc.text.len || !xie_undo_clean(&b->doc.history) ||
        !vim_text(d, "c") || !d->themes || !vim_text(d, "c") || d->themes || !vim_text(d, "T") ||
        !d->picker || !vim_text(d, "T") || d->picker)
        return false;
    if (!vim_text(d, "T") || !vim_text(d, "/") || !d->panel_typing || !panel_key(d, SDLK_X) ||
        !vim_text(d, "x") || d->ntabs != 3 || d->picker_count || !panel_key(d, SDLK_RETURN) ||
        !d->picker || !panel_key(d, SDLK_ESCAPE) || d->tab != b || b->doc.text.len)
        return false;
    if (!vim_text(d, "T") || !d->picker || d->picked_tab != 1 || !vim_text(d, "j") ||
        d->picked_tab != 2 || !panel_key(d, SDLK_X) || !vim_text(d, "x") || d->ntabs != 2 ||
        d->tab != b || !d->picker || d->picked_tab != 1 || !d->visits || d->current >= d->visits ||
        d->trail[d->current].owner != b)
        return false;
    if (!vim_text(d, "k") || !panel_key(d, SDLK_RETURN) || d->tab != a || d->picker) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_P, .mod = SDL_KMOD_CTRL | SDL_KMOD_SHIFT});
    if (!d->picker || !panel_key(d, SDLK_ESCAPE) || d->tab != a || d->picker) return false;
    return vim_text(d, "2") && d->tab == b && vim_text(d, "x") && d->ntabs == 1 && d->tab == a &&
           !d->quit && !d->alternate && !xie_undo_clean(&a->doc.history);
}

static bool preview_command(Desktop *d, const char *text)
{
    return panel_key(d, SDLK_ESCAPE) && d->prompt == EX && vim_text(d, text) &&
           panel_key(d, SDLK_RETURN);
}

static bool smoke_preview_words(Desktop *d)
{
    Tab *original = d->tab;
    if (!open_doc(d, NULL)) return false;
    Tab *t = d->tab;
    Edit *e = &t->doc;
    const char *src = "第一行\n中文 one two";
    if (edit_replace(e, src, 1)) return false;
    xie_undo_mark_saved(&e->history);
    t->mode = VIEW_PREVIEW;
    if (editing_shortcut(d, (SDL_KeyboardEvent){.key = SDLK_LEFT, .mod = SDL_KMOD_ALT},
                         "Emscripten") ||
        !paint(d) || !vim_text(d, "i") || !t->preview_edit || t->mode != VIEW_HYBRID)
        return false;
    bool tree = d->tree.shown;
    key(d, (SDL_KeyboardEvent){.key = SDLK_A, .mod = SDL_KMOD_CTRL});
    if (e->caret != strlen("第一行\n") || e->anchor != e->caret)
        return SDL_SetError("Hybrid Ctrl+A");
    key(d, (SDL_KeyboardEvent){.key = SDLK_E, .mod = SDL_KMOD_CTRL | SDL_KMOD_SHIFT});
    if (e->caret != strlen(src) || e->anchor != strlen("第一行\n") || d->tree.shown != tree)
        return SDL_SetError("Hybrid Ctrl+Shift+E");
    key(d, (SDL_KeyboardEvent){.key = SDLK_E, .mod = SDL_KMOD_CTRL});
    if (e->anchor != strlen(src) || e->caret != e->anchor) return SDL_SetError("Hybrid Ctrl+E");
    SDL_KeyboardEvent option = {.key = SDLK_LEFT, .mod = SDL_KMOD_ALT};
    SDL_KeyboardEvent cmd = {.key = SDLK_LEFT, .mod = SDL_KMOD_GUI};
    if (!editing_shortcut(d, option, "Emscripten") || e->caret != strlen("第一行\n中文 one ") ||
        !editing_shortcut(d, cmd, "Emscripten") || e->caret != strlen("第一行\n"))
        return false;
    cmd.key = SDLK_UP;
    if (!editing_shortcut(d, cmd, "Emscripten") || e->caret) return false;
    cmd.key = SDLK_DOWN;
    if (!editing_shortcut(d, cmd, "Emscripten") || e->caret != strlen(src)) return false;
    cmd.key = SDLK_BACKSPACE;
    if (!editing_shortcut(d, cmd, "Emscripten") || strcmp(e->text.data, "第一行\n")) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
    if (strcmp(e->text.data, src) || e->caret != strlen(src)) return false;
    SDL_Event word = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_W, .mod = SDL_KMOD_CTRL}};
    if (!event(d, &word) || d->tab != t || d->ntabs != 2 || !paint(d) ||
        strcmp(e->text.data, "第一行\n中文 one "))
        return SDL_SetError("Hybrid Ctrl+W");
    key(d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
    if (strcmp(e->text.data, src)) return false;
    edit_move(e, strlen("第一行\n中文"), 0);
    if (!event(d, &word) || d->tab != t || strcmp(e->text.data, "第一行\n中 one two")) return false;
    edit_move(e, e->text.len, 0);
    edit_move(e, strlen("第一行\n中 "), 1);
    if (!event(d, &word) || d->tab != t || strcmp(e->text.data, "第一行\n中 ") ||
        !preview_command(d, ":q!") || t->mode != VIEW_PREVIEW || strcmp(e->text.data, src) ||
        e->caret != strlen(src) || !xie_undo_clean(&e->history))
        return false;
    if (!vim_text(d, "i")) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_1, .mod = SDL_KMOD_CTRL});
    return !t->preview_edit && event(d, &word) && d->tab == original && d->ntabs == 1 && paint(d);
}

#ifdef XIE_WEB_HEADLESS
bool web_editor_finish_write(bool success);
#endif

static bool smoke_saved(Desktop *d)
{
#ifdef XIE_WEB_HEADLESS
    return d->saving && d->saving == d->tab && !xie_undo_clean(&d->tab->doc.history) &&
           web_editor_finish_write(true) && !d->saving;
#else
    (void)d;
    return true;
#endif
}

static bool smoke_close_confirm(Desktop *d)
{
    Tab *first = d->tab;
    if (d->ntabs != 1 || !open_doc(d, NULL)) return false;
    Tab *draft = d->tab;
    d->close_after_save = CLOSE_DOCUMENT;
    Tab other = {0};
    if (!xie_undo_clean(&other.doc.history) || saved_close_action(d, draft) != CLOSE_DOCUMENT ||
        saved_close_action(d, &other) != KEEP_OPEN)
        return false;
    d->prompt = CELL;
    if (saved_close_action(d, draft)) return false;
    d->prompt = BODY;
    if (edit_replace(&draft->doc, "草稿", 1) || saved_close_action(d, draft) || !visit(d, first) ||
        d->close_after_save || !paint(d))
        return false;
    size_t visits = d->visits, current = d->current;
    close_selected_tab(d, draft);
    if (!paint(d) || d->closing != draft || d->tab != first || d->close_choice != 2) return false;
    SDL_Event text = {.type = SDL_EVENT_TEXT_INPUT};
    text.text.text = "ignore";
    event(d, &text);
    if (!panel_key(d, SDLK_ESCAPE) || d->closing || d->tab != first || d->ntabs != 2 ||
        d->current != current || d->visits != visits || strcmp(draft->doc.text.data, "草稿"))
        return false;
    close_selected_tab(d, draft);
    if (!panel_key(d, SDLK_LEFT) || d->close_choice != 1 || !panel_key(d, SDLK_RETURN) ||
        d->closing || d->tab != first || d->ntabs != 1)
        return false;
    if (!open_doc(d, NULL) || edit_replace(&d->tab->doc, "保存中文", 2)) return false;
    draft = d->tab;
    close_tab(d);
    SDL_Rect save_box = close_button(d, 2);
    SDL_Event click = {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN,
                                  .button = SDL_BUTTON_LEFT,
                                  .x = (float)save_box.x + 2,
                                  .y = (float)save_box.y + 2}};
    if (!event(d, &click) || d->closing || d->prompt != SAVE_AS ||
        d->close_after_save != CLOSE_DOCUMENT || !panel_key(d, SDLK_ESCAPE) ||
        d->close_after_save || d->tab != draft || d->ntabs != 2)
        return false;
    char name[96];
    snprintf(name, sizeof name, "close-%llu.md", (unsigned long long)SDL_GetTicksNS());
    if (note_exists(name)) return false;
    close_tab(d);
    if (!panel_key(d, SDLK_RETURN) || d->prompt != SAVE_AS || edit_replace(&d->filename, ".", 3) ||
        !panel_key(d, SDLK_RETURN) || d->prompt != SAVE_AS || d->tab != draft ||
        xie_undo_clean(&draft->doc.history))
        return false;
    edit_move(&d->filename, 0, 1);
    if (edit_replace(&d->filename, name, 4) || !panel_key(d, SDLK_RETURN)) return false;
#ifdef XIE_WEB_HEADLESS
    if (note_exists(name) || d->saving != draft || !web_editor_finish_write(false) || d->saving ||
        d->tab != draft || d->closing || draft->path || note_exists(name) ||
        xie_undo_clean(&draft->doc.history))
        return SDL_SetError("Failed write closed draft");
    close_tab(d);
    if (!panel_key(d, SDLK_RETURN) || d->prompt != SAVE_AS || edit_replace(&d->filename, name, 5) ||
        !panel_key(d, SDLK_RETURN) || note_exists(name))
        return SDL_SetError("Retry failed");
#endif
    if (!smoke_saved(d)) return false;
    size_t len = 0;
    char *saved = SDL_LoadFile(name, &len);
    bool ok = saved && len == strlen("保存中文") && !memcmp(saved, "保存中文", len) &&
              d->tab == first && d->ntabs == 1 && !d->quit && !d->closing;
    SDL_free(saved);
    return SDL_RemovePath(name) && ok;
}

#ifdef XIE_WEB_HEADLESS
static bool smoke_pending_save(Desktop *d)
{
    Tab *a = d->tab;
    Edit *e = &a->doc;
    SDL_Event undo = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_Z, .mod = SDL_KMOD_CTRL}};
    edit_move(e, e->text.len, 0);
    if (!vim_text(d, "i") || !vim_text(d, "甲") || !preview_command(d, "wq") || d->saving != a ||
        d->close_after_save != FINISH_EDIT || !vim_text(d, "乙") || !event(d, &undo) ||
        !web_editor_finish_write(true) || d->saving || !a->preview_edit ||
        !xie_undo_clean(&e->history) || !strstr(e->text.data, "甲") || strstr(e->text.data, "乙"))
        return SDL_SetError("Typing then undoing during save should cancel automatic exit");

    if (!preview_command(d, "q!") || a->mode != VIEW_PREVIEW || !edit_history(e, 1))
        return SDL_SetError("Discarded typing remained redoable");
    if (!vim_text(d, "i") || !vim_text(d, "丙") || !preview_command(d, "wq") || d->saving != a ||
        !vim_text(d, "丁") || !web_editor_finish_write(true) || !a->preview_edit ||
        xie_undo_clean(&e->history) || !a->disk || !strstr(a->disk, "丙") ||
        strstr(a->disk, "丁") || !strstr(e->text.data, "丁") || !preview_command(d, "q!") ||
        a->mode != VIEW_PREVIEW || strcmp(e->text.data, a->disk) || !xie_undo_clean(&e->history))
        return SDL_SetError("Post-submit edit changed saved snapshot");

    if (!vim_text(d, "i") || !vim_text(d, "戊") || !preview_command(d, "wq") || d->saving != a ||
        !event(d, &undo) || !xie_undo_clean(&e->history) || !preview_command(d, "x") ||
        !a->preview_edit || d->saving != a || !vim_text(d, "己") ||
        !web_editor_finish_write(true) || !a->preview_edit || xie_undo_clean(&e->history) ||
        !strstr(e->text.data, "己") || !preview_command(d, "q!") || a->mode != VIEW_PREVIEW ||
        !strstr(e->text.data, "戊") || strstr(e->text.data, "己") || e->history.count ||
        !xie_undo_clean(&e->history))
        return SDL_SetError("Replaced undo branch did not restore committed snapshot");

    if (!vim_text(d, "i") || !vim_text(d, "庚") || !preview_command(d, "wq") || d->saving != a ||
        !open_doc(d, NULL) || d->tab == a || !visit(d, a) || !web_editor_finish_write(true) ||
        d->tab != a || !a->preview_edit || !xie_undo_clean(&e->history) ||
        !preview_command(d, "q") || a->mode != VIEW_PREVIEW)
        return SDL_SetError("Tab switch during save should cancel automatic exit");
    return true;
}
#endif

static bool smoke_preview_save(Desktop *d)
{
    Tab *a = d->tab;
    char name[96], command[112];
    snprintf(name, sizeof name, "preview-%llu.md", (unsigned long long)SDL_GetTicksNS());
    snprintf(command, sizeof command, "w %s", name);
    if (note_exists(name)) return false;
    bool ok = vim_text(d, "i") && vim_text(d, "保存") && preview_command(d, command) &&
              smoke_saved(d) && a->path && !strcmp(a->path, name) && a->preview_edit &&
              xie_undo_clean(&a->doc.history) && vim_text(d, "放弃") && preview_command(d, "q!") &&
              a->mode == VIEW_PREVIEW && !strstr(a->doc.text.data, "放弃") &&
              strstr(a->doc.text.data, "保存") && vim_text(d, "I") && vim_text(d, "再次") &&
              preview_command(d, ":wq") && smoke_saved(d) && d->tab == a && d->ntabs == 1 &&
              !d->quit && a->mode == VIEW_PREVIEW && !a->preview_edit &&
              xie_undo_clean(&a->doc.history);
    if (a->path && !strcmp(a->path, name)) {
        size_t len;
        char *data = SDL_LoadFile(name, &len);
        ok = ok && data && strstr(data, "再次") && strstr(data, "保存") && !strstr(data, "放弃");
        SDL_free(data);
#ifdef XIE_WEB_HEADLESS
        if (ok) ok = smoke_pending_save(d);
#endif
        if (!SDL_RemovePath(name)) return false;
    }
    return ok;
}

static bool smoke_match_pixels(Desktop *d, int x, int y, SDL_Color first, SDL_Color second)
{
    char path[96];
    SDL_snprintf(path, sizeof path, "match-%llu.bmp", (unsigned long long)SDL_GetTicksNS());
    if (note_exists(path) || d->capture || d->count < 2 || d->tab->first) return false;
    d->capture = path;
    bool ok = paint(d);
    d->capture = NULL;
    SDL_Surface *frame = ok ? SDL_LoadBMP(path) : NULL;
    if (!SDL_RemovePath(path) || !frame) ok = false;
    for (int i = 0; ok && i < 2; i++) {
        SDL_Color expected = i ? second : first;
        if (i) y += d->step;
        /* The first glyph can cover any one sample, including the top left
           on macOS. Require a substantial patch of the exact background
           inside the first character, excluding the row separator. */
        int hits = 0, height = d->step - 2;
        for (int dy = 0; ok && dy < height; dy++) {
            for (int dx = 0; dx < 8; dx++) {
                SDL_Color actual;
                if (!SDL_ReadSurfacePixel(frame, x + dx, y + dy, &actual.r, &actual.g, &actual.b,
                                          &actual.a)) {
                    ok = false;
                    break;
                }
                if (actual.r == expected.r && actual.g == expected.g && actual.b == expected.b)
                    hits++;
            }
        }
        if (ok && (height <= 0 || hits < 2 * height))
            ok = SDL_SetError("Search at %d,%d: %d/%d pixels match %u,%u,%u", x, y, hits,
                              8 * height, expected.r, expected.g, expected.b);
    }
    SDL_DestroySurface(frame);
    return ok;
}

static bool smoke_match_colors(Desktop *d, SDL_Color first, SDL_Color second)
{
    return smoke_match_pixels(d, d->margin, body_top(d) + 1, first, second);
}

static bool smoke_repeat_find(Desktop *d)
{
    if (!open_doc(d, NULL)) return false;
    Tab *first = d->tab;
    Edit *e = &first->doc;
    const char *source = "甲 乙\n甲";
    if (edit_replace(e, source, 10)) return false;
    first->mode = VIEW_PREVIEW;
    if (!paint(d)) return false;
    SDL_KeyboardEvent find = {.key = SDLK_F, .mod = SDL_KMOD_CTRL};
    key(d, find);
    if (d->prompt != FIND || !vim_text(d, "甲") || !panel_key(d, SDLK_RETURN) ||
        !panel_key(d, SDLK_ESCAPE) || e->anchor || e->caret != strlen("甲") ||
        !smoke_match_colors(d, theme.selected, theme.mark) || !panel_key(d, SDLK_ESCAPE) ||
        !smoke_match_colors(d, paper, paper))
        return false;
    if (!open_doc(d, NULL) || first == d->tab) return false;
    Tab *second = d->tab;
    if (edit_replace(&second->doc, "乙 甲 乙", 10)) return false;
    second->mode = VIEW_PREVIEW;
    if (!paint(d)) return false;
    key(d, find);
    if (d->prompt != FIND || active(d)->text.len || !vim_text(d, "乙") ||
        !panel_key(d, SDLK_RETURN) || !panel_key(d, SDLK_ESCAPE))
        return false;
    if (!visit(d, first) || !paint(d) || !vim_text(d, "V") || !vim_text(d, "n") || d->line_select ||
        e->anchor != strlen("甲 乙\n") || e->caret != strlen(source) ||
        !smoke_match_colors(d, theme.mark, theme.selected))
        return false;
    if (!vim_text(d, "N") || e->anchor || e->caret != strlen("甲") || !vim_text(d, "N") ||
        e->anchor != strlen("甲 乙\n"))
        return false;
    return visit(d, second) && paint(d) && panel_key(d, SDLK_F3) &&
           second->doc.anchor == strlen("乙 甲 ") && !strcmp(e->text.data, source);
}

static bool smoke_last_document(Desktop *d)
{
    while (d->ntabs > 1) remove_tab(d);
    d->keep_window = true;
    if (edit_replace(&d->tab->doc, "draft", 12)) return false;
    close_tab(d);
    if (!d->closing || !panel_key(d, SDLK_LEFT) || !panel_key(d, SDLK_RETURN) || d->closing ||
        d->quit || d->ntabs != 1 || d->tab->doc.text.len || d->tab->path || d->alternate ||
        !xie_undo_clean(&d->tab->doc.history))
        return false;
    d->tab->mode = VIEW_PREVIEW;
    close_tab(d);
    if (d->quit || d->ntabs != 1 || d->tab->mode != VIEW_HYBRID || d->visits != 1 ||
        d->trail[0].owner != d->tab || !d->tab->blank_after_close || !paint(d))
        return false;
    d->keep_window = false;
    close_tab(d);
    return d->quit;
}

static bool smoke_scroll(Desktop *d)
{
    Edit *e = &d->tab->doc;
    char lines[512];
    for (int i = 0; i < 128; i++) memcpy(lines + 4 * i, "abc\n", 4);
    lines[sizeof lines - 1] = 0;
    if (edit_replace(e, lines, 1)) return false;
    edit_move(e, 0, 0);
    d->layout = d->follow = true;
    if (!paint(d) || d->count != 128 || d->page < 1 || d->page >= 125 || d->tab->first)
        return false;
    SDL_Event wheel = {.wheel = {.type = SDL_EVENT_MOUSE_WHEEL,
                                 .mouse_x = (float)d->margin + 8,
                                 .mouse_y = (float)body_top(d) + 8,
                                 .y = -0.25f}};
    for (size_t i = 1; i <= 4; i++) {
        event(d, &wheel);
        if (!paint(d) || d->tab->first != 3 * i / 4 || e->caret || e->anchor) return false;
    }
    event(d, &wheel);
    wheel.wheel.y = 0.25f;
    event(d, &wheel);
    if (d->tab->first != 3 || !event(d, &wheel) || d->tab->first != 2) return false;
    wheel.wheel.y = -100;
    if (!event(d, &wheel) || !paint(d) || d->tab->first != d->count - (size_t)d->page) return false;
    /* Start a replacement with its first line outside the viewport. */
    edit_move(e, e->text.len, 1);
    SDL_Event preedit = {.edit = {.type = SDL_EVENT_TEXT_EDITING, .text = "zhong", .start = 2}};
    if (!event(d, &preedit) || !paint(d) || d->tab->first || e->anchor || e->caret != e->text.len)
        return SDL_SetError("Offscreen replacement start");
    preedit.edit.text = "";
    if (!event(d, &preedit) || !paint(d) || d->tab->first != d->count - (size_t)d->page ||
        e->anchor || e->caret != e->text.len)
        return SDL_SetError("Cancelled replacement endpoint");
    wheel.wheel.y = 100;
    if (!event(d, &wheel) || !paint(d) || d->tab->first) return false;
    return !edit_history(e, 0) && !e->text.len;
}

#ifdef XIE_WEB_HEADLESS
static bool smoke_clipboard(Desktop *d)
{
    Edit *clip = &d->tab->doc;
    if (edit_replace(clip, "甲乙", 1)) return false;
    edit_move(clip, 0, 1);
    key(d, (SDL_KeyboardEvent){.key = SDLK_INSERT, .mod = SDL_KMOD_CTRL});
    edit_move(clip, clip->text.len, 0);
    d->tab->mode = VIEW_PREVIEW;
    key(d, (SDL_KeyboardEvent){.key = SDLK_INSERT, .mod = SDL_KMOD_SHIFT});
    if (strcmp(clip->text.data, "甲乙")) return SDL_SetError("Paste changed preview");
    d->tab->mode = VIEW_HYBRID;
    key(d, (SDL_KeyboardEvent){.key = SDLK_INSERT, .mod = SDL_KMOD_SHIFT});
    if (strcmp(clip->text.data, "甲乙甲乙")) return SDL_SetError("Page clipboard round trip");
    edit_move(clip, 0, 1);
    SDL_Event click = {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN,
                                  .button = SDL_BUTTON_LEFT,
                                  .x = (float)d->width - 120,
                                  .y = (float)d->height - 20}};
    if (!event(d, &click) || !d->private_clipboard || strcmp(d->private_clipboard, "甲乙甲乙"))
        return SDL_SetError("Status copy");
    edit_move(clip, clip->text.len, 0);
    click.button.x += 80;
    if (!event(d, &click) || strcmp(clip->text.data, "甲乙甲乙甲乙甲乙"))
        return SDL_SetError("Status paste");
    edit_move(clip, 0, 1);
    if (!browser_paste(d, "外部\r\ntext") || strcmp(clip->text.data, "外部\ntext") ||
        d->system_paste || strcmp(d->private_clipboard, "甲乙甲乙"))
        return SDL_SetError("External paste isolation");
    d->tab->mode = VIEW_PREVIEW;
    browser_paste(d, "rejected");
    if (strcmp(clip->text.data, "外部\ntext")) return SDL_SetError("External paste in preview");
#ifdef XIE_BROWSER_DOWNLOAD
    extern bool test_downloaded(const char *, const char *, int);
    click.button.x = (float)d->width - 200;
    if (!event(d, &click) || !test_downloaded("Untitled.md", "外部\ntext", 1) ||
        xie_undo_clean(&clip->history) || d->tab->path || d->saving)
        return SDL_SetError("Download preview draft");
    d->tab->mode = VIEW_SOURCE;
    d->tab->path = SDL_strdup("/notes/计划.md");
    if (!d->tab->path) return false;
    clip->bom = true;
    clip->eol = XIE_EOL_CRLF;
    edit_move(clip, 0, 0);
    edit_move(clip, strlen("外部"), 1);
    SDL_KeyboardEvent shortcut = {.key = SDLK_M, .mod = SDL_KMOD_CTRL | SDL_KMOD_SHIFT};
    key(d, shortcut);
    shortcut.repeat = true;
    key(d, shortcut);
    if (!test_downloaded("计划.md", "\xef\xbb\xbf外部\r\ntext", 2) ||
        xie_undo_clean(&clip->history) || d->saving || clip->anchor ||
        clip->caret != strlen("外部"))
        return SDL_SetError("Download full document without saving");
#endif
    return true;
}
#endif

static bool smoke_replace_ime(Desktop *d)
{
    Edit *e = &d->tab->doc;
    const char *source = "A中😀B\n末行";
    size_t end = strlen(source) - strlen("行");
    SDL_Event ime = {.edit = {.type = SDL_EVENT_TEXT_EDITING, .text = "pin", .start = 2}};
    SDL_Event cancel = {.edit = {.type = SDL_EVENT_TEXT_EDITING, .text = ""}};
    if (edit_replace(e, source, 1)) return false;
    d->layout = true;
    for (int reverse = 0; reverse < 2; reverse++) {
        edit_move(e, reverse ? end : 1, 0);
        edit_move(e, reverse ? 1 : end, 1);
        size_t anchor = e->anchor, caret = e->caret, count = e->history.count;
        if (!event(d, &ime) || !paint(d) || !d->composition) return false;
        SDL_Rect area;
        int cursor;
        if (d->window && (!SDL_GetTextInputArea(d->window, &area, &cursor) ||
                          area.x + cursor != d->margin + width(d, "A", 1) + width(d, "pi", 2) ||
                          area.y != body_top(d)))
            return SDL_SetError("Preedit must start at the replacement range");
        if (!event(d, &cancel) || !paint(d) || d->composition || e->history.count != count ||
            e->anchor != anchor || e->caret != caret || strcmp(e->text.data, source))
            return false;
    }
    if (!event(d, &ime) || !vim_text(d, "拼") || d->composition || strcmp(e->text.data, "A拼行") ||
        edit_history(e, 0) || strcmp(e->text.data, source) || edit_history(e, 0) || e->text.len)
        return SDL_SetError("IME selection commit or undo failed");
    d->layout = true;
    ask(d, FIND);
    Edit *field = active(d);
    if (edit_replace(field, "中😀", 1)) return false;
    edit_move(field, 0, 0);
    edit_move(field, field->text.len, 1);
    if (!event(d, &ime) || !paint(d)) return false;
    SDL_Rect area;
    int cursor;
    if (d->window && (!SDL_GetTextInputArea(d->window, &area, &cursor) ||
                      area.x + cursor != 112 + width(d, "pi", 2)))
        return SDL_SetError("Find IME replacement anchor");
    return event(d, &cancel) && !edit_history(field, 0) && panel_key(d, SDLK_ESCAPE) && !d->prompt;
}

static bool rows_match_layout(Desktop *d)
{
    size_t count = d->count;
    Row *saved = malloc(count * sizeof *saved);
    if (!saved) return false;
    memcpy(saved, d->rows, count * sizeof *saved);
    bool ok = layout(d) && count == d->count;
    for (size_t i = 0; ok && i < count; i++) {
        Row *a = &saved[i], *b = &d->rows[i];
        ok = a->start == b->start && a->end == b->end && a->left == b->left && a->right == b->right;
    }
    free(saved);
    return ok;
}

static bool smoke_edit(Desktop *d)
{
    Edit *doc = &d->tab->doc;
    size_t bytes = 1000000;
    char *text = malloc(bytes + 1);
    if (!text) return false;
    memset(text, 'a', bytes);
    for (size_t i = 99; i < bytes; i += 100) {
        text[i] = '\n';
        char number[16];
        snprintf(number, sizeof number, "%04zu", i / 100);
        memcpy(text + i - 94, number, 4);
    }
    text[bytes] = 0;
    int failed = edit_replace(doc, text, 1);
    free(text);
    if (failed) return false;
    edit_move(doc, bytes / 2 + 42, 0);
    d->tab->mode = VIEW_HYBRID;
    d->layout = d->follow = true;
    if (!paint(d) || d->count < 10000) return false;
    SDL_Event insert = {.text = {.type = SDL_EVENT_TEXT_INPUT, .text = "字"}};
    SDL_Event erase = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_BACKSPACE}};
    Uint64 begin = SDL_GetTicksNS();
    for (int i = 0; i < 8; i++) {
        if (!event(d, i % 2 ? &erase : &insert) || d->layout || !paint(d) ||
            doc->text.len != bytes + (i % 2 ? 0 : 3))
            return false;
    }
    printf("SDL 1 MB edit+paint %.3f ms/key\n", (SDL_GetTicksNS() - begin) / 8000000.0);
    if (!event(d, &insert) || !paint(d)) return false;
    if (memcmp(doc->text.data + bytes / 2 + 42, "字", 3) || !rows_match_layout(d)) return false;
    char chunk[1201];
    for (size_t i = 0; i < 1200; i += 3) memcpy(chunk + i, "字", 3);
    chunk[1200] = 0;
    insert.text.text = chunk;
    for (int mode = VIEW_HYBRID; mode <= VIEW_SOURCE; mode++) {
        d->tab->mode = (ViewMode)mode;
        size_t start = bytes / 2 + 42;
        edit_move(doc, start, 0);
        edit_move(doc, start + 3, 1);
        if (!layout(d)) return false;
        size_t original = d->count;
        if (!event(d, &insert) || d->layout || d->count <= original ||
            doc->text.len != bytes + 1200 || !rows_match_layout(d))
            return false;
        edit_move(doc, start, 1);
        insert.text.text = "字";
        if (!event(d, &insert) || d->layout || d->count != original || doc->text.len != bytes + 3 ||
            !rows_match_layout(d))
            return false;
        insert.text.text = chunk;
    }
    insert.text.text = "\n";
    return event(d, &insert) && d->layout && paint(d) && doc->text.len == bytes + 4;
}

static bool smoke_preview(Desktop *d)
{
    SDL_Event ime = {
        .edit = {.type = SDL_EVENT_TEXT_EDITING, .text = "中😀abc", .start = 2, .length = 2}};
#ifdef _WIN32
    ime.edit.start = 3; /* IMM32 counts the surrogate pair twice. */
#endif
    if (!event(d, &ime) || !paint(d) || d->tab->doc.text.len || !d->composition ||
        d->input_range.start != strlen("中😀") || d->input_range.end != strlen("中😀ab"))
        return false;
    if (d->window) {
        SDL_Rect area;
        int cursor = -1;
        if (!SDL_GetTextInputArea(d->window, &area, &cursor) ||
            area.x + cursor != d->margin + width(d, "中😀", strlen("中😀")))
            return SDL_SetError("Composition anchor did not follow the editing cursor");
    }
    ime.edit.text = "";
    if (!event(d, &ime) || !paint(d) || d->composition || d->tab->doc.text.len) return false;
    char long_text[257];
    memset(long_text, 'W', sizeof long_text - 1);
    long_text[sizeof long_text - 1] = 0;
    ime.edit.text = long_text;
    ime.edit.start = ime.edit.length = -1;
    if (!event(d, &ime) || !paint(d) || d->input_range.start != strlen(long_text) ||
        d->input_range.end != strlen(long_text))
        return false;
    if (d->window) {
        SDL_Rect area;
        int cursor = -1;
        if (!SDL_GetTextInputArea(d->window, &area, &cursor) ||
            area.x + cursor != d->margin + d->body_width - 2)
            return false;
    }
    SDL_Event lost = {.type = SDL_EVENT_WINDOW_FOCUS_LOST};
    if (!event(d, &lost) || d->composition || d->tab->doc.text.len ||
        !xie_undo_clean(&d->tab->doc.history))
        return false;
    if (!smoke_replace_ime(d)) return false;
    if (!smoke_scroll(d)) return SDL_SetError("Document wheel regression");
    Edit *e = &d->tab->doc;
#ifdef XIE_WEB_HEADLESS
    d->tree.shown = true;
    focus_tree(d, true);
    if (!panel_key(d, SDLK_C) || !d->themes || !panel_key(d, SDLK_C) || d->themes ||
        !d->tree.focused || !panel_key(d, SDLK_Q) || d->quit || !d->notice ||
        !strstr(d->notice, "close the browser tab") || e->text.len)
        return false;
    focus_tree(d, false);
    d->tree.shown = false;
    d->layout = true;
#endif
    const char *anchors = "[jump](#target) [file](other.md)\nbody\n# Target";
    if (edit_replace(e, anchors, 1)) return false;
    d->tab->mode = VIEW_PREVIEW;
    d->layout = true;
    edit_move(e, 0, 0);
    if (!paint(d) || d->count != 3) return false;
    SDL_Event short_scroll = {.wheel = {.type = SDL_EVENT_MOUSE_WHEEL, .mouse_y = 100, .y = -1}};
    event(d, &short_scroll);
    if (d->tab->first) return false;
    SDL_Event press = {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN,
                                  .button = SDL_BUTTON_LEFT,
                                  .x = (float)d->margin + 2,
                                  .y = (float)body_top(d) + 4}};
    SDL_Event release = press;
    release.type = SDL_EVENT_MOUSE_BUTTON_UP;
    SDL_Event motion = {
        .motion = {.type = SDL_EVENT_MOUSE_MOTION, .x = press.button.x + 24, .y = press.button.y}};
    size_t target = (size_t)(strstr(anchors, "# Target") - anchors);
    if (!event(d, &press) || !d->anchor_click || e->caret == target || !event(d, &motion) ||
        !event(d, &release) || e->anchor == e->caret || e->caret == target)
        return false;
    if (!event(d, &press) || !paint(d) || !event(d, &release) || e->caret != target) return false;
    if (edit_history(e, 0) || e->text.len) return false;
    const char *sample = "<details>\n<summary>More</summary>\nsecret\n</details>\nend";
    if (edit_replace(e, sample, 1)) return false;
    edit_move(e, 0, 0);
    d->tab->mode = VIEW_PREVIEW;
    d->layout = true;
    if (!paint(d) || d->count != 2 || d->view.lines[0].marker != MARK_CLOSED) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    if (!paint(d) || d->count != 3 || d->view.lines[0].marker != MARK_OPEN) return false;
    SDL_Event click = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = (float)d->margin + 8;
    click.button.y = (float)body_top(d) + 4;
    event(d, &click);
    if (!paint(d) || d->count != 2 || strcmp(sample, e->text.data) || e->history.count != 1)
        return false;
    if (edit_history(e, 0) || e->text.len) return false;
    const char *first = "# 中文\n";
    const char *link = "**重点** [链接](hidden.md) ";
    char source[4096];
    SDL_strlcpy(source, first, sizeof source);
    SDL_strlcat(source, link, sizeof source);
    for (int i = 0; i < 100; i++) SDL_strlcat(source, "软换行", sizeof source);
    SDL_strlcat(source, "\n尾行", sizeof source);
    if (edit_replace(e, source, 1)) return false;
    edit_move(e, 0, 0);
    d->tab->mode = VIEW_PREVIEW;
    d->layout = true;
    if (!paint(d) || d->count < 5 || d->view.count != 3) return false;
    size_t tail = strlen(source) - strlen("尾行");
    size_t begin = strlen(first), end = begin + strlen(link);
    size_t changes = e->history.count;
    for (int reverse = 0; reverse < 2; reverse++) {
        SDL_free(d->private_clipboard);
        d->private_clipboard = NULL;
        edit_move(e, reverse ? end : begin, 0);
        edit_move(e, reverse ? begin : end, 1);
        if (!vim_text(d, "y") || d->pending_reader || d->line_select ||
            e->anchor != (reverse ? end : begin) || e->caret != (reverse ? begin : end) ||
            e->history.count != changes || strcmp(e->text.data, source) || !d->private_clipboard ||
            strcmp(d->private_clipboard, link))
            return SDL_SetError("Preview y must copy exactly the selected Markdown");
    }
    edit_move(e, 0, 0);
    if (!vim_text(d, "V") || !d->line_select || e->anchor || e->caret != strlen(first) ||
        !vim_text(d, "j") || e->caret != tail || d->line_cursor != strlen(first) ||
        !panel_key(d, SDLK_DOWN) || d->line_cursor <= strlen(first) || e->caret != tail ||
        !vim_text(d, "y") || d->line_select || !d->private_clipboard ||
        strlen(d->private_clipboard) != tail || memcmp(source, d->private_clipboard, tail))
        return false;
    if (!vim_text(d, "G") || e->caret != tail || !vim_text(d, "y") || !d->pending_reader ||
        !vim_text(d, "y") || !d->private_clipboard || strcmp(d->private_clipboard, "尾行"))
        return false;
    if (!vim_text(d, "V") || !vim_text(d, "k") || e->anchor != strlen(source) ||
        e->caret != strlen(first) || !vim_text(d, "g") || !vim_text(d, "g") || e->caret ||
        !vim_text(d, "y") || !d->private_clipboard || strcmp(d->private_clipboard, source))
        return false;
    if (!vim_text(d, "V") || !vim_text(d, "d") || !d->line_cursor || !vim_text(d, "u") ||
        d->line_cursor || !panel_key(d, SDLK_ESCAPE) || d->line_select || e->caret != e->anchor)
        return false;
    if (!vim_text(d, "y") || !panel_key(d, SDLK_ESCAPE) || !vim_text(d, "y") ||
        !d->pending_reader || strcmp(d->private_clipboard, source))
        return false;
    if (!vim_text(d, "i") || d->tab->mode != VIEW_HYBRID || d->pending_reader) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_3, .mod = SDL_KMOD_CTRL});
    if (!paint(d) || d->tab->preview_edit || e->history.checkpoint.active) return false;
    edit_move(e, tail, 0);
    edit_move(e, strlen(first), 1);
    size_t first_row = d->tab->first;
    if (!vim_text(d, "I") || d->tab->mode != VIEW_SOURCE || !d->tab->preview_edit ||
        !panel_key(d, SDLK_ESCAPE) || d->prompt != EX || !panel_key(d, SDLK_ESCAPE) || d->prompt ||
        !vim_text(d, "改稿") || !preview_command(d, ":q") || !d->tab->preview_edit ||
        !strstr(e->text.data, "改稿"))
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
    key(d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
    if (e->text.len || !vim_text(d, "branch") || !preview_command(d, ":q!") ||
        d->tab->mode != VIEW_PREVIEW || d->tab->preview_edit || e->anchor != tail ||
        e->caret != strlen(first) || d->tab->first != first_row || strcmp(source, e->text.data) ||
        e->history.count != 1)
        return false;
    return vim_text(d, "i") && preview_command(d, "q") && d->tab->mode == VIEW_PREVIEW &&
           smoke_preview_words(d) && smoke_tab_strip(d) && smoke_picker(d) &&
           smoke_close_confirm(d) && smoke_preview_save(d) && smoke_repeat_find(d) &&
           smoke_last_document(d);
}

static bool smoke_edit_keys(Desktop *d, const char *src)
{
    Edit *e = &d->tab->doc;
    size_t end = strlen(src), start = (size_t)(strchr(src, '\n') + 1 - src);
    key(d, (SDL_KeyboardEvent){.key = SDLK_A, .mod = SDL_KMOD_CTRL});
    if (e->caret != start || e->anchor != start) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_E, .mod = SDL_KMOD_CTRL});
    if (d->tree.shown || e->caret != end) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_W, .mod = SDL_KMOD_CTRL});
    if (d->quit || d->ntabs != 1 || e->caret != end - 4 || e->text.len != end - 4) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
    if (strcmp(src, e->text.data)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_LEFT, .mod = SDL_KMOD_CTRL | SDL_KMOD_SHIFT});
    if (e->anchor != end || e->caret != end - 4) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_U, .mod = SDL_KMOD_CTRL});
    if (e->text.len != end - 4 || !paint(d)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
    key(d, (SDL_KeyboardEvent){.key = SDLK_U, .mod = SDL_KMOD_CTRL});
    if (e->text.len != start || !paint(d)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
    edit_move(e, start, 0);
    key(d, (SDL_KeyboardEvent){.key = SDLK_RIGHT, .mod = SDL_KMOD_CTRL});
    if (e->caret != end - 4) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_K, .mod = SDL_KMOD_CTRL});
    if (e->text.len != end - 4 || !paint(d)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
    return paint(d) && e->caret == end && !strcmp(e->text.data, src);
}

static bool smoke_vim(Desktop *d)
{
    if (d->modal || !d->tab || !d->temporary_settings) return false;
    Tab *first = d->tab;
    key(d, (SDL_KeyboardEvent){.key = SDLK_F7});
    if (!d->modal || d->vim.mode != VIM_NORMAL || !vim_text(d, "i") || d->vim.mode != VIM_INSERT ||
        d->tab->doc.text.len)
        return false;
    const char *src = "开头 [跳转](note.md)\nsecond note";
    if (!vim_text(d, src) || !smoke_edit_keys(d, src)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
    if (d->vim.mode != VIM_NORMAL || !vim_text(d, "g") || !vim_text(d, "g") || d->tab->doc.caret ||
        !vim_text(d, "/") || d->prompt != FIND || !vim_text(d, "note"))
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    size_t offset = (size_t)(strstr(src, "note") - src);
    if (d->prompt || d->tab->doc.anchor != offset || d->tab->doc.caret != offset + 4 ||
        !vim_text(d, "n") || d->tab->doc.anchor != strlen(src) - 4 || !vim_text(d, "N") ||
        d->tab->doc.anchor != offset)
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_3, .mod = SDL_KMOD_CTRL});
    if (!vim_text(d, "d") || !vim_text(d, "i") || !vim_text(d, "u") ||
        d->tab->mode != VIEW_PREVIEW || strcmp(d->tab->doc.text.data, src) ||
        d->vim.mode != VIM_NORMAL)
        return false;
    if (!vim_text(d, ":") || !vim_text(d, "q")) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    if (d->quit || d->tab != first || !d->notice || !strstr(d->notice, "Unsaved")) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_1, .mod = SDL_KMOD_CTRL});
    if (!vim_text(d, "g") || !vim_text(d, "g") || !vim_text(d, "v") || !vim_text(d, "l") ||
        !vim_text(d, "y") || !d->vim.reg || strcmp(d->vim.reg, "开头"))
        return false;
    if (!open_doc(d, NULL) || !vim_text(d, "p") || strcmp(d->tab->doc.text.data, "开头"))
        return false;
    Tab *second = d->tab;
    if (!vim_text(d, ":") || !vim_text(d, "bn") || !panel_key(d, SDLK_RETURN) || d->tab != first ||
        !vim_text(d, ":") || !vim_text(d, "bp") || !panel_key(d, SDLK_RETURN) || d->tab != second ||
        strcmp(second->doc.text.data, "开头"))
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_O, .mod = SDL_KMOD_CTRL});
    if (d->tab != first) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_I, .mod = SDL_KMOD_CTRL});
    if (d->tab != second || !vim_text(d, "u") || d->tab->doc.text.len) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_R, .mod = SDL_KMOD_CTRL});
    if (strcmp(d->tab->doc.text.data, "开头") || !vim_text(d, ":") || !vim_text(d, "wq"))
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    char path[96];
    SDL_snprintf(path, sizeof path, "xie-vim-%llu.md", (unsigned long long)SDL_GetTicksNS());
    if (d->prompt != SAVE_AS || note_exists(path) || !vim_text(d, path)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    size_t n = 0;
    if (!smoke_saved(d)) return false;
    char *saved = SDL_LoadFile(path, &n);
    bool ok = saved && n == strlen("开头") && !memcmp(saved, "开头", n) && d->ntabs == 1 &&
              d->tab == first && !d->quit && !d->prompt;
    SDL_free(saved);
    if (!ok) return false;
    char link[160];
    SDL_snprintf(link, sizeof link, "\n\n[目标](%s)", path);
    edit_move(&first->doc, first->doc.text.len, 0);
    if (edit_replace(&first->doc, link, 100)) return false;
    d->layout = true;
    edit_move(&first->doc, strlen(src) + 3, 0);
    if (!paint(d)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    ok = d->tab != first && d->tab->path && note_same(d->tab->path, path) &&
         !strcmp(d->tab->doc.text.data, "开头");
    if (!SDL_RemovePath(path) || !ok) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_O, .mod = SDL_KMOD_CTRL});
    if (d->tab != first || !vim_text(d, "u")) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_F7});
    return !d->modal && !strcmp(d->tab->doc.text.data, src);
}

static bool smoke_file(Desktop *d)
{
    char path[96];
    SDL_snprintf(path, sizeof(path), "xie-smoke-%llu.md", (unsigned long long)SDL_GetTicksNS());
    if (note_exists(path)) return false;
    ask(d, SAVE_AS);
    if (edit_replace(&d->filename, path, 0)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    if (!d->tab->path || strcmp(d->tab->path, path) || !xie_undo_clean(&d->tab->doc.history))
        return false;
    bool ok = !edit_replace(&d->tab->doc, "追加", 500) && save(d) && read_doc(d->tab, path) &&
              !strcmp(d->tab->doc.text.data, "# 中文\n第二段追加");
    if (ok) {
        ask(d, FIND);
        ok = !edit_replace(&d->tab->query, "第二段", 0);
        key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
        ok = ok && d->tab->doc.anchor == 9 && d->tab->doc.caret == 18;
        key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
        key(d, (SDL_KeyboardEvent){.key = SDLK_O, .mod = SDL_KMOD_CTRL});
        key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
        ok = ok && d->prompt == BODY && !strcmp(d->tab->doc.text.data, "# 中文\n第二段追加");
        ok = ok && !edit_replace(&d->tab->doc, "!", 600);
        ok = ok && !save_as(d, ".") && !xie_undo_clean(&d->tab->doc.history) &&
             !strcmp(d->tab->path, path);
    }
#ifndef __EMSCRIPTEN__
    /* The destination appeared during Save As, or changed again after confirmation. */
    char temp[112];
    SDL_snprintf(temp, sizeof temp, "%s.tmp", path);
    FILE *f = note_create(temp);
    if (f) {
        bool wrote = fputs("draft", f) >= 0;
        int closed = fclose(f);
        const char stale[] = "# 中文\n第二段追删";
        ok = ok && wrote && !closed && !publish_note(temp, path, NULL, 0) && note_exists(temp) &&
             !publish_note(temp, path, stale, sizeof stale - 1) && note_exists(temp);
        size_t n = 0;
        void *disk = SDL_LoadFile(path, &n);
        ok = ok && disk && n == sizeof stale - 1 && !memcmp(disk, d->tab->disk, n);
        SDL_free(disk);
        atomic_discard_temp(temp);
    } else
        ok = false;
#endif
    return SDL_RemovePath(path) && ok;
}

#if defined(XIE_MERMAN) && !defined(__EMSCRIPTEN__)
#include "../../test/chart_samples.h"

static bool smoke_chart(Desktop *d, const char *body)
{
    Edit *doc = &d->tab->doc;
    char input[1024];
    int len = snprintf(input, sizeof input, "~~~mermaid\n%s\n~~~\nafter", body);
    if (len < 0 || (size_t)len >= sizeof input) return false;
    edit_move(doc, 0, 0);
    edit_move(doc, doc->text.len, 1);
    if (edit_replace(doc, input, 1) || !layout(d) || d->diagram_error || d->count < 2) return false;
    Diagram *pic = d->rows[0].diagram;
    if (!pic || !pic->texture || pic->kind != MERMAID || pic->width <= 0 || pic->height <= 0 ||
        pic->width > d->width || d->rows[d->count - 1].diagram ||
        d->rows[d->count - 1].start != (size_t)len - 5 || strcmp(doc->text.data, input))
        return false;

    /* Draw one strip at a time so even diagrams taller than the viewport
       are checked. A missing draw or a blank PNG leaves uniform pixels. */
    bool detail = false;
    int remaining = pic->height;
    for (size_t i = 0; i + 1 < d->count; i++) {
        if (remaining <= 0 || d->rows[i].diagram != pic || d->rows[i].part != i) return false;
        SDL_Rect area = {0, 0, pic->width, SDL_min(d->step, remaining)};
        rect(d, 0, 0, area.w, area.h, (SDL_Color){255, 255, 255, 255});
        prepare_picture(d, pic, 0, 0, area.w, area.h);
        diagram_draw(pic, d->renderer, 0, 0, d->step, i);
        SDL_Surface *s = SDL_RenderReadPixels(d->renderer, &area);
        if (!s) return false;
        int bytes = SDL_BYTESPERPIXEL(s->format);
        for (int y = 0; !detail && y < s->h; y++) {
            const unsigned char *row = (const unsigned char *)s->pixels + y * s->pitch;
            for (int x = 1; x < s->w; x++)
                if (memcmp(row, row + x * bytes, bytes)) {
                    detail = true;
                    break;
                }
        }
        SDL_DestroySurface(s);
        remaining -= area.h;
    }
    return detail && !remaining;
}

static bool smoke_chart_gallery(Desktop *d)
{
    size_t ascii = SDL_arraysize(chart_ascii), total = ascii + SDL_arraysize(chart_raster);
    if (total != 34) return SDL_SetError("Expected 34 diagram samples");
    for (size_t i = 0; i < total; i++) {
        const char *body = i < ascii ? chart_ascii[i] : chart_raster[i - ascii];
        if (!smoke_chart(d, body)) return SDL_SetError("Diagram %zu failed: %s", i + 1, body);
    }
    return true;
}
#endif

#ifdef XIE_RATEX
static bool smoke_grid_formula(Desktop *d, bool modal)
{
    GridRow *r = &d->grid.rows[2];
    if (r->columns != 2 || r->math_end != r->math_begin + 1 || r->math_end > d->nformulas)
        return SDL_SetError("Expected one formula in the body row");
    FormulaSpan f = d->formulas[r->math_begin];
    if (!f.image->texture || strcmp(f.image->source, "{x^2}")) return false;
    int left = modal ? SDL_max(18, (d->width - r->natural) / 2) : d->margin;
    SDL_Rect area = {left, 40, modal ? r->cells[0].full : r->cells[0].width, d->step};
    /* Suppress only the texture. A cell painted as literal text would produce
       identical pixels in both frames. */
    SDL_Surface *frames[2];
    for (int i = 0; i < 2; i++) {
        if (!SDL_SetTextureAlphaMod(f.image->texture, i ? 255 : 0)) return false;
        draw_grid_row(d, 2, 1, 40, modal);
        frames[i] = SDL_RenderReadPixels(d->renderer, &area);
    }
    bool changed = false;
    if (frames[0] && frames[1]) {
        for (int y = 0; y < area.h; y++) {
            const unsigned char *a = frames[0]->pixels, *b = frames[1]->pixels;
            if (memcmp(a + y * frames[0]->pitch, b + y * frames[1]->pitch,
                       area.w * SDL_BYTESPERPIXEL(frames[0]->format)))
                changed = true;
        }
    }
    SDL_DestroySurface(frames[0]);
    SDL_DestroySurface(frames[1]);
    return changed || SDL_SetError("Missing table formula pixels (modal %d)", modal);
}

static bool smoke_formula(Desktop *d)
{
    Edit *doc = &d->tab->doc;
    const char *input = "正文 $x^2$ 加 $\\pi$ 和 `$skip$`\n\n"
                        "$$\n\\frac{1}{\\sqrt{2}}\n$$\n\nend";
    if (edit_replace(doc, input, 1) || !layout(d) || d->nformulas != 2 || d->count < 5)
        return false;
    Row row = d->rows[0];
    FormulaSpan f = d->formulas[0];
    if (row.math_end != 2 || !f.image->texture || f.begin != strlen("正文 ") ||
        f.end != strlen("正文 $x^2$"))
        return false;
    int left = xpos(d, row, f.begin), right = xpos(d, row, f.end);
    if (right - left != f.width || hit(d, 0, left + 1) != f.begin || hit(d, 0, right - 1) != f.end)
        return false;
    size_t block = row_index(d, (size_t)(strstr(input, "\\frac") - input));
    if (!d->rows[block].diagram || d->rows[block].diagram->kind != MATH_BLOCK ||
        d->rows[block].diagram->height <= d->step || !paint(d))
        return false;
    size_t caret = doc->caret;
    for (int step = 1; step <= FORMULA_MODES; step++) {
        if (!panel_key(d, SDLK_F8) || !panel_key(d, SDLK_TAB) || !panel_key(d, SDLK_UP) ||
            d->option != FORMULA_OPTION || !panel_key(d, SDLK_RIGHT) ||
            !panel_key(d, SDLK_RETURN) || !paint(d) || strcmp(input, doc->text.data) ||
            doc->caret != caret || d->diagrams.formula_mode != step % FORMULA_MODES)
            return false;
        block = row_index(d, (size_t)(strstr(input, "\\frac") - input));
        if (step == FORMULA_BLOCKS &&
            (d->nformulas || !d->rows[block].diagram || !strstr(d->rows[0].line->data, "$x^2$")))
            return false;
        if (step == FORMULA_TEXT &&
            (d->nformulas || d->rows[block].diagram || !strstr(d->rows[0].line->data, "π") ||
             !strstr(d->rows[0].line->data, "$skip$")))
            return false;
    }
    if (d->nformulas != 2 || !d->rows[block].diagram) return false;
    edit_move(doc, f.begin + 1, 0);
    if (!layout(d) || d->nformulas || !d->rows[0].line->expanded) return false;
    doc->anchor = 0;
    doc->caret = doc->text.len;
    if (edit_replace(doc, "$$\\frac{$$\n\nend", 2) || !layout(d) || !d->diagram_error ||
        d->rows[0].diagram || d->rows[0].line->length != strlen("$$\\frac{$$"))
        return false;

    const char *shapes = "$$\\xcancel{x}$$\n\n$$\\begin{pmatrix}1&2\\\\3&4\\end{pmatrix}$$\n\nend";
    edit_move(doc, 0, 0);
    edit_move(doc, doc->text.len, 1);
    if (edit_replace(doc, shapes, 2) || !layout(d) || d->diagram_error || !d->count ||
        !d->rows[0].diagram || !d->rows[0].diagram->texture ||
        d->rows[0].diagram->kind != MATH_BLOCK)
        return SDL_SetError("Missing cancellation strokes");
    block = row_index(d, (size_t)(strstr(shapes, "\\begin") - shapes));
    if (block >= d->count || !d->rows[block].diagram || !d->rows[block].diagram->texture ||
        d->rows[block].diagram == d->rows[0].diagram || d->rows[block].diagram->height <= d->step ||
        !paint(d) || strcmp(doc->text.data, shapes))
        return SDL_SetError("Matrix display failed");

    const char *custom = "中文 $\\sq{x}$\n\n$$\\sq{y}$$\n\n"
                         "\\newcommand{\\sq}[1]{#1^2}\n\nend";
    doc->anchor = 0;
    doc->caret = doc->text.len;
    if (edit_replace(doc, custom, 3) || !layout(d) || d->nformulas != 1)
        return SDL_SetError("Expected one inline macro, got %zu", d->nformulas);
    size_t at = (size_t)(strstr(custom, "$$") - custom);
    for (int power = 2; power <= 3; power++) {
        block = row_index(d, at);
        Diagram *display = d->rows[block].diagram;
        if (!display || !display->texture || d->nformulas != 1 ||
            strcmp(display->source, power == 2 ? "{y^2}" : "{y^3}") ||
            strcmp(d->formulas[0].image->source, power == 2 ? "{x^2}" : "{x^3}") ||
            d->formulas[0].end != strlen("中文 $\\sq{x}$"))
            return SDL_SetError("Power %d: block %s inline %s", power,
                                display ? display->source : "-",
                                d->nformulas ? d->formulas[0].image->source : "-");
        if (power == 2) {
            size_t pos = (size_t)(strstr(custom, "^2") - custom) + 1;
            edit_move(doc, pos, 0);
            edit_move(doc, pos + 1, 1);
            if (edit_replace(doc, "3", 4)) return false;
            edit_move(doc, doc->text.len, 0);
            if (!layout(d)) return false;
        }
    }
    doc->anchor = 0;
    doc->caret = doc->text.len;
    const char *optional = "a $\\power{x}$\n\n$$\\power[3]{y}$$\n\n"
                           "\\newcommand{\\power}[2][2]{#2^#1}\n\nend";
    if (edit_replace(doc, optional, 5) || !layout(d)) return false;
    block = row_index(d, (size_t)(strstr(optional, "$$") - optional));
    if (!d->rows[block].diagram || !d->rows[block].diagram->texture ||
        strcmp(d->rows[block].diagram->source, "{y^3}") || d->nformulas != 1 ||
        !d->formulas[0].image || strcmp(d->formulas[0].image->source, "{x^2}") ||
        d->formulas[0].end != strlen("a $\\power{x}$"))
        return SDL_SetError(
            "Optional macro: block %s, %zu inline, first %s ending at %zu",
            d->rows[block].diagram ? d->rows[block].diagram->source : "-", d->nformulas,
            d->nformulas && d->formulas[0].image ? d->formulas[0].image->source : "-",
            d->nformulas ? d->formulas[0].end : 0);
    doc->anchor = 0;
    doc->caret = doc->text.len;
    if (edit_replace(doc, "$$\\loop$$\n\n\\newcommand{\\loop}{\\loop}\n\nend", 5) || !layout(d) ||
        d->rows[0].diagram || d->rows[0].line->length != strlen("$$\\loop$$"))
        return SDL_SetError("Recursive macro fallback");
    doc->anchor = 0;
    doc->caret = doc->text.len;
    const char *table = "| $a$ | 说明 |\n| --- | --- |\n| 中文<br>$\\sq{x}$ | `$skip$` |\n"
                        "| $left | right$ |\n\n\\newcommand{\\sq}[1]{#1^2}\n\nend";
    if (edit_replace(doc, table, 6) || !layout(d) || !d->grid.rows || d->grid.count < 4 ||
        d->grid.rows[0].math_end != 1 || d->nformulas != 2)
        return SDL_SetError("Table math count %zu", d->nformulas);
    if (!smoke_grid_formula(d, false) || !smoke_grid_formula(d, true)) return false;
    d->diagrams.formula_mode = FORMULA_BLOCKS;
    if (!layout(d) || d->nformulas || strcmp(doc->text.data, table)) return false;
    doc->anchor = 0;
    doc->caret = doc->text.len;
    const char *fenced = "~~~TeX\n\\sq{y}\n~~~\n\n\\newcommand{\\sq}[1]{#1^2}\n\n"
                         "~~~tex\n\\newcommand{\\pair}[2]{(#1,#2)}\n~~~\n\n~~~math\nx";
    if (edit_replace(doc, fenced, 7) || !layout(d) || d->diagram_error || !d->count ||
        !d->rows[0].diagram || !d->rows[0].diagram->texture ||
        d->rows[0].diagram->kind != MATH_BLOCK || strcmp(d->rows[0].diagram->source, "{y^2}") ||
        d->rows[d->count - 1].diagram || d->rows[0].end != strlen("~~~TeX\n\\sq{y}\n~~~"))
        return false;
    edit_move(doc, 9, 0);
    return layout(d) && !d->rows[0].diagram && d->view.lines[0].expanded &&
           !strcmp(doc->text.data, fenced);
}
#endif

static bool smoke_remote(Desktop *d, unsigned port)
{
    char source[256];
    snprintf(source, sizeof source, "![image](http://127.0.0.1:%u/tile?x=1)", port);
    Edit *e = &d->tab->doc;
    if (edit_replace(e, source, 1)) return false;
    edit_move(e, 0, 0);
    d->tab->mode = VIEW_PREVIEW;
    d->layout = true;
    if (!paint(d) || d->diagrams.head || d->diagrams.active || !d->count ||
        !d->rows[0].line->remote || d->rows[0].line->length != strlen(source))
        return false;
    if (!panel_key(d, SDLK_F8) || !panel_key(d, SDLK_TAB) || !panel_key(d, SDLK_UP) ||
        !panel_key(d, SDLK_UP) || !panel_key(d, SDLK_UP) || !panel_key(d, SDLK_UP) ||
        !panel_key(d, SDLK_UP) || d->option != 4 || !panel_key(d, SDLK_RIGHT) || !d->draft[4] ||
        !panel_key(d, SDLK_ESCAPE) || d->diagrams.auto_images || !paint(d) || d->diagrams.head)
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    if (!paint(d) || !d->diagrams.worker || !diagram_finish(&d->diagrams, d->renderer, true))
        return false;
    d->media_ready = true;
    if (!paint(d) || !d->rows[0].diagram || !d->rows[0].diagram->texture ||
        d->rows[0].diagram->texture->w != 2 || strcmp(e->text.data, source))
        return false;
    d->tab->mode = VIEW_SOURCE;
    return paint(d) && !d->diagrams.head && !d->rows[0].diagram;
}

static bool smoke_image(Desktop *d)
{
    const char *name = "xie-image & fixture.bmp";
    if (note_exists(name)) return false;
    SDL_Surface *surface = SDL_CreateSurface(1600, 360, SDL_PIXELFORMAT_RGBA32);
    if (!surface) return false;
    bool ok = SDL_FillSurfaceRect(surface, NULL, 0xff88bbff) && SDL_SaveBMP(surface, name);
    SDL_DestroySurface(surface);
    if (!ok) return false;
    ok = false;
    Edit *doc = &d->tab->doc;
    d->diagrams.synchronous = false;
    const char *input =
        "![sample](xie-image%20&amp;%20fixture.bmp)\n\n![[xie-image & fixture.bmp]]\n\n"
        "<img alt='sample' src=\"xie-image & fixture.bmp\" />\n\nend";
    if (edit_replace(doc, input, 1) || !layout(d) || !d->diagrams.active || d->rows[0].diagram)
        goto cleanup;
#ifdef __EMSCRIPTEN__
    if (d->diagrams.worker) goto cleanup;
#else
    if (!d->diagrams.worker) goto cleanup;
#endif
    size_t screen = row_index(d, doc->caret);
    if (!screen || screen >= (size_t)d->page || !diagram_finish(&d->diagrams, d->renderer, true))
        goto cleanup;
    d->media_ready = true;
    if (!paint(d) || !d->tab->first || row_index(d, doc->caret) != screen + d->tab->first)
        goto cleanup;
    Diagram *pic = d->rows[0].diagram;
    if (!pic || pic->next || !pic->texture || pic->texture->w != 1600 || pic->width > d->width ||
        pic->height != pic->width * 360 / 1600)
        goto cleanup;
    size_t second = row_index(d, strlen("![sample](xie-image%20&amp;%20fixture.bmp)\n\n"));
    if (!second || second >= d->count || d->rows[second].diagram != pic) goto cleanup;
    const char *html = strstr(input, "<img ");
    if (!html) goto cleanup;
    size_t third = row_index(d, (size_t)(html - input));
    if (third <= second || third >= d->count || d->rows[third].diagram != pic) goto cleanup;
    edit_move(doc, 2, 0);
    if (!layout(d) || d->rows[0].diagram || !d->rows[0].line->expanded) goto cleanup;
    d->tab->mode = VIEW_SOURCE;
    if (!layout(d) || d->diagrams.head) goto cleanup;
    d->tab->mode = VIEW_PREVIEW;
    if (!layout(d) || !d->diagrams.active || d->count < 4) goto cleanup;
    d->tab->first = 3;
    size_t old_top = d->rows[3].start;
    if (!old_top || row_index(d, doc->caret) >= 3 ||
        !diagram_finish(&d->diagrams, d->renderer, true))
        goto cleanup;
    d->media_ready = true;
    if (!paint(d) || d->tab->first <= 3 || d->rows[d->tab->first].start != old_top) goto cleanup;
    size_t saved_top = d->tab->first;
    if (!panel_key(d, SDLK_RETURN) || !viewing(d) || d->viewer.scale ||
        picture_scale(d, viewing(d)) >= 1 || !panel_key(d, SDLK_1) || d->viewer.scale != 1 ||
        !panel_key(d, SDLK_RIGHT) || d->viewer.x != -48)
        goto cleanup;
    SDL_Event zoom = {.type = SDL_EVENT_MOUSE_WHEEL};
    zoom.wheel.y = 1;
    if (!event(d, &zoom) || !paint(d) || d->viewer.scale <= 1 || !panel_key(d, SDLK_0) ||
        d->viewer.scale || d->viewer.x || !panel_key(d, SDLK_ESCAPE) || d->viewer.shown ||
        doc->caret != 2 || d->tab->first != saved_top || strcmp(doc->text.data, input))
        goto cleanup;
    d->tab->first = 0;
    SDL_Event click = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
    click.button.button = SDL_BUTTON_LEFT;
    click.button.clicks = 2;
    click.button.x = (float)d->margin + 5;
    click.button.y = (float)body_top(d) + 5;
    if (!event(d, &click) || !paint(d) || !viewing(d)) goto cleanup;
    d->tab->mode = VIEW_SOURCE;
    d->layout = true;
    if (!paint(d) || d->viewer.shown || d->diagrams.head) goto cleanup;
    d->tab->mode = VIEW_PREVIEW;
    if (!layout(d) || !d->diagrams.active || !open_doc(d, NULL) || !layout(d)) goto cleanup;
    ok = diagram_finish(&d->diagrams, d->renderer, true) && layout(d) && !d->diagrams.head &&
         d->count == 1 && !d->rows[0].diagram;
cleanup:
    return SDL_RemovePath(name) && ok;
}

static bool smoke_table(Desktop *d)
{
    Edit *e = &d->tab->doc;
    const char *html = "<table><tr><th align='right'>序号</th><th>任务</th></tr>\n"
                       "<tr><td>12<br>34</td><td>[[计划|明天]]</td></tr></table>\n尾行";
    if (edit_replace(e, html, 1)) return false;
    d->layout = true;
    if (!paint(d) || !d->grid.rows || d->grid.count != 4 || d->grid.rows[2].height != 2 ||
        d->grid.rows[2].cells[0].align != XIE_ALIGN_RIGHT || d->view.lines[3].number != 3)
        return false;
    size_t target = (size_t)(strstr(html, "明天") - html);
    if (hit_cell(d, row_index(d, target), d->margin + d->grid.rows[2].cells[1].spans[0].x + 1,
                 true) != target)
        return false;
    if (edit_replace(&d->tab->query, "计划", 1)) return false;
    d->tab->show_matches = true;
    int tx = d->margin + d->grid.rows[2].cells[1].spans[0].x + 3;
    int ty = body_top(d) + (int)row_index(d, target) * d->step + 1;
    if (!smoke_match_pixels(d, tx, ty, theme.mark, paper)) return false;
    d->tab->show_matches = false;
    edit_move(e, target, 0);
    if (!paint(d) || d->view.count != 3 || !d->view.lines[0].expanded || d->grid.rows) return false;
    if (edit_history(e, 0) || e->text.len) return false;
    const char *header =
        "表格前<br><kbd>Esc</kbd> <mark>重点</mark>\n\n| 序号 | 任务 | 备注 |\n| ---: | :---: | :--- |\n";
    const char *row =
        "| 12<br>34 | [[计划|明天]] | "
        "长段落用于检查中文单元格的自动换行和源码定位。"
        "窗口比较窄时应当保留每一个字，尤其是第二行和第三行。"
        "独立查看器允许水平移动到行尾，并且可以向下滚动。"
        " Long text keeps the next column boundary and the entire half-page pan reachable "
        "even when the fallback font renders CJK characters as narrow glyphs. |\n";
    if (edit_replace(e, header, 10)) return false;
    for (int i = 0; i < 34; i++)
        if (edit_replace(e, row, 20 + i)) return false;
    edit_move(e, 0, 0);
    d->layout = true;
    if (!paint(d) || d->grid.count < 38 || !d->grid.rows) return false;
    GridRow *r = &d->grid.rows[4];
    if (r->columns != 3 || r->height < 2 || r->header != 2 || r->last != 37 ||
        r->cells[0].align != XIE_ALIGN_RIGHT || r->cells[1].align != XIE_ALIGN_CENTER ||
        r->cells[0].count != 2 || r->cells[2].count < 2)
        return false;
    GridSpan second = r->cells[2].spans[1];
    size_t pos = view_source(&d->view.lines[4], second.begin);
    size_t index = row_index(d, pos);
    const char *label_start = strstr(e->text.data, "明天");
    if (!label_start || !index) return false;
    size_t alias = (size_t)(label_start - e->text.data);
    if (hit_cell(d, index - 1, d->margin + r->cells[1].spans[0].x + 1, true) != alias) return false;
    if (d->rows[index].part != 1 || d->rows[index].grid != r ||
        hit(d, index, d->margin + second.x) != pos)
        return false;
    SDL_Event click = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = (float)(d->margin + second.x);
    click.button.y = (float)(body_top(d) + (int)index * d->step + 2);
    if (!event(d, &click) || !paint(d) || e->caret != pos || !d->view.lines[2].expanded ||
        !d->view.lines[37].expanded)
        return false;
    d->drag = false;
    SDL_KeyboardEvent start = {.key = SDLK_R, .mod = SDL_KMOD_CTRL};
    key(d, start);
    if (d->prompt != CELL || !paint(d) || d->cell.row != 2)
        return SDL_SetError("table draft at %d, prompt %d row %zu", __LINE__, d->prompt,
                            d->cell.row);
    SDL_Event value = {.type = SDL_EVENT_TEXT_INPUT};
    value.text.text = "bad|pipe";
    if (!event(d, &value))
        return SDL_SetError("table draft at %d, prompt %d row %zu", __LINE__, d->prompt,
                            d->cell.row);
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    if (d->prompt != CELL || strstr(e->text.data, "bad|pipe"))
        return SDL_SetError("table draft at %d, prompt %d row %zu", __LINE__, d->prompt,
                            d->cell.row);
    key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
    if (d->prompt || e->caret != pos)
        return SDL_SetError("table draft at %d, prompt %d row %zu", __LINE__, d->prompt,
                            d->cell.row);
    key(d, start);
    key(d, (SDL_KeyboardEvent){.key = SDLK_N, .mod = SDL_KMOD_CTRL});
    key(d, (SDL_KeyboardEvent){.key = SDLK_TAB, .mod = SDL_KMOD_SHIFT});
    if (!paint(d) || !d->draft_grid.rows || d->cell.col != 1) return false;
    value.text.text = "草稿";
    if (d->prompt != CELL || d->cell.row != 3 || !event(d, &value))
        return SDL_SetError("table draft at %d, prompt %d row %zu", __LINE__, d->prompt,
                            d->cell.row);
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    if (d->prompt || !strstr(e->text.data, "草稿") || edit_history(e, 0) ||
        strstr(e->text.data, "草稿"))
        return SDL_SetError("table draft at %d, prompt %d row %zu", __LINE__, d->prompt,
                            d->cell.row);
    edit_move(e, pos, 0);
    key(d, (SDL_KeyboardEvent){.key = SDLK_3, .mod = SDL_KMOD_CTRL});
    if (!paint(d) || d->count < 2 || d->rows[0].line != d->rows[1].line ||
        d->rows[1].left != strlen("表格前\n") || d->view.lines[0].rich.nruns != 2)
        return false;
    size_t first = d->tab->first;
    SDL_Event k = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_RETURN}};
    for (int pass = 0; pass < 3; pass++) {
        if (!panel_key(d, SDLK_F8) || !panel_key(d, SDLK_TAB)) return false;
        for (int i = 0; i < TABLE_OPTION; i++)
            if (!panel_key(d, SDLK_DOWN)) return false;
        if (!panel_key(d, SDLK_RIGHT) || !panel_key(d, pass ? SDLK_RETURN : SDLK_ESCAPE) ||
            d->compact != (pass == 1) || e->caret != pos || !paint(d))
            return false;
        r = &d->grid.rows[4];
        if (r->columns != 3 || r->cells[0].count != 2 || !r->cells[2].count) return false;
        if (pass != 1) {
            if (r->cells[2].count < 2) return false;
            continue;
        }
        GridSpan cut = r->cells[2].spans[0];
        if (r->height != 2 || r->cells[2].count != 1 || cut.begin >= cut.end ||
            cut.end >= cut.logical_end || cut.logical_end != d->view.lines[4].cells[2].right ||
            ((unsigned char)d->view.lines[4].data[cut.end] & 0xc0) == 0x80 ||
            grid_part(r, cut.logical_end - 1) != 0 || !panel_key(d, SDLK_RETURN) || !d->table ||
            d->grid.rows[4].natural <= d->width || !panel_key(d, SDLK_L) ||
            d->table_x != width(d, "0", 1) || !panel_key(d, SDLK_END) ||
            d->table_x <= width(d, "0", 1) || !panel_key(d, SDLK_ESCAPE) || d->table)
            return false;
    }
    if (!event(d, &k) || !paint(d) || !d->table || d->table_header != 2) return false;
    GridRow *header_row = &d->grid.rows[2];
    if (header_row->columns != 3 || header_row->natural <= d->width) return false;
    int boundary = header_row->cells[1].natural;
    k.key.key = SDLK_L;
    if (!event(d, &k) || !boundary || d->table_x != boundary) return false;
    SDL_Event wheel = {.wheel = {.type = SDL_EVENT_MOUSE_WHEEL, .y = 0.5f}};
    SDL_Keymod mods = SDL_GetModState();
    SDL_SetModState(SDL_KMOD_SHIFT);
    bool snapped = event(d, &wheel) && d->table_x == boundary && event(d, &wheel) && !d->table_x;
    SDL_SetModState(mods);
    if (!snapped) return false;
    k.key.mod = SDL_KMOD_SHIFT;
    if (!event(d, &k) || d->table_x != (d->width - 36) / 2) return false;
    k.key.mod = 0;
    /* A shorter font can center the table below y=55. Exercise a point
       inside the modal independently of its row height. */
    click.button.x = (float)d->width / 2;
    click.button.y = (float)d->height / 2;
    if (!event(d, &click) || !d->table) return false;
    click.button.y = (float)(d->height - 10);
    if (!event(d, &click) || d->table || e->caret != pos) return false;
    k.key.key = SDLK_RETURN;
    if (!event(d, &k) || !d->table || d->table_x) return false;
    k.key.key = SDLK_END;
    if (!event(d, &k) || !paint(d) || d->table_x <= 0) return false;
    k.key.key = SDLK_G;
    k.key.mod = SDL_KMOD_SHIFT;
    if (!event(d, &k) || !paint(d) || !d->table_top || d->table_top + table_window(d).page != 68)
        return false;
    k.key.mod = 0;
    if (!event(d, &k) || !event(d, &k) || d->table_top || d->table_x) return false;
    int saved_height = d->height;
    d->height = 96 + d->step;
    TableWindow tiny = table_window(d);
    if (tiny.pinned || tiny.page != 1 || tiny.rows != 69) return false;
    pan_table(d, 0, SDL_MAX_SINT32);
    draw_table(d);
    if (d->table_top != 68) return false;
    d->height = saved_height;
    pan_table(d, 0, -68);
    if (d->table_top || table_window(d).pinned != 1) return false;
    k.key.key = SDLK_ESCAPE;
    if (!event(d, &k) || !paint(d) || d->table) return false;
    value.text.text = "i";
    if (!event(d, &value) || !paint(d) || d->prompt != CELL || d->cell.row != 2 ||
        d->cell.col != 2 || !d->tab->preview_edit)
        return false;
    value.text.text = "temporary";
    if (!event(d, &value)) return false;
    k.key.key = SDLK_RETURN;
    if (!event(d, &k) || !paint(d) || !strstr(e->text.data, "temporary")) return false;
    k.key.key = SDLK_ESCAPE;
    if (!event(d, &k) || d->prompt != EX) return false;
    value.text.text = ":q!";
    if (!event(d, &value)) return false;
    k.key.key = SDLK_RETURN;
    if (!event(d, &k) || !paint(d) || d->tab->mode != VIEW_PREVIEW ||
        strstr(e->text.data, "temporary") || !event(d, &k) || !d->table)
        return false;
    k.key.key = SDLK_ESCAPE;
    return event(d, &k) && paint(d) && !d->table && e->caret == pos && d->tab->first == first &&
           !strncmp(e->text.data, header, strlen(header)) &&
           e->text.len == strlen(header) + 34 * strlen(row);
}

static bool smoke_outline(Desktop *d)
{
    Edit *e = &d->tab->doc;
    const char *src = "# 标题\n**目标**\n---\n~~~\n## 隐藏\n~~~\n### 目标\n    隐藏\n===\n尾行";
    if (edit_replace(e, src, 200)) return false;
    edit_move(e, 0, 0);
    edit_move(e, strlen("# 标题"), 1);
    d->layout = true;
    if (!paint(d)) return false;
    SDL_KeyboardEvent outline = {.key = SDLK_O, .mod = SDL_KMOD_CTRL | SDL_KMOD_SHIFT};
    key(d, outline);
    if (!paint(d) || !d->show_outline || d->results != 3 || d->selected) return false;
    SDL_Event input = {.type = SDL_EVENT_TEXT_INPUT};
    input.text.text = "目";
    if (!event(d, &input) || !paint(d) || d->results != 2) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_TAB});
    if (!d->anchors || !paint(d)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_ESCAPE});
    if (d->prompt || e->anchor || e->caret != strlen("# 标题")) return false;
    key(d, outline);
    if (!paint(d)) return false;
    SDL_Event click = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = 75;
    click.button.y = (float)(d->height - 42 - (switch_rows(d) - 2) * d->step + 4);
    if (!event(d, &click) || !paint(d) || d->prompt ||
        e->caret != (size_t)(strstr(src, "### 目标") - src))
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_3, .mod = SDL_KMOD_CTRL});
    key(d, (SDL_KeyboardEvent){.key = SDLK_F4});
    if (!paint(d) || !d->numbers || !d->gutter) return false;
    input.text.text = "f";
    if (!event(d, &input) || !paint(d) || !d->anchors || d->selected != 2) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_UP});
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    if (!paint(d) || e->caret != strlen("# 标题\n") || d->tab->mode != VIEW_PREVIEW ||
        d->view.count != 10 || d->view.lines[1].level != 2 || !d->view.lines[2].hidden ||
        d->view.lines[7].kind != XIE_BLOCK_CODE || d->view.lines[8].hidden ||
        line_font(d, &d->view.lines[1]) != d->heads[1] ||
        row_index(d, d->view.lines[2].start) != row_index(d, e->caret))
        return false;
    input.text.text = ":";
    if (!event(d, &input) || d->prompt != LINE) return false;
    input.text.text = "999999999999999999999999999999";
    if (!event(d, &input)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    if (!paint(d) || e->caret != (size_t)(strstr(src, "尾行") - src) ||
        d->tab->first != (d->count > (size_t)d->page ? d->count - d->page : 0))
        return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_L, .mod = SDL_KMOD_CTRL});
    input.text.text = "0";
    if (!event(d, &input)) return false;
    key(d, (SDL_KeyboardEvent){.key = SDLK_RETURN});
    return paint(d) && !e->caret && !e->anchor && !strcmp(e->text.data, src) &&
           e->history.count == 1 && !d->prompt;
}

static bool smoke_session(Desktop *d, const char *phase)
{
    if (!strcmp(phase, "broken"))
        return !d->session_path && d->ntabs == 1 && !d->tab->path && !d->tab->doc.text.len &&
               store_project(d);
    if (!d->session_path || !d->session_root) return false;
    if (!strcmp(phase, "write")) {
        if (d->ntabs != 1 || d->tab->path || !open_doc(d, "长文.md")) return false;
        Tab *a = d->tab;
        a->mode = VIEW_SOURCE;
        a->first = 9;
        edit_move(&a->doc, 55, 0);
        edit_move(&a->doc, 52, 1);
        if (!open_doc(d, "missing.md") || !open_doc(d, "子目录/摘录.md")) return false;
        Tab *b = d->tab;
        edit_move(&b->doc, b->doc.text.len, 0);
        if (edit_replace(&b->doc, "PRIVATE-DRAFT", 1)) return false;
        b->mode = VIEW_PREVIEW;
        if (!open_doc(d, "untitled.md") || !open_doc(d, "../outside.md") || !visit(d, a))
            return false;
        d->tree.shown = false;
        d->tree.preferred = 324;
        d->text_width = 64;
        d->numbers = d->right_tree = true;
        d->full_line = true;
        return store_project(d);
    }
    if (strcmp(phase, "read") || d->ntabs != 2 || d->tab != d->tabs[0] || d->text_width != 64 ||
        d->tree.shown || d->tree.preferred != 324 || !d->full_line || !d->numbers || !d->right_tree)
        return false;
    Tab *a = d->tabs[0], *b = d->tabs[1];
    if (!a->path || !b->path || !note_same(a->path, "长文.md") ||
        !note_same(b->path, "子目录/摘录.md") || a->mode != VIEW_SOURCE || a->first != 9 ||
        a->doc.anchor != 55 || a->doc.caret != 52 || b->mode != VIEW_PREVIEW ||
        strcmp(b->doc.text.data, "新") || b->doc.caret != strlen("新") ||
        !xie_undo_clean(&b->doc.history))
        return false;
    Session bad = {0};
    if (session_load(d->session_path, "other", &bad)) return false;
    SessionTab entry = {.path = "../outside.md"};
    bad = (Session){.tabs = &entry, .count = 1, .width = 252};
    if (session_save(d->session_path, d->session_root, &bad)) return false;
    Session check = {0};
    if (!session_load(d->session_path, d->session_root, &check)) return false;
    bool ok = check.count == 3;
    session_free(&check);
    if (!ok || edit_replace(&a->doc, "DRAFT", 333) || !open_path(d, "../second")) return false;
    if (!note_same(d->session_root, "../second") || !open_doc(d, "../second/readme.md"))
        return false;
    if (!open_path(d, ".") || d->tab != a || d->ntabs != 3 || d->tree.shown ||
        !strstr(a->doc.text.data, "DRAFT") || xie_undo_clean(&a->doc.history))
        return false;
    return !d->prompt && d->session_path && note_same(d->session_root, ".");
}

#ifdef __EMSCRIPTEN__
static void browser_ready(void *context, const char *active, bool ok)
{
    Desktop *d = context;
    if (ok) load_project(d);
    const char *notice = d->notice;
    if (!d->tab && !open_doc(d, active ? active : "/notes/welcome.md") && !open_doc(d, NULL)) {
        SDL_Log("Cannot create initial document");
        return;
    }
    if (d->tree.shown) refresh_tree(d);
    d->loading = false;
    d->storage = ok;
    if (!ok)
        d->notice = "Browser storage unavailable";
    else if (d->ephemeral)
        d->notice = "Browser session unavailable";
    else if (notice)
        d->notice = notice;
    d->repaint = true;
}

static void session_ready(void *context, bool ok)
{
    Desktop *d = context;
    d->ephemeral = !ok;
    browser_restore(browser_ready, d);
}

static void session_failed(void *context)
{
    Desktop *d = context;
    d->notice = "Cannot save browser session";
    d->repaint = true;
}

static void browser_frame(void *context)
{
    Desktop *d = context;
    if (d->loading) return;
    SDL_Event ev;
    bool redraw = d->repaint || theme_dirty;
    if (highlight_finish(&d->highlight, false)) redraw = true;
    if (diagram_finish(&d->diagrams, d->renderer, false)) d->media_ready = redraw = true;
    d->repaint = false;
    if (catalog_poll(&d->tree.files)) {
        if (!tree_build(&d->tree, d->tab->path)) d->notice = "Tree unavailable";
        redraw = redraw || d->tree.shown;
    }
    if (catalog_poll(&d->catalog)) {
        if (d->prompt == SWITCH && !finish_lookup(d)) d->notice = "Scan failed";
        redraw = true;
    }
    if (redraw && !paint(d)) SDL_Log("paint: %s", SDL_GetError());
    while (SDL_PollEvent(&ev)) {
        bool changed;
#ifdef XIE_BROWSER_IME
        if (ime_event && ev.type == ime_event) {
            SDL_Event edit = {0};
            if (ev.user.code) {
                edit.type = SDL_EVENT_TEXT_INPUT;
                edit.text.text = ev.user.data1;
            } else {
                edit.type = SDL_EVENT_TEXT_EDITING;
                edit.edit.text = ev.user.data1;
                edit.edit.start = -1;
            }
            changed = SDL_TextInputActive(d->window) && event(d, &edit);
            SDL_free(ev.user.data1);
        } else
#endif
            if (paste_event && ev.type == paste_event) {
            changed = browser_paste(d, ev.user.data1);
            free(ev.user.data1);
        } else
            changed = event(d, &ev);
        if (changed && !paint(d)) SDL_Log("paint: %s", SDL_GetError());
        if (ev.type != SDL_EVENT_MOUSE_MOTION || ev.motion.state)
            d->session_due = SDL_GetTicks() + 300;
        if (d->quit) {
            d->quit = false;
            d->notice = "Close the browser tab to exit";
            paint(d);
        }
    }
    /* Never publish a new tab name before the note transaction finishes. */
    if (d->session_due && d->storage && d->session_path && !d->saving && !d->session.busy &&
        SDL_GetTicks() >= d->session_due) {
        d->session_due = 0;
        if (store_project(d))
            browser_session_save(&d->session, d->session_path);
        else
            session_failed(d);
    }
}

#ifndef XIE_WEB_HEADLESS
static const char *browser_transfer(Desktop *d, SDL_Keycode keycode)
{
    /* execCommand from a status click or cut already has the requested text. */
    if (writing_clipboard) return writing_clipboard;
    if (d->loading || !d->tab || handling_copy) return "";
    SDL_Event copy = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = keycode, .mod = SDL_KMOD_CTRL}};
    handling_copy = true;
    if (event(d, &copy)) d->repaint = true;
    handling_copy = false;
    const char *result = writing_clipboard;
    writing_clipboard = NULL;
    return result ? result : "";
}

static const char *browser_copy(void *context)
{
    return browser_transfer(context, SDLK_C);
}
static const char *browser_cut(void *context)
{
    return browser_transfer(context, SDLK_X);
}

/* Registered after SDL's listeners. Drain the queued gesture before its
   browser activation expires. SDL dispatch remains the sole edit path. */
static bool browser_action_key(int type, const EmscriptenKeyboardEvent *k, void *context)
{
    (void)type;
    if (!(k->ctrlKey || k->metaKey) || k->altKey) return false;
#ifdef XIE_BROWSER_DOWNLOAD
    if (k->shiftKey && !strcmp(k->code, "KeyM")) {
        Desktop *d = context;
        if (!d->loading && d->tab && !k->repeat) browser_frame(context);
        return true;
    }
#endif
    bool cut = !strcmp(k->code, "KeyX");
    if (!cut && strcmp(k->code, "KeyC") && strcmp(k->code, "Insert")) return false;
    Desktop *d = context;
    if (d->loading || !d->tab || k->repeat) return true;
    browser_frame(context);
    Edit *e = active(d);
    return e->caret == e->anchor || (cut && !d->prompt && d->tab->mode == VIEW_PREVIEW);
}

static bool browser_action_click(int type, const EmscriptenMouseEvent *m, void *context)
{
    (void)type;
    Desktop *d = context;
    if (!m->button && m->targetX >= actions_left(d) && m->targetY >= d->height - 42)
        browser_frame(context);
    return false;
}
#endif
#endif

#ifndef __EMSCRIPTEN__
static bool smoke_dpi(Desktop *d)
{
    const float scales[] = {1.5f, 2.0f};
    for (size_t i = 0; i < SDL_arraysize(scales); i++) {
        float scale = scales[i];
        if (!SDL_SetRenderScale(d->renderer, scale, scale) || !layout(d) ||
            d->width != (int)(960 / scale) || d->height != (int)(680 / scale))
            return false;
        SDL_Rect area;
        input_area(d, (SDL_Rect){40, 60, 2, 20});
        if (!SDL_GetTextInputArea(d->window, &area, NULL) || area.x != 40 * scale ||
            area.y != 60 * scale || area.w != 2 * scale || area.h != 20 * scale)
            return false;
        SDL_Event motion = {.motion = {.type = SDL_EVENT_MOUSE_MOTION,
                                       .windowID = SDL_GetWindowID(d->window),
                                       .x = area.x,
                                       .y = area.y}};
        event(d, &motion);
        if (motion.motion.x != 40 || motion.motion.y != 60) return false;
    }
    SDL_Event changed = {.type = SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED};
    return event(d, &changed) && d->layout && paint(d) && d->width == 960;
}
#endif

int main(int argc, char **argv)
{
    static Desktop d;
#ifdef __EMSCRIPTEN__
    d.keep_window = true;
#endif
    d.tree.preferred = 252;
    d.text_width = 88;
    bool tabs_test = argc == 2 && !strcmp(argv[1], "--smoke-tabs");
    bool completion_test = argc == 2 && !strcmp(argv[1], "--smoke-completion");
    bool tree_test = argc == 2 && !strcmp(argv[1], "--smoke-tree");
    bool search_test = argc == 2 && !strcmp(argv[1], "--smoke-search");
    bool outline_test = argc == 2 && !strcmp(argv[1], "--smoke-outline");
    bool table_test = argc == 2 && !strcmp(argv[1], "--smoke-table");
    const char *phase =
        argc == 2 && !strncmp(argv[1], "--smoke-session-", 16) ? argv[1] + 16 : NULL;
    bool diagram_test = argc == 2 && !strcmp(argv[1], "--smoke-diagram");
    bool remote_test = argc == 3 && !strcmp(argv[1], "--smoke-remote");
    bool image_test = remote_test || (argc == 2 && !strcmp(argv[1], "--smoke-image"));
    bool formula_test = argc == 2 && !strcmp(argv[1], "--smoke-formula");
    bool watch_test = argc == 2 && !strcmp(argv[1], "--smoke-watch");
    bool vim_test = watch_test || (argc == 2 && !strcmp(argv[1], "--smoke-vim"));
    bool edit_test = argc == 2 && !strcmp(argv[1], "--smoke-edit");
#ifndef __EMSCRIPTEN__
    bool dpi_test = argc == 2 && !strcmp(argv[1], "--smoke-dpi");
    edit_test |= dpi_test;
#endif
    bool preview_test = argc == 2 && !strcmp(argv[1], "--smoke-preview");
#ifdef XIE_WEB_HEADLESS
    bool clipboard_test = argc == 2 && !strcmp(argv[1], "--smoke-clipboard");
    preview_test |= clipboard_test;
#endif
    bool emoji_test = argc == 2 && !strcmp(argv[1], "--smoke-emoji");
    bool smoke = edit_test || emoji_test || phase || preview_test || vim_test || formula_test ||
                 image_test || diagram_test || table_test || outline_test || search_test ||
                 tree_test || completion_test || tabs_test ||
                 (argc > 1 && !strcmp(argv[1], "--smoke"));
    bool shot_outline = argc >= 4 && !strcmp(argv[1], "--shot-outline");
    bool shot_table = argc >= 4 && !strcmp(argv[1], "--shot-table");
    bool shot_search = argc >= 5 && !strcmp(argv[1], "--shot-search");
    bool shot_tree = argc >= 4 && !strcmp(argv[1], "--shot-tree");
    bool shot_completion = argc >= 4 && !strcmp(argv[1], "--shot-completion");
    bool shot_graph = argc >= 4 && !strcmp(argv[1], "--shot-graph");
    bool shot_links = shot_graph || (argc >= 4 && !strcmp(argv[1], "--shot-links"));
    if (shot_table || shot_outline || shot_search || shot_tree || shot_completion || shot_links ||
        (argc >= 4 && !strcmp(argv[1], "--shot")))
        d.capture = argv[2];
    int rc = 1;
    d.ephemeral = smoke || d.capture;
    d.diagrams.synchronous = d.ephemeral;
    d.highlight.synchronous = d.ephemeral;
    if (phase) {
        d.ephemeral = false;
        d.root = ".";
        d.session_dir = "../state";
    }
#ifdef XIE_WEB_HEADLESS
    SDL_Surface *frame = NULL;
    SDL_SetMainReady();
    if (!note_make_directory("/notes") || chdir("/notes")) goto done;
    d.storage = true;
    if (!smoke || !SDL_Init(0) || !TTF_Init()) goto done;
#else
    if (!SDL_Init(SDL_INIT_VIDEO) || !TTF_Init()) goto done;
#endif
    d.temporary_settings = smoke || d.capture;
    const char *images = SDL_getenv("XIE_REMOTE_IMAGES");
    d.diagrams.auto_images = images && !strcmp(images, "auto") && !smoke;
    const char *vim_setting = SDL_getenv("XIE_VIM");
    if (vim_setting && !smoke)
        set_modal(&d, !strcmp(vim_setting, "1"));
    else
        input_preference(&d, false);
    const char *requested = SDL_getenv("XIE_THEME");
    apply_theme(theme_find(requested));
    if (!d.temporary_settings && !requested) theme_restore(restore_theme);
    d.font = open_font(&d.font_path);
    if (!d.font) goto done;
    d.styles[0] = d.font;
    for (int i = 1; i < 4; i++) {
        d.styles[i] = TTF_CopyFont(d.font);
        if (!d.styles[i]) goto done;
        TTF_SetFontStyle(d.styles[i],
                         (i & 1 ? TTF_STYLE_BOLD : 0) | (i & 2 ? TTF_STYLE_ITALIC : 0));
    }
    for (int i = 0; i < 6; i++) {
        d.heads[i] = TTF_CopyFont(d.font);
        if (!d.heads[i] || !TTF_SetFontSize(d.heads[i], (float)(24 - i))) goto done;
        TTF_SetFontStyle(d.heads[i], TTF_STYLE_BOLD);
    }
    attach_emoji(&d);
    if (emoji_test) {
        if (smoke_emoji(&d)) rc = 0;
        goto done;
    }
#ifdef XIE_WEB_HEADLESS
    frame = SDL_CreateSurface(960, 680, SDL_PIXELFORMAT_RGBA32);
    if (!frame || !(d.renderer = SDL_CreateSoftwareRenderer(frame))) goto done;
#else
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;
    if (smoke || d.capture) flags |= SDL_WINDOW_HIDDEN;
#ifndef __EMSCRIPTEN__
    else
        flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
#endif
    if (!SDL_CreateWindowAndRenderer("xie", 960, 680, flags, &d.window, &d.renderer)) goto done;
#ifndef __EMSCRIPTEN__
    if (!smoke && !d.capture && !display_scale(&d)) goto done;
#endif
#endif
    int arg = shot_search ? 4 : d.capture ? 3 : 1;
    if (arg + 1 < argc && !strcmp(argv[arg], "--root")) {
        d.root = argv[arg + 1];
        arg += 2;
    }
    const char *path = arg < argc && !smoke ? argv[arg] : NULL;
#ifdef __EMSCRIPTEN__
    d.root = "/notes";
    d.session_dir = "/tmp";
#endif
    SDL_PathInfo info;
    bool directory = path && SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
    if (directory) {
        if (!d.root) d.root = path;
        path = NULL;
    }
    if (tabs_test || completion_test || tree_test || search_test) path = "one/a.md";

#if defined(__EMSCRIPTEN__) && !defined(XIE_WEB_HEADLESS)
    SDL_SetWindowMinimumSize(d.window, 360, 200);
    SDL_StartTextInput(d.window);
    d.loading = true;
    d.session = (BrowserSession){.owner = &d, .ready = session_ready, .failed = session_failed};
    paste_event = SDL_RegisterEvents(1);
    if (paste_event) sapp_js_add_clipboard_listener();
#ifdef XIE_BROWSER_IME
    ime_event = SDL_RegisterEvents(1);
    if (!ime_event || !browser_ime_start(browser_composition)) SDL_Log("Browser IME unavailable");
#endif
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, &d, false, browser_action_key);
    emscripten_set_mousedown_callback("#canvas", &d, false, browser_action_click);
    browser_session_restore(&d.session, d.session_dir, d.root);
    emscripten_set_main_loop_arg(browser_frame, &d, 0, 1);
#endif
    if (!path && d.root && arg + 1 >= argc && !d.ephemeral) {
        d.tree.shown = true;
        load_project(&d);
    }
    if (!d.tab && !open_doc(&d, path)) goto done;
    for (int i = arg + 1; !smoke && i < argc; i++)
        if (!open_doc(&d, argv[i])) goto done;
    if (d.window) {
        SDL_SetWindowMinimumSize(d.window, 360, 200);
        SDL_StartTextInput(d.window);
    }
    if (shot_table) {
        d.tab->mode = VIEW_PREVIEW;
        if (!layout(&d) || !open_table(&d)) goto done;
    }
    if (shot_outline) {
        d.numbers = true;
        d.tab->mode = VIEW_PREVIEW;
        ask_mode(&d, SWITCH, 4);
    }
    if (shot_search) {
        ask_mode(&d, SWITCH, 3);
        if (d.prompt != SWITCH || edit_replace(&d.filename, argv[3], 0) || !finish_search(&d))
            goto done;
    }
    if (d.tree.shown || (directory && !d.session_root) || shot_tree) {
        d.tree.shown = true;
        refresh_tree(&d);
        focus_tree(&d, !d.tab->path || shot_tree);
        if (shot_tree) {
            if (!d.tree.files.worker) goto done;
            SDL_WaitThread(d.tree.files.worker, NULL);
            d.tree.files.worker = NULL;
            if (!tree_build(&d.tree, d.tab->path)) goto done;
        }
    }
    if (shot_completion) {
        edit_move(&d.tab->doc, d.tab->doc.text.len, 0);
        d.completion.refresh = true;
        d.follow = true;
        if (!paint(&d) || !d.catalog.worker) goto done;
        SDL_WaitThread(d.catalog.worker, NULL);
        d.catalog.worker = NULL;
    }
    if (shot_links) {
        ask_mode(&d, SWITCH, 2);
        d.graph = shot_graph;
        if (!d.catalog.worker) goto done;
        SDL_WaitThread(d.catalog.worker, NULL);
        d.catalog.worker = NULL;
        if (d.catalog.status) goto done;
    }
    if (!paint(&d)) goto done;
    if (d.capture) d.quit = true;
    if (phase) {
        if (!smoke_session(&d, phase)) goto done;
        d.quit = true;
#ifndef __EMSCRIPTEN__
    } else if (dpi_test) {
        if (!smoke_dpi(&d)) goto done;
        d.quit = true;
    } else if (watch_test) {
        if (!smoke_watch(&d) || !smoke_watch_links(&d)) goto done;
        d.quit = true;
#endif
#ifdef XIE_WEB_HEADLESS
    } else if (clipboard_test) {
        if (!smoke_clipboard(&d)) goto done;
        d.quit = true;
#endif
    } else if (edit_test) {
        if (!smoke_edit(&d)) goto done;
        d.quit = true;
    } else if (preview_test) {
        if (!smoke_preview(&d)) goto done;
        d.quit = true;
    } else if (vim_test) {
        if (!smoke_vim(&d)) goto done;
        d.quit = true;
    } else if (formula_test) {
#ifdef XIE_RATEX
        if (!smoke_formula(&d)) goto done;
        d.quit = true;
#else
        goto done;
#endif
    } else if (image_test) {
        if (remote_test ? !smoke_remote(&d, (unsigned)strtoul(argv[2], NULL, 10))
                        : !smoke_image(&d))
            goto done;
        d.quit = true;
    } else if (diagram_test) {
#ifdef XIE_MERMAN
        Edit *doc = &d.tab->doc;
        const char *input = "```MeRmAiD title=demo\nflowchart TD\nA[开始] --> B[结束]\n```\nafter";
        if (edit_replace(doc, input, 1) || !layout(&d) || d.count < 3 || !d.rows[0].diagram ||
            !d.rows[0].diagram->texture || d.rows[1].part != 1 || d.rows[d.count - 1].diagram ||
            d.rows[d.count - 1].start != strlen(input) - 5)
            goto done;
        Diagram *pic = d.rows[0].diagram;
        if (!layout(&d) || d.rows[0].diagram != pic) goto done;
        edit_move(doc, 15, 0);
        if (!layout(&d) || d.rows[0].diagram || !d.rows[0].line->expanded) goto done;
        d.tab->mode = VIEW_PREVIEW;
        if (!layout(&d) || !d.rows[0].diagram || !paint(&d)) goto done;
        d.tab->mode = VIEW_SOURCE;
        if (!layout(&d) || d.rows[0].diagram || d.diagrams.head) goto done;
        doc->anchor = 0;
        doc->caret = doc->text.len;
        if (edit_replace(doc, "```mermaid\nunknown diagram\n```", 2)) goto done;
        d.tab->mode = VIEW_PREVIEW;
        if (!layout(&d) || !d.diagram_error || d.rows[0].diagram || d.count < 3 ||
            d.rows[0].line->length != strlen("```mermaid") ||
            d.rows[1].line->length != strlen("unknown diagram"))
            goto done;
#ifndef __EMSCRIPTEN__
        if (!smoke_chart_gallery(&d)) goto done;
#endif
        d.quit = true;
#else
        goto done;
#endif
    } else if (table_test) {
        if (!smoke_table(&d)) goto done;
        d.quit = true;
    } else if (outline_test) {
        if (!smoke_outline(&d)) goto done;
        d.quit = true;
    } else if (search_test) {
        if (!smoke_search(&d)) goto done;
        d.quit = true;
    } else if (tree_test) {
        if (!smoke_tree(&d)) goto done;
        d.quit = true;
    } else if (completion_test) {
        if (!smoke_completion(&d)) goto done;
        d.quit = true;
    } else if (tabs_test) {
        if (!smoke_tabs(&d)) goto done;
        d.quit = true;
    } else if (smoke) {
        SDL_Event input = {.type = SDL_EVENT_TEXT_INPUT};
        input.text.text = "# 中文\n第二段";
        event(&d, &input);
        if (!paint(&d) || d.count != 2 || strcmp(d.tab->doc.text.data, input.text.text)) goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_3, .mod = SDL_KMOD_CTRL});
        if (!paint(&d) || d.tab->mode != VIEW_PREVIEW || d.view.lines[0].length != 6) goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_U, .mod = SDL_KMOD_CTRL});
        key(&d, (SDL_KeyboardEvent){.key = SDLK_BACKSPACE, .mod = SDL_KMOD_CTRL});
        key(&d, (SDL_KeyboardEvent){.key = SDLK_HOME, .mod = SDL_KMOD_CTRL});
        key(&d, (SDL_KeyboardEvent){.key = SDLK_K, .mod = SDL_KMOD_CTRL});
        key(&d, (SDL_KeyboardEvent){.key = SDLK_DELETE, .mod = SDL_KMOD_CTRL});
        key(&d, (SDL_KeyboardEvent){.key = SDLK_END, .mod = SDL_KMOD_CTRL});
        if (!paint(&d) || strcmp(d.tab->doc.text.data, input.text.text)) goto done;
        event(&d, &input);
        key(&d, (SDL_KeyboardEvent){.key = SDLK_DELETE});
        key(&d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
        if (strcmp(d.tab->doc.text.data, input.text.text) || d.tab->doc.history.cursor != 1)
            goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_2, .mod = SDL_KMOD_CTRL});
        if (!paint(&d) || d.view.lines[0].length != 8) goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_1, .mod = SDL_KMOD_CTRL});
        if (!paint(&d) || !d.view.lines[1].expanded || d.view.lines[0].expanded) goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
        if (!paint(&d) || d.tab->doc.text.len || !xie_undo_clean(&d.tab->doc.history)) goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_Y, .mod = SDL_KMOD_CTRL});
        if (!paint(&d) || !smoke_file(&d)) goto done;
        if (!open_doc(&d, NULL)) goto done;
        input.text.text = "- root\n  - child\n    - [ ] 中文\n- end";
        event(&d, &input);
        if (!paint(&d) || d.count != 4 || d.view.lines[2].marker != MARK_TASK ||
            inset(&d, d.view.lines + 2) != 54)
            goto done;
        SDL_Event nested = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
        nested.button.button = SDL_BUTTON_LEFT;
        nested.button.x = (float)d.margin + 32;
        nested.button.y = (float)(body_top(&d) + 2 * d.step + 4);
        event(&d, &nested);
        if (!paint(&d) || !strstr(d.tab->doc.text.data, "    - [x] 中文")) goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
        if (strcmp(d.tab->doc.text.data, input.text.text)) goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_A, .mod = SDL_KMOD_CTRL});
        input.text.text =
            "001. root\n  12) [ ] 中文中文中文中文中文中文中文中文中文中文中文中文"
            "中文中文中文中文中文中文中文中文中文中文中文中文中文中文中文中文中文中文中文中文"
            " wrap this item across multiple lines even with a narrow font.\nend";
        event(&d, &input);
        if (!paint(&d) || d.count < 4 || d.view.lines[1].marker != MARK_TASK ||
            d.rows[2].line != d.view.lines + 1 || d.rows[2].hanging != width(&d, "12) [ ] ", 8))
            goto done;
        size_t box = d.view.lines[1].base + 4;
        int box_x = xpos(&d, d.rows[1], box);
        if (hit_cell(&d, 1, box_x, true) != box || hit_cell(&d, 1, box_x - 1, true) == box ||
            hit_cell(&d, 2, box_x, true) != SIZE_MAX)
            goto done;
        nested.button.x = (float)box_x + 1;
        nested.button.y = (float)(body_top(&d) + d.step + 4);
        event(&d, &nested);
        if (!paint(&d) || !strstr(d.tab->doc.text.data, "  12) [x] 中文")) goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
        if (strcmp(d.tab->doc.text.data, input.text.text)) goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_A, .mod = SDL_KMOD_CTRL});
        input.text.text = "- [ ] **task**\n- other";
        event(&d, &input);
        if (!paint(&d) || d.count != 2 || d.view.lines[0].marker != MARK_TASK) goto done;
        SDL_Event click = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
        click.button.button = SDL_BUTTON_LEFT;
        click.button.x = (float)d.margin + 8;
        click.button.y = (float)body_top(&d) + 4;
        event(&d, &click);
        if (!paint(&d) || strcmp(d.tab->doc.text.data, "- [x] **task**\n- other") ||
            d.view.lines[0].marker != MARK_DONE || d.tab->doc.caret != d.tab->doc.text.len)
            goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_Z, .mod = SDL_KMOD_CTRL});
        if (strcmp(d.tab->doc.text.data, input.text.text) || !paint(&d)) goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_A, .mod = SDL_KMOD_CTRL});
        key(&d, (SDL_KeyboardEvent){.key = SDLK_TAB});
        if (!paint(&d) || strcmp(d.tab->doc.text.data, "    - [ ] **task**\n    - other"))
            goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_3, .mod = SDL_KMOD_CTRL});
        key(&d, (SDL_KeyboardEvent){.key = SDLK_TAB, .mod = SDL_KMOD_SHIFT});
        if (!paint(&d) || d.tab->doc.text.data[0] != ' ') goto done;
        key(&d, (SDL_KeyboardEvent){.key = SDLK_1, .mod = SDL_KMOD_CTRL});
        key(&d, (SDL_KeyboardEvent){.key = SDLK_TAB, .mod = SDL_KMOD_SHIFT});
        if (!paint(&d) || strcmp(d.tab->doc.text.data, input.text.text)) goto done;
        d.quit = true;
    }
    while (!d.quit) {
        SDL_Event ev;
#ifndef __EMSCRIPTEN__
        if ((d.rewatch || d.watching_links != links_visible(&d)) && !reset_watch(&d))
            SDL_Log("File watch unavailable");
        if (catalog_poll(&d.refreshed)) {
            if (!publish_links(&d) || !paint(&d)) goto done;
            continue;
        }
        refresh_links(&d);
        if (d.update.files.worker && !d.tree.files.worker && catalog_poll(&d.update.files)) {
            if (tree_build(&d.update, d.tab->path))
                tree_replace(&d.tree, &d.update);
            else
                tree_free(&d.update);
            if (!paint(&d)) goto done;
            continue;
        }
        bool updating = d.update.files.worker != NULL || d.refreshed.worker != NULL;
#else
        bool updating = false;
#endif
        if (updating || d.catalog.worker || d.tree.files.worker || d.diagrams.active ||
            d.highlight.active) {
            if (highlight_finish(&d.highlight, false)) {
                if (!paint(&d)) goto done;
                continue;
            }
            if (diagram_finish(&d.diagrams, d.renderer, false)) {
                d.media_ready = true;
                if (!paint(&d)) goto done;
                continue;
            }
            if (catalog_poll(&d.tree.files)) {
                if (!tree_build(&d.tree, d.tab->path)) d.notice = "Tree unavailable";
                if (d.tree.shown && !paint(&d)) goto done;
                continue;
            }
            if (catalog_poll(&d.catalog)) {
                if (d.completion.active && !paint(&d)) goto done;
                if (d.prompt == SWITCH) {
                    if (d.catalog.status) d.notice = "Partial scan";
                    if (!finish_lookup(&d)) goto done;
                    if (!paint(&d)) goto done;
                }
                continue;
            }
            if (!SDL_WaitEventTimeout(&ev, 40)) continue;
        } else if (!SDL_WaitEvent(&ev))
            goto done;
#ifndef __EMSCRIPTEN__
        if (ev.type == d.disk_event) {
            if (disk_update(&d) && !paint(&d)) goto done;
            continue;
        }
#endif
        if (event(&d, &ev) && !d.quit && !paint(&d)) goto done;
    }
    if (!phase && !store_project(&d)) SDL_Log("Cannot save session");
    rc = 0;
done:
#ifndef __EMSCRIPTEN__
    watch_stop(d.watch);
    catalog_free(&d.refreshed);
    tree_free(&d.update);
#endif
    if (rc) SDL_Log("xie: %s", SDL_GetError());
    SDL_free(d.composition);
    SDL_free(d.private_clipboard);
    catalog_free(&d.catalog);
    tree_free(&d.tree);
    free(d.folder);
    free(d.session_root);
    free(d.session_path);
    completion_clear(&d.completion);
    reader_outline_free(&d.outline);
    free(d.headings);
    free(d.pending_path);
    SDL_free(d.fragment);
    free(d.choices);
    for (size_t i = 0; i < d.ntabs; i++) free_tab(d.tabs[i]);
    free(d.tabs);
    free(d.trail);
    free(d.rows);
    free(d.formulas);
    grid_free(&d.grid);
    diagram_sweep(&d.diagrams, true);
    highlight_free(&d.highlight);
    vim_free(&d.vim);
    view_free(&d.view);
    grid_free(&d.draft_grid);
    cell_free(&d.cell);

    free(d.picker_rows);
    xie_buf_free(&d.panel_query);
    SDL_free(d.panel_ime);
    free(d.matches);
    edit_free(&d.filename);
    for (int i = 1; i < 4; i++)
        if (d.styles[i]) TTF_CloseFont(d.styles[i]);
    for (int i = 0; i < 6; i++)
        if (d.heads[i]) TTF_CloseFont(d.heads[i]);
    if (d.font) TTF_CloseFont(d.font);
    for (int i = 5; i >= 0; i--)
        if (d.emoji[i]) TTF_CloseFont(d.emoji[i]);
    if (d.renderer) SDL_DestroyRenderer(d.renderer);
#ifdef XIE_WEB_HEADLESS
    SDL_DestroySurface(frame);
#endif
    if (d.window) SDL_DestroyWindow(d.window);
    TTF_Quit();
    SDL_Quit();
    return rc;
}
