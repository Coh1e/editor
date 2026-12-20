#include "page.h"
#include "app/picture.h"
#include "app/reader_cli.h"
#include "project.h"
#include "scan.h"
#include "reload.h"
#include "tabs.h"
#include "terminal.h"
#ifdef XIE_RELEASE_VERSION
#include "update.h"
#include "platform/http.h"
static UpdateCheck updates;
#endif
#include "platform/notes.h"
#include "core/vim.h"
#include <stdlib.h>
#include <string.h>

#ifdef XIE_TUI_TIMING
#include "tui_timing.h"
#endif

enum { BODY, FIND, NAME, EX, CONFLICT, LEAVE, OPEN, LINE, PICK, TABLE_VIEW, SETTINGS, CELL };

typedef struct {
    Project original;
    size_t first;
    int theme, display, row, auto_images, math_mode, compact;
} Settings;

enum { KEEP, CLOSE, CLOSE_OTHER, EXIT_ALL, RETURN_PREVIEW };

typedef struct {
    Edit field;
    Tabs tabs;
    Buffer *original;
    size_t review, reopen_tab_row; /* One-based, zero outside a picker close. */
    Vim vim;
    Page page;
    TableViewer table;
    TableEdit cell;
    Page cell_page;
    Reading reading;
    char *copied;
    Picker picker;
    Scans scans;
    Reload reload;
    StorageConflict conflict;
    int force_reload, suggest, initial_directory;
    Project project;
    Settings settings;
    Sidebar sidebar;
    int tree_focus;
    Drag drag;
    int rebuild, modal, prompt, quit, pending;
    const char *notice;
} Editor;

static void settings_status(Editor *d, char *status, size_t size)
{
    Project *p = &d->project;
    Settings *s = &d->settings;
    if (!s->display) {
        snprintf(status, size, " Theme < %s >  Arrows change  Tab Display  Enter apply  Esc cancel",
                 term_theme_name(d->page.theme.index));
        return;
    }
    const char *labels[] = {"Line numbers",  "Text width", "File tree",     "Tree side",
                            "Tree width",    "Tables",     "Math",          "Search preview",
                            "Remote images", "Mermaid",    "Diagram layout"};
    char value[32];
    switch (s->row) {
    case 0:
        strcpy(value, p->numbers ? "on" : "off");
        break;
    case 1:
        if (p->width)
            snprintf(value, sizeof value, "%d", p->width);
        else
            strcpy(value, "auto");
        break;
    case 2:
        strcpy(value, p->tree ? "on" : "off");
        break;
    case 3:
        strcpy(value, p->right ? "right" : "left");
        break;
    case 5:
        strcpy(value, s->compact ? "compact" : "wrap");
        break;
    case 6:
        strcpy(value, term_math_name(s->math_mode));
        break;
    case 7:
        strcpy(value, p->full_line ? "full line" : "snippet");
        break;
    case 8:
        strcpy(value, s->auto_images ? "auto" : "on demand");
        break;
    case 10:
        strcpy(value, term_layout_name(p->mermaid_layout));
        break;
    case 9:
        strcpy(value, term_mermaid_name(p->mermaid_mode));
        break;
    default:
        snprintf(value, sizeof value, "%d", p->tree_width ? p->tree_width : 24);
        break;
    }
    snprintf(status, size, " %s < %s >  j/k row  h/l change  Tab Theme  Enter apply  Esc cancel",
             labels[s->row], value);
}

static void settings_key(Editor *d, Key k)
{
    Settings *s = &d->settings;
    Project *p = &d->project;
    TermTheme *theme = &d->page.theme;
    if (k.paste) return;
    int c = k.code == KEY_TEXT ? (unsigned char)k.text[0] : k.code;
    if (c == 27 || c == 3 || c == 'q' || c == 'c') {
        *p = s->original;
        d->page.first = d->tabs.active->first = s->first;
        term_theme_set(theme, s->theme);
        d->prompt = BODY;
    } else if (c == 13 || c == 10) {
        if (s->auto_images != d->page.charts.auto_images) {
            d->page.charts.auto_images = s->auto_images;
            d->rebuild = 1;
        }
        if (s->compact != d->page.compact_tables) {
            d->page.compact_tables = s->compact;
            d->rebuild = 1;
        }
        if (s->math_mode != d->page.charts.math_mode) {
            d->page.charts.math_mode = s->math_mode;
            d->rebuild = 1;
        }
        if (p->mermaid_mode != d->page.charts.mermaid_mode ||
            p->mermaid_layout != d->page.charts.mermaid_layout) {
            d->page.charts.mermaid_layout = p->mermaid_layout;
            d->page.charts.mermaid_mode = p->mermaid_mode;
            d->rebuild = 1;
        }
        p->compact = s->compact;
        p->math_mode = s->math_mode;
        p->theme = theme->index;
        if (!term_preferences_save(&s->original, p))
            d->notice = "Settings active but could not save defaults";
        d->prompt = BODY;
    } else if (c == 9)
        s->display = !s->display;
    else {
        int dy = c == KEY_UP || c == 'k'     ? -1
                 : c == KEY_DOWN || c == 'j' ? 1
                 : c == KEY_MOUSE && k.wheel ? (k.wheel > 0 ? 1 : -1)
                                             : 0;
        int dx = c == KEY_LEFT || c == 'h' ? -1 : c == KEY_RIGHT || c == 'l' || c == ' ' ? 1 : 0;
        if (!s->display)
            term_theme_set(theme, theme->index + dy + dx);
        else if (dy)
            s->row = (s->row + dy + 11) % 11;
        else if (dx)
            switch (s->row) {
            case 0:
                p->numbers = !p->numbers;
                break;
            case 1: {
                int w = p->width + dx * (k.shift ? 10 : 1);
                p->width = w < 0 ? 0 : w > 10000 ? 10000 : w;
                break;
            }
            case 2:
                p->tree = !p->tree;
                break;
            case 3:
                p->right = !p->right;
                break;
            case 5:
                s->compact = !s->compact;
                break;
            case 6:
                s->math_mode = (s->math_mode + dx + MATH_MODES) % MATH_MODES;
                break;
            case 7:
                p->full_line = !p->full_line;
                break;
            case 8:
                s->auto_images = !s->auto_images;
                break;
            case 10:
                p->mermaid_layout = (p->mermaid_layout + dx + LAYOUT_COUNT) % LAYOUT_COUNT;
                break;
            case 9:
                p->mermaid_mode = (p->mermaid_mode + dx + MERMAID_MODES) % MERMAID_MODES;
                break;
            case 4: {
                int w = (p->tree_width ? p->tree_width : 24) + dx * 2;
                if (w >= 12 && w <= 120) p->tree_width = w;
                break;
            }
            }
    }
}

static void reset_input(Editor *d)
{
    d->drag = (Drag){0};
    scan_dismiss(&d->scans, &d->picker);
    d->sidebar.revision = SIZE_MAX;
    d->suggest = 0;
    d->reading = (Reading){0};
    vim_reset(&d->vim);
    d->rebuild = 1;
    d->page.first = d->tabs.active->first;
}

static int needs_save(Buffer *b)
{
    return b->file.external || !xie_undo_clean(&b->doc.history);
}

static int draw(Editor *d)
{
    int cols, rows;
    if (!term_size(&cols, &rows, &d->page.charts.cell_width, &d->page.charts.cell_height)) return 0;
    if (rows < 2 || cols < 2) return 2;
    if (d->prompt == CELL)
        return cell_draw(&d->cell, &d->cell_page, cols, rows, d->notice) &&
               term_write(d->cell_page.output.data, d->cell_page.output.len);
    if (d->prompt == TABLE_VIEW)
        return page_table_draw(&d->page, &d->table, cols, rows) &&
               term_write(d->page.output.data, d->page.output.len);
    if (d->prompt == PICK)
        return page_picker(&d->page, &d->picker, d->field.text.data, d->notice, cols, rows) &&
               term_write(d->page.output.data, d->page.output.len);
    size_t cursor = d->modal           ? vim_cursor(&d->vim, &d->tabs.active->doc)
                    : d->reading.lines ? d->reading.cursor
                                       : d->tabs.active->doc.caret;
    Page *p = &d->page;
    int width = d->project.tree_width ? d->project.tree_width : 24;
    if (width > cols / 2) width = cols / 2;
    if (!d->project.tree || cols < 24 || rows < 3) {
        width = 0;
        d->tree_focus = 0;
    }
    p->top = d->tabs.count > 1 && cols >= 24 && rows >= 4;
    rows -= p->top;
    p->side = width;
    p->offset = d->project.right ? 0 : width;
    if (!page_buffer_layout(p, &d->tabs, cursor, cols - width, rows, d->project.width,
                            d->project.numbers, d->rebuild))
        return 0;
    if (d->suggest && !d->prompt) {
        int code = p->view.lines[p->rows[p->cursor].line].kind == XIE_BLOCK_CODE;
        if (!scan_complete(&d->scans, &d->picker, &d->tabs, code))
            d->notice = "Completion unavailable";
        d->suggest = 0;
    }
    d->rebuild = 0;
    d->tabs.active->first = p->first;
    const char *modes[] = {"Hybrid", "Source", "Preview"};
    const char *vim[] = {"NORMAL", "INSERT", "VISUAL", "V-LINE"};
    const char *prompts[] = {"",
                             "Find: ",
                             "Save as: ",
                             ":",
                             "Disk changed: [o]verwrite  [r]eload  Esc cancel",
                             "Unsaved: [s]ave  [d]iscard  Esc cancel",
                             "Open: ",
                             "Line: "};
    const char *field = d->prompt == FIND || d->prompt == EX || d->prompt == NAME ||
                                d->prompt == OPEN || d->prompt == LINE
                            ? d->field.text.data
                            : "";
    const char *path =
        d->tabs.active->file.path ? d->tabs.active->file.path : buffer_name(d->tabs.active);
    const char *message = d->notice;
    int remote = p->view.lines[p->rows[p->cursor].line].remote;
    if (!message && remote && !p->rows[p->cursor].chart && d->tabs.active->mode == VIEW_PREVIEW)
        message = remote == 2 ? "Loading image" : "Enter Load remote image";
    if (!message && d->tabs.active->file.external) message = "Disk changed";
    Chart *picture = p->rows[p->cursor].chart;
    if (!message && picture && picture->image)
        message = d->tabs.active->mode == VIEW_PREVIEW ? "F8 Original  Enter View" : "F8 Original";
    if (!message && d->picker.kind == WIKI) {
        if (d->picker.loading)
            message = "Scanning links";
        else if (d->picker.completion.count)
            message = "Tab accept  Esc cancel";
    }
    if (!message && d->tabs.active->mode == VIEW_PREVIEW) {
        TableViewer visible;
        if (page_table_open(p, &visible) && visible.table) {
            const TuiTable *t = &p->tables[visible.table - 1];
            if (t->natural_width > p->available) message = "Enter Full table";
        }
    }
    int limited =
        d->tabs.active->file.path && !d->reload.worker && changes_partial(d->reload.changes);
    const char *hint =
        message ? message
        : d->tabs.active->preview_edit && !d->modal
            ? (limited ? "Esc Commands  F5 Check disk  ^S Save" : "Esc Commands  ^S Save  F2 View")
        : limited ? "F5 Check disk  ^S Save  ^Q Quit"
                  : "^S Save  ^F Find  F2 View  ^Q Quit";
    size_t size = strlen(path) + strlen(field) + strlen(hint) + 192;
    char *status = malloc(size);
    if (!status) return 0;
    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;
    size_t index = tabs_index(&d->tabs) + 1;
    char progress[8] = "";
    if (d->tabs.active->mode == VIEW_PREVIEW)
        snprintf(progress, sizeof progress, " %u%%", view_progress(p->count, p->cursor));
    if (d->prompt == LEAVE || d->prompt == CONFLICT)
        snprintf(status, size, " [%zu/%zu] %s %s", index, d->tabs.count, prompts[d->prompt], name);
    else if (d->tree_focus && !d->prompt)
        snprintf(status, size, " Files  %s",
                 message ? message
                         : "Enter Open  / Search  t New tab  F1 Edit  r Side  +/- Width  ^E Hide");
    else if (d->prompt == SETTINGS)
        settings_status(d, status, size);
    else if (d->prompt)
        snprintf(status, size, " %s%s", prompts[d->prompt], field);
    else if (d->notice && (p->image_error || p->chart_error || p->math_error))
        snprintf(status, size, " [%s]  %s  %s", d->notice, modes[d->tabs.active->mode], name);
    else
        snprintf(status, size, " [%zu/%zu] %s%s%s %s L%zu%s  %s  %s", index, d->tabs.count,
                 d->tabs.active->file.external ? "!" : "",
                 xie_undo_clean(&d->tabs.active->doc.history) ? "" : "*",
                 modes[d->tabs.active->mode],
                 d->modal           ? vim[d->vim.mode]
                 : d->reading.lines ? "LINES"
                                    : "",
                 p->view.lines[p->rows[p->cursor].line].number, progress, message ? hint : name,
                 message ? name : hint);
    p->charts.overlay = d->picker.completion.count != 0;
    Buffer *active = d->tabs.active;
    int ok =
        page_render_find(p, &active->doc, status, cols,
                         active->show_matches ? active->query : NULL) &&
        page_tabs(p, &d->tabs, cols) && page_suggest(p, &d->picker.completion, cols - width) &&
        page_tree(p, &d->sidebar, width, d->project.right, d->tree_focus && !d->prompt, cols) &&
        term_write(p->output.data, p->output.len);
    free(status);
    return ok;
}

static void cancel(Editor *d);
static void browse(Editor *d, int kind);

static void ask(Editor *d, int kind)
{
    if (kind == NAME || kind == EX || kind == FIND || kind == OPEN || kind == LINE) {
        edit_free(&d->field);
        if (edit_init(&d->field, "", 0)) {
            cancel(d);
            d->notice = "Out of memory";
            return;
        }
    }
    d->prompt = kind;
    xie_undo_break(&d->tabs.active->doc.history);
}

static void cancel(Editor *d)
{
    storage_cancel(&d->conflict);
    d->reopen_tab_row = 0;
    if (d->pending == EXIT_ALL || d->pending == CLOSE_OTHER) {
        d->tabs.active = d->original;
        reset_input(d);
    }
    d->pending = KEEP;
    d->prompt = BODY;
}

static void approved(Editor *d)
{
    d->prompt = BODY;
    if (d->pending == RETURN_PREVIEW) {
        buffer_return(d->tabs.active, 0);
        reset_input(d);
    } else if (d->pending == EXIT_ALL) {
        while (d->review < d->tabs.count) {
            Buffer *b = d->tabs.items[d->review++];
            if (!needs_save(b)) continue;
            d->tabs.active = b;
            reset_input(d);
            ask(d, LEAVE);
            return;
        }
        /* The last reviewed draft need not be the tab where Ctrl+Q began. */
        d->tabs.active = d->original;
        d->quit = 1;
    } else if (d->pending == CLOSE || d->pending == CLOSE_OTHER) {
        tabs_close(&d->tabs);
        size_t row = d->reopen_tab_row;
        d->reopen_tab_row = 0;
        if (!d->tabs.count)
            d->quit = 1;
        else {
            reset_input(d);
            if (row) {
                browse(d, OPEN_TABS);
                if (d->prompt == PICK && d->picker.visible) {
                    d->picker.tab_commands = 1;
                    d->picker.selected = row <= d->picker.visible ? row - 1 : d->picker.visible - 1;
                }
            }
        }
    }
    d->pending = KEEP;
}

static void open_tab(Editor *d, const char *path)
{
    char *resolved = tabs_path(&d->tabs, path);
    if (resolved && note_directory(resolved)) {
        if (d->tabs.root && note_same(d->tabs.root, resolved))
            browse(d, FILES);
        else if (!project_save(&d->project, &d->tabs))
            d->notice = "Could not save session";
        else if (tabs_set_root(&d->tabs, resolved)) {
            /* An explicit-file launch keeps the same temporary display
               settings when the user browses into another directory. */
            int restored = d->project.transient ? 0 : project_restore(&d->project, &d->tabs);
            reset_input(d);
            if (restored < 0) d->notice = "Session unavailable";
            browse(d, FILES);
        } else
            d->notice = "Cannot open directory";
    } else if ((path && !resolved) ||
               !tabs_open(&d->tabs, resolved, path ? d->tabs.active->mode : VIEW_HYBRID)) {
        d->notice = "Open failed";
    } else
        reset_input(d);
    free(resolved);
}

static void cycle(Editor *d, int next)
{
    Tabs *t = &d->tabs;
    size_t i = (tabs_index(t) + (next ? 1 : t->count - 1)) % t->count;
    if (tabs_visit(t, t->items[i])) reset_input(d);
}

static void follow_at(Editor *d, size_t row, size_t pos)
{
    const ViewLine *line = &d->page.view.lines[d->page.rows[row].line];
    Buffer *b = d->tabs.active;
    int image = picture_original(line, b->doc.text.data, b->file.path, note_launch);
    if (image) {
        d->notice = image > 0 ? "Opened original" : "Cannot open image";
        return;
    }
    WikiLookup lookup = {0};
    d->notice = tabs_follow(&d->tabs, line, pos, &lookup);
    reset_input(d);
    if (!lookup.path) return;
    edit_free(&d->field);
    if (edit_init(&d->field, "", 0)) {
        free(lookup.path);
        free(lookup.anchor);
        d->notice = "Out of memory";
    } else if (scan_targets(&d->scans, &d->picker, &d->tabs, lookup))
        d->prompt = PICK;
    else {
        picker_free(&d->picker);
        d->notice = "Cannot resolve link";
    }
}

static void follow(Editor *d)
{
    size_t pos = d->modal           ? vim_cursor(&d->vim, &d->tabs.active->doc)
                 : d->reading.lines ? d->reading.cursor
                                    : d->tabs.active->doc.caret;
    follow_at(d, d->page.cursor, pos);
}

static void save(Editor *d, int overwrite)
{
    if (!d->tabs.active->file.path) {
        ask(d, NAME);
        return;
    }
    Buffer *b = d->tabs.active;
    int result = overwrite ? storage_confirm(&b->file, &b->doc, &d->conflict)
                           : storage_save(&b->file, &b->doc, &d->conflict);
    if (result < 0) {
        b->file.external = 1;
        if (overwrite) {
            cancel(d);
            d->notice = "Changed again: save cancelled";
        } else
            ask(d, CONFLICT);
        return;
    }
    if (result) {
        d->tabs.revision++;
        if (d->tabs.active->preview_edit) buffer_checkpoint(d->tabs.active);
    }
    d->prompt = BODY;
    d->notice = result ? "Saved" : "Save failed";
    if (result)
        approved(d);
    else
        cancel(d);
}

static void find(Editor *d, int reverse)
{
    d->tabs.active->show_matches = 1;
    if (!d->tabs.active->query || !edit_find(&d->tabs.active->doc, d->tabs.active->query, reverse))
        d->notice = "No match";
    else if (d->modal)
        vim_reset(&d->vim);
    else
        d->reading = (Reading){0};
}

static void prompt_key(Editor *d, Key k)
{
    int ch = k.code == KEY_TEXT ? k.text[0] : 0;
    if (k.code == 27 || k.code == 3) {
        cancel(d);
    } else if (d->prompt == CONFLICT) {
        if (ch == 'o') save(d, 1);
        if (ch == 'r') {
            storage_cancel(&d->conflict);
            if (storage_reload(&d->tabs.active->file, &d->tabs.active->doc)) {
                d->tabs.revision++;
                if (d->tabs.active->preview_edit) buffer_checkpoint(d->tabs.active);
                reset_input(d);
                approved(d);
            } else {
                cancel(d);
                d->notice = "Reload failed";
            }
        }
    } else if (d->prompt == LEAVE) {
        if (ch == 'd') approved(d);
        if (ch == 's') save(d, 0);
    } else if (k.code == KEY_TEXT) {
        if (edit_replace(&d->field, k.text, term_ticks())) d->notice = "Invalid input";
    } else if (k.code == 8)
        edit_erase(&d->field, 0, term_ticks());
    else if (k.code == 13 || k.code == 10) {
        const char *text = d->field.text.data;
        int kind = d->prompt;
        int reading_edit = kind == EX && !d->modal && d->tabs.active->preview_edit;
        if (reading_edit && text[0] == ':') text++;
        d->prompt = BODY;
        if (kind == FIND) {
            if (*text) {
                char *query = note_join("", 0, text);
                if (!query) {
                    d->notice = "Out of memory";
                    return;
                }
                free(d->tabs.active->query);
                d->tabs.active->query = query;
            }
            find(d, k.shift);
        } else if (kind == LINE) {
            size_t target = view_line_target(&d->page.view, &d->tabs.active->doc, text);
            if (target == SIZE_MAX)
                d->notice = "Invalid line";
            else {
                d->reading = (Reading){0};
                if (!tabs_jump(&d->tabs, target))
                    d->notice = "Out of memory";
                else
                    d->page.center_match = 1;
                vim_reset(&d->vim);
            }
        } else if (kind == OPEN) {
            open_tab(d, text);
        } else if (kind == NAME || !strncmp(text, "w ", 2) || !strncmp(text, "wq ", 3)) {
            const char *path = text;
            if (kind != NAME) {
                int close = text[1] == 'q';
                path += close ? 3 : 2;
                if (close) d->pending = reading_edit ? RETURN_PREVIEW : CLOSE;
            }
            Storage next = {.path = strpbrk(path, "\r\n") ? NULL : tabs_path(&d->tabs, path)};
            if (next.path && !tabs_find(&d->tabs, next.path) && !note_exists(next.path) &&
                storage_save(&next, &d->tabs.active->doc, NULL) == 1) {
                free(d->tabs.active->file.path);
                xie_buf_free(&d->tabs.active->file.disk);
                d->tabs.active->file = next;
                d->tabs.active->from_stdin = 0;
                d->tabs.revision++;
                if (d->tabs.active->preview_edit) buffer_checkpoint(d->tabs.active);
                d->notice = "Saved";
                approved(d);
            } else {
                free(next.path);
                cancel(d);
                d->notice = "Save failed: use a new path";
            }
        } else if (!strcmp(text, "w") || !strcmp(text, "wq") || !strcmp(text, "x")) {
            if (text[1] == 'q' || *text == 'x') d->pending = reading_edit ? RETURN_PREVIEW : CLOSE;
            if (*text == 'x' && !needs_save(d->tabs.active) && !d->tabs.active->from_stdin)
                approved(d);
            else
                save(d, 0);
        } else if (!strcmp(text, "q") || !strcmp(text, "q!")) {
            if (reading_edit) {
                int result = buffer_return(d->tabs.active, text[1] == '!');
                if (result > 0)
                    reset_input(d);
                else if (!result)
                    d->notice = "Unsaved changes";
                else {
                    d->rebuild = 1;
                    d->notice = "Cannot restore earlier draft";
                }
            } else if (!text[1] && needs_save(d->tabs.active))
                d->notice = "Unsaved changes";
            else {
                d->pending = CLOSE;
                approved(d);
            }
        } else if (!strcmp(text, "new"))
            open_tab(d, NULL);
        else if (!strncmp(text, "e ", 2))
            open_tab(d, text + 2);
        else if (!strcmp(text, "bn") || !strcmp(text, "bp"))
            cycle(d, text[1] == 'n');
        else
            d->notice = "Unknown command";
    }
}

static void vim_input(Editor *d, int key)
{
    VimResult r = vim_key(&d->vim, &d->tabs.active->doc, key, d->tabs.active->mode == VIEW_PREVIEW,
                          term_ticks());
    switch (r) {
    case VIM_CHANGED:
    case VIM_DELETED:
        d->rebuild = 1;
        break;
    case VIM_SEARCH:
        ask(d, FIND);
        break;
    case VIM_COMMAND:
        ask(d, EX);
        break;
    case VIM_NEXT:
    case VIM_PREVIOUS:
        find(d, r == VIM_PREVIOUS);
        break;
    case VIM_READONLY:
        d->notice = "Read only";
        break;
    case VIM_YANKED:
        d->notice = "Yanked";
        break;
    case VIM_LINK:
        follow(d);
        break;
    case VIM_ERROR:
        d->notice = "Unavailable";
        break;
    default:
        break;
    }
}

static void browse(Editor *d, int kind)
{
    if (kind >= BACKLINKS && kind <= GRAPH && !d->tabs.active->file.path) {
        d->notice = "Save this note first";
        return;
    }
    edit_free(&d->field);
    if (edit_init(&d->field, "", 0) || !scan_start(&d->scans, &d->picker, &d->tabs, kind, NULL)) {
        picker_free(&d->picker);
        d->notice = "Cannot load list";
        return;
    }
    xie_undo_break(&d->tabs.active->doc.history);
    d->picker.full_line = d->project.full_line;
    d->prompt = PICK;
}

static void close_tab(Editor *d, Buffer *target)
{
    d->original = d->tabs.active;
    d->pending = target == d->original ? CLOSE : CLOSE_OTHER;
    d->tabs.active = target;
    reset_input(d);
    if (needs_save(target))
        ask(d, LEAVE);
    else
        approved(d);
}

static void pick_key(Editor *d, Key k)
{
    Picker *p = &d->picker;
    int result = 0;
    if (p->kind == PROJECT || p->kind == PATHS) {
        if (k.code == 14) k.code = KEY_DOWN;
        if (k.code == 16) k.code = KEY_UP;
    }
    if (k.code == KEY_TEXT && !k.paste) {
        int ch = (unsigned char)k.text[0];
        if (p->kind == SHORTCUTS && ch == '?') k.code = 27;
        if (p->kind == OPEN_TABS && p->tab_commands) {
            if (ch == 'j')
                k.code = KEY_DOWN;
            else if (ch == 'k')
                k.code = KEY_UP;
            else if (ch == 'x')
                k.code = 23;
            else if (ch == 'T')
                k.code = 27;
            else {
                p->tab_commands = 0;
                if (ch == '/') return;
            }
        }
    } else if (k.paste)
        p->tab_commands = 0;
    if (k.code == 27 || k.code == 3 || (k.code == 5 && p->kind == FILES)) {
        d->initial_directory = 0;
        scan_close(&d->scans, p);
        d->prompt = BODY;
        return;
    }
    if (p->kind == TARGETS && p->loading) return;
    if (p->kind == OPEN_TABS && k.code == 23 && p->selected < p->visible) {
        Buffer *target = p->items[p->rows[p->selected]].tab;
        if (p->tab_commands) d->reopen_tab_row = p->selected + 1;
        picker_free(p);
        close_tab(d, target);
        return;
    }
    if (p->kind == SHORTCUTS && (k.code == KEY_HOME || k.code == KEY_END)) {
        p->selected = k.code == KEY_END && p->visible ? p->visible - 1 : 0;
        return;
    }
    if (k.code == KEY_UP || k.code == KEY_DOWN || k.code == KEY_PAGE_UP ||
        k.code == KEY_PAGE_DOWN) {
        size_t delta = k.code == KEY_UP || k.code == KEY_DOWN ? 1 : (size_t)d->page.height;
        if (k.code == KEY_UP || k.code == KEY_PAGE_UP)
            p->selected = p->selected > delta ? p->selected - delta : 0;
        else if (p->visible)
            p->selected = p->selected + delta < p->visible ? p->selected + delta : p->visible - 1;
        return;
    }
    if (p->kind == PROJECT && p->selected < p->visible &&
        (k.code == KEY_LEFT || k.code == KEY_RIGHT)) {
        Choice *c = &p->items[p->rows[p->selected]];
        const char *s = c->label;
        c->manual_pan = 1;
        for (int i = 0; i < 12; i++) {
            if (k.code == KEY_LEFT) {
                if (!c->pan) break;
                do c->pan--;
                while (c->pan && ((unsigned char)s[c->pan] & 192) == 128);
            } else {
                if (!s[c->pan] || !s[c->pan + 1]) break;
                size_t next = c->pan + 1;
                while (((unsigned char)s[next] & 192) == 128) next++;
                if (!s[next]) break;
                c->pan = next;
            }
        }
        return;
    }
    if (k.code == KEY_MODE && p->kind == PROJECT) {
        d->project.full_line = p->full_line = !p->full_line;
    } else if (k.code == 9 && (p->kind == PROJECT || p->kind == PATHS)) {
        p->kind = p->kind == PROJECT ? PATHS : PROJECT;
    } else if (k.code == 9 && p->kind >= BACKLINKS && p->kind <= GRAPH) {
        p->kind = p->kind == GRAPH ? BACKLINKS : p->kind + 1;
    } else if (k.code == 9 && p->kind >= HEADINGS) {
        p->kind = p->kind == HEADINGS ? ANCHORS : HEADINGS;
        if (!d->field.text.len) return;
    } else if (k.code == KEY_TEXT) {
        if (edit_replace(&d->field, k.paste ? k.paste : k.text, term_ticks())) return;
    } else if (k.code == 8 && d->field.text.len) {
        edit_erase(&d->field, 0, term_ticks());
    } else {
        int parent = p->kind == FILES && (k.code == KEY_LEFT || k.code == 8);
        int enter = k.code == 13 || k.code == 10 || (p->kind == FILES && k.code == KEY_RIGHT);
        if (parent || (enter && p->visible && p->items[p->rows[p->selected]].folder)) {
            int moved = scan_directory(&d->scans, p, &d->tabs, parent);
            if (!moved) return;
            if (moved < 0) result = -1;
        } else if (enter && p->visible) {
            result = picker_enter(p, &d->tabs);
            if (result == 1 && p->kind == PROJECT) d->page.center_match = 1;
        } else
            return;
        if (result) {
            /* Directory startup uses a blank document only until the first
               choice. Esc keeps that document available for a new note. */
            if (result > 0 && d->initial_directory && d->tabs.count == 2 &&
                !d->tabs.items[0]->file.path && !d->tabs.items[0]->doc.text.len &&
                !needs_save(d->tabs.items[0]) && tabs_history(&d->tabs, 0))
                tabs_close(&d->tabs);
            d->initial_directory = 0;
            scan_close(&d->scans, p);
            d->prompt = BODY;
            if (result > 0) {
                d->tree_focus = 0;
                reset_input(d);
                if (result == 2) d->notice = "Heading not found";
            } else
                d->notice = result == -2 ? "Reference changed: refresh" : "Cannot open selection";
            return;
        }
        edit_free(&d->field);
        if (edit_init(&d->field, "", 0)) {
            d->initial_directory = 0;
            scan_close(&d->scans, p);
            d->prompt = BODY;
            return;
        }
        return;
    }
    if (p->kind == PROJECT || p->kind == PATHS) {
        if (!scan_refresh(&d->scans, p, &d->tabs, d->field.text.data)) p->incomplete = 1;
    } else
        picker_filter(p, d->field.text.data);
}

static int copy_selection(Editor *d)
{
    Edit *e = &d->tabs.active->doc;
    size_t a = e->anchor, b = e->caret;
    if (a > b) {
        size_t tmp = a;
        a = b;
        b = tmp;
    }
    if (a == b) {
        d->notice = "Nothing selected";
        return 0;
    }
#ifdef _WIN32
    int sent = term_copy(e->text.data + a, b - a);
    d->notice = sent ? "Copied" : "Clipboard unavailable";
#else
    char *copy = malloc(b - a + 1);
    if (!copy) {
        d->notice = "Copy failed";
        return 0;
    }
    memcpy(copy, e->text.data + a, b - a);
    copy[b - a] = 0;
    free(d->copied);
    d->copied = copy;
    int sent = term_copy(copy, b - a);
    d->notice = sent ? "Copied" : "Local copy only";
#endif
    return sent;
}

static void show_cell(Editor *d)
{
    Page *p = &d->page;
    d->cell_page.theme = p->theme;
    page_clear_images(p);
    if (p->output.len) term_write(p->output.data, p->output.len);
    d->prompt = CELL;
}

static void preview_key(Editor *d, int ch, int pending)
{
    Reading *r = &d->reading;
    Page *p = &d->page;
    Tabs *tabs = &d->tabs;
    Edit *e = &tabs->active->doc;
    if (ch >= '0' && ch <= '9') {
        size_t index = ch == '0' ? tabs->count - 1 : (size_t)(ch - '1');
        if (index < tabs->count && tabs_visit(tabs, tabs->items[index]))
            reset_input(d);
        else
            d->notice = "No such tab";
        return;
    }
    switch (ch) {
    case 'V':
        reading_lines(r, e);
        break;
    case 'g':
        if (pending == 'g')
            reading_position(r, e, 0);
        else
            r->pending = 'g';
        break;
    case 'G':
        if (p->count) reading_position(r, e, page_hit(p, p->count - 1, 0));
        break;
    case 'j':
    case 'k':
        reading_scroll(r, e, p, ch == 'j', 1);
        break;
    case 'd':
    case 'u':
        reading_scroll(r, e, p, ch == 'd', p->height > 1 ? (size_t)p->height / 2 : 1);
        break;
    case 'y':
        if (!r->lines && e->anchor == e->caret) {
            if (pending != 'y') {
                r->pending = 'y';
                break;
            }
            reading_lines(r, e);
        }
        if ((copy_selection(d) || e->anchor == e->caret) && r->lines) reading_lines(r, e);
        break;
    case 'i':
    case 'I':
        if (r->lines) reading_lines(r, e);
        tabs->active->preview_edit = 1;
        buffer_checkpoint(tabs->active);
        edit_move(e, e->caret, 0);
        tabs->active->mode = (ch == 'i') != d->project.source_first ? VIEW_HYBRID : VIEW_SOURCE;
        if (tabs->active->mode == VIEW_HYBRID && p->cursor < p->count &&
            cell_begin(&d->cell, &p->view.lines[p->rows[p->cursor].line], e, p->view.math))
            show_cell(d);
        break;
    case 't':
    case 'T':
        if (pending == 'g')
            cycle(d, ch == 't');
        else if (ch == 'T') {
            browse(d, OPEN_TABS);
            if (d->prompt == PICK) d->picker.tab_commands = 1;
        }
        break;
    case 96:
        if (!tabs->alternate)
            d->notice = "No previous tab";
        else if (tabs_visit(tabs, tabs->alternate))
            reset_input(d);
        else
            d->notice = "Out of memory";
        break;
    case 'n':
    case 'N':
        find(d, ch == 'N');
        break;
    case '/':
        browse(d, PROJECT);
        break;
    case 'o':
        browse(d, HEADINGS);
        break;
    case 'f':
        browse(d, ANCHORS);
        break;
    case ':':
        ask(d, LINE);
        break;
    default:
        d->notice = "Read only";
        break;
    }
}

static int tree_key(Editor *d, Key k)
{
    Project *project = &d->project;
    if (k.code == KEY_TEXT && !k.paste &&
        (d->tree_focus || (!d->modal && d->tabs.active->mode == VIEW_PREVIEW))) {
        int ch = k.text[0];
        if (ch == 'H') {
            project->tree = !project->tree;
            if (!project->tree) {
                d->tree_focus = 0;
                sidebar_hide(&d->sidebar);
            }
            return 1;
        }
        if (ch == '[' || ch == ']' || (d->tree_focus && (ch == '+' || ch == '-'))) {
            int width = (project->tree_width ? project->tree_width : 24) +
                        (ch == ']' || ch == '+' ? 2 : -2);
            if (width >= 12 && width <= 120) project->tree_width = width;
            return 1;
        }
    }
    if (k.code == KEY_TREE || k.code == 5) {
        if (k.code == 5 && project->tree) {
            project->tree = d->tree_focus = 0;
            sidebar_hide(&d->sidebar);
        } else {
            project->tree = 1;
            d->tree_focus = !d->tree_focus;
        }
        xie_undo_break(&d->tabs.active->doc.history);
        return 1;
    }
    if (!d->tree_focus) return 0;
    Tree *t = &d->sidebar.tree;
    TreeNode *n = tree_selection(t);
    int ch = k.code == KEY_TEXT ? (unsigned char)k.text[0] : 0;
    if (k.code == 17) {
        d->tree_focus = 0;
        return 0;
    }
    if (n && !n->folder && (ch == 'l' || ch == 't' || k.code == KEY_RIGHT)) k.code = 13;
    if (k.code == 27 || k.code == 3 || k.code == 9)
        d->tree_focus = 0;
    else if (k.code == KEY_UP || ch == 'k')
        tree_move(t, -1);
    else if (k.code == KEY_DOWN || ch == 'j')
        tree_move(t, 1);
    else if (k.code == KEY_PAGE_UP)
        tree_move(t, 1 - d->page.height);
    else if (k.code == KEY_PAGE_DOWN)
        tree_move(t, d->page.height - 1);
    else if (k.code == KEY_HOME || (ch == 'g' && t->pending_g)) {
        t->pending_g = false;
        t->selected = 0;
    } else if (ch == 'g' && !k.paste)
        t->pending_g = true;
    else if (k.code == KEY_END || ch == 'G')
        t->selected = t->visible ? t->visible - 1 : 0;
    else if (k.code == KEY_LEFT || ch == 'h')
        tree_parent(t);
    else if (k.code == KEY_RIGHT || (ch == 'l' && k.code != 13)) {
        if (n && n->folder) {
            if (n->expanded)
                tree_move(t, 1);
            else
                tree_toggle(t);
        }
    } else if (ch == '/' || k.code == 20 || (k.code == 6 && k.shift))
        browse(d, PROJECT);
    else if (ch == 'r')
        project->right = !project->right;
    else if (ch == 'o') {
        d->tree_focus = 0;
        browse(d, FILES);
    } else if (n && (ch == 'y' || ch == 'Y')) {
        const char *start = ch == 'Y' ? n->name : n->path;
        size_t len = (size_t)(n->name - start) + n->length;
        char *copy = malloc(len + 1);
        if (!copy) {
            d->notice = "Copy failed";
            return 1;
        }
        memcpy(copy, start, len);
        copy[len] = 0;
        free(d->copied);
        d->copied = copy;
#ifdef _WIN32
        d->notice = term_copy(copy, len) ? "Copied" : "Clipboard unavailable";
#else
        d->notice = term_copy(copy, len) ? "Copied" : "Local copy only";
#endif
    } else if (n && (k.code == 13 || k.code == 10)) {
        if (n->folder)
            tree_toggle(t);
        else if (tabs_tree_open(&d->tabs, n->path, ch == 't')) {
            d->tree_focus = 0;
            reset_input(d);
        } else
            d->notice = "Open failed";
    }
    return 1;
}

static void mouse_key(Editor *d, Key k)
{
    Page *p = &d->page;
    if (d->prompt || k.y < 0 || k.y >= p->height || k.x < 0 ||
        k.x >= p->available + p->gutter + p->side)
        return;
    scan_dismiss(&d->scans, &d->picker);
    if (k.x < p->offset || k.x >= p->offset + p->available + p->gutter) {
        Tree *t = &d->sidebar.tree;
        if (k.wheel) {
            tree_move(t, k.wheel * 3);
            return;
        }
        d->tree_focus = 1;
        if (k.y && t->first + (size_t)k.y - 1 < t->visible) {
            t->selected = t->first + (size_t)k.y - 1;
            TreeNode *item = tree_selection(t);
            tree_key(d, item && !item->folder ? (Key){.code = KEY_TEXT, .text = "t"}
                                              : (Key){.code = 13});
        }
        return;
    }
    if (!k.wheel) d->tree_focus = 0;
    Edit *e = &d->tabs.active->doc;
    d->reading = (Reading){0};
    if (d->modal && d->vim.mode != VIM_INSERT) vim_reset(&d->vim);
    if (k.wheel) {
        page_wheel(p, e, k.wheel > 0);
    } else {
        size_t row = p->first + (size_t)k.y;
        if (k.ctrl) {
            size_t pos;
            if (row < p->count && page_text_hit(p, row, k.x, &pos))
                follow_at(d, row, pos);
            else
                d->notice = "No link";
        } else if (!k.shift && page_task_hit(p, row, k.x)) {
            int changed =
                view_toggle_task(&p->view, &p->view.lines[p->rows[row].line], e, term_ticks());
            if (changed < 0) d->notice = "Task update failed";
            if (changed) d->rebuild = 1;
        } else if (!k.shift && row < p->count &&
                   view_toggle(&p->view, &p->view.lines[p->rows[row].line])) {
            edit_move(e, p->view.lines[p->rows[row].line].start, 0);
            d->rebuild = 1;
        } else {
            edit_move(e, row < p->count ? page_click(p, row, k.x) : e->text.len, k.shift);
            d->drag.active = 1;
            size_t pos;
            if (!k.shift && d->tabs.active->mode == VIEW_PREVIEW && row < p->count &&
                p->view.lines[p->rows[row].line].rich.nlinks && page_text_hit(p, row, k.x, &pos) &&
                view_anchor_hit(&p->view.lines[p->rows[row].line], e, pos)) {
                d->drag.anchor_click = 1;
                d->drag.press_x = k.x;
                d->drag.press_y = k.y + p->top;
                d->drag.press_pos = pos;
            }
        }
    }
}

static void table_key(Editor *d, Key k)
{
    TableViewer *v = &d->table;
    int c = k.code == KEY_TEXT ? (unsigned char)k.text[0] : k.code;
    int g = v->pending_g;
    v->pending_g = 0;
    int step = k.shift || c == 'H' || c == 'L' ? 10 : 1;
    int half = v->height > 1 ? v->height / 2 : 1;
    int by_column = v->table && !d->page.compact_tables;
    if (by_column && (c == 'h' || c == 'l')) {
        page_table_column(&d->page, v, c == 'l');
        return;
    }
    if (by_column && (c == 'H' || c == 'L')) step = v->cols > 1 ? v->cols / 2 : 1;
    switch (c) {
    case KEY_LINK:
        if (v->chart && v->chart->image) {
            int ok = picture_launch(v->chart->source, v->chart->image == 2, note_launch);
            d->notice = ok ? "Opened original" : "Cannot open image";
            d->prompt = BODY;
        }
        break;
    case 27:
    case 3:
    case 13:
    case 10:
    case 'q':
    case 'Q':
        d->prompt = BODY;
        break;
    case KEY_LEFT:
    case 'h':
    case 'H':
        page_table_scroll(v, -step, 0);
        break;
    case KEY_RIGHT:
    case 'l':
    case 'L':
        page_table_scroll(v, step, 0);
        break;
    case KEY_UP:
    case 'k':
        page_table_scroll(v, 0, -1);
        break;
    case KEY_DOWN:
    case 'j':
        page_table_scroll(v, 0, 1);
        break;
    case KEY_PAGE_UP:
    case 'u':
        page_table_scroll(v, 0, -half);
        break;
    case KEY_PAGE_DOWN:
    case 'd':
        page_table_scroll(v, 0, half);
        break;
    case KEY_HOME:
    case '0':
        v->pan = 0;
        break;
    case KEY_END:
    case '$':
        v->pan = v->max_pan;
        break;
    case 'G':
        v->top = v->last;
        break;
    case 'g':
        if (g) {
            v->pan = 0;
            v->top = 0;
        } else
            v->pending_g = 1;
        break;
    case KEY_MOUSE:
        if (!k.wheel && page_table_outside(v, k.x, k.y))
            d->prompt = BODY;
        else if (v->table && k.shift && k.wheel)
            page_table_column(&d->page, v, k.wheel > 0);
        else
            page_table_scroll(v, k.shift ? k.wheel * 3 : 0, k.shift ? 0 : k.wheel * 3);
        break;
    }
}

static void cell_key(Editor *d, Key k)
{
    TableEdit *t = &d->cell;
    Edit *f = &t->field;
    unsigned long long now = term_ticks();
    d->notice = NULL;
    if (k.code == 27 || k.code == 3 || k.code == 13 || k.code == 10) {
        if (k.code == 13 || k.code == 10) {
            if (!cell_commit(t, &d->tabs.active->doc, now)) {
                d->notice = " Invalid cell: escape |";
                return;
            }
            d->rebuild = 1;
        }
        cell_free(t);
        page_free(&d->cell_page);
        d->prompt = BODY;
        return;
    }
    if (k.code == 14 || k.code == 4 || k.code == 7 || k.code == 11 || k.code == 12) {
        CellAction action = k.code == 14   ? ROW_ADD
                            : k.code == 4  ? ROW_REMOVE
                            : k.code == 7  ? COLUMN_ADD
                            : k.code == 11 ? COLUMN_REMOVE
                                           : COLUMN_ALIGN;
        if (action == ROW_REMOVE && !t->row)
            d->notice = " Keep header";
        else if (action == COLUMN_REMOVE && t->view.lines[0].columns == 1)
            d->notice = " Keep one column";
        else if (!cell_structure(t, action))
            d->notice = " Check cell and columns";
        return;
    }
    if (k.code == 9 || k.code == KEY_UP || k.code == KEY_DOWN) {
        int dx = k.code == 9 ? (k.shift ? -1 : 1) : 0;
        if (!cell_move(t, dx, k.code == KEY_DOWN ? 1 : -1)) d->notice = " Invalid cell: escape |";
        return;
    }
    if (k.code == KEY_TEXT || k.code == 22) {
        char *external = k.code == 22 ? term_paste() : NULL;
        const char *s = k.code == 22 ? external : k.paste ? k.paste : k.text;
#ifndef _WIN32
        if (!s) s = d->copied;
#endif
        if (!s)
            d->notice = " Clipboard unavailable";
        else if (strpbrk(s, "\r\n"))
            d->notice = " Single line only";
        else if (edit_replace(f, s, now))
            d->notice = " Invalid input";
        free(external);
    } else if (k.code == 1) {
        edit_move(f, 0, 0);
        edit_move(f, f->text.len, 1);
    } else if (k.code == KEY_LEFT || k.code == KEY_RIGHT)
        edit_move(f, edit_step(f, f->caret, k.code == KEY_RIGHT), k.shift);
    else if (k.code == KEY_HOME || k.code == KEY_END)
        edit_move(f, k.code == KEY_HOME ? 0 : f->text.len, k.shift);
    else if (k.code == 8 || k.code == KEY_DELETE)
        edit_erase(f, k.code == KEY_DELETE, now);
    else if (k.code == 26 || k.code == 25)
        edit_history(f, k.code == 25);
}

static void handle(Editor *d, Key k)
{
    if (k.code != KEY_SIZE && (!d->tree_focus || k.code != KEY_TEXT || k.paste || k.text[0] != 'g'))
        d->sidebar.tree.pending_g = false;
    if (k.code == KEY_RELEASE) {
        Drag press = d->drag;
        d->drag = (Drag){0};
        Page *p = &d->page;
        if (press.anchor_click && k.x == press.press_x && k.y == press.press_y && k.y >= p->top &&
            d->tabs.active->mode == VIEW_PREVIEW) {
            size_t row = p->first + (size_t)(k.y - p->top), pos;
            if (row < p->count && page_text_hit(p, row, k.x, &pos) && pos == press.press_pos &&
                view_anchor_hit(&p->view.lines[p->rows[row].line], &d->tabs.active->doc, pos)) {
                d->notice = tabs_follow(&d->tabs, &p->view.lines[p->rows[row].line], pos, NULL);
                reset_input(d);
            }
        }
        return;
    }
    if (k.code == KEY_DRAG) d->drag.anchor_click = 0;
    if (!d->prompt && d->page.top && (k.code == KEY_MOUSE || k.code == KEY_DRAG)) {
        if (k.code == KEY_MOUSE && !k.y) {
            d->drag = (Drag){0};
            d->notice = NULL;
            d->tree_focus = 0;
            if (k.wheel)
                cycle(d, k.wheel > 0);
            else {
                int close;
                Buffer *b = page_tab_hit(&d->page, &d->tabs, k.x, &close);
                if (b && close)
                    close_tab(d, b);
                else if (b && b != d->tabs.active && tabs_visit(&d->tabs, b))
                    reset_input(d);
            }
            return;
        }
        k.y -= d->page.top;
    }
    if (!d->prompt && (k.code == KEY_DRAG || k.code == KEY_SCROLL)) {
        Edit *e = &d->tabs.active->doc;
        if (k.code == KEY_DRAG)
            page_drag(&d->drag, &d->page, e, k.x, k.y, term_ticks());
        else
            page_drag_tick(&d->drag, &d->page, e, term_ticks());
        return;
    }
    d->drag = (Drag){0};
    if (k.code == KEY_SIZE) return;
    if (k.code == KEY_COMMAND) {
        if (!d->prompt && !d->modal && !d->tree_focus && d->tabs.active->preview_edit) {
            scan_dismiss(&d->scans, &d->picker);
            ask(d, EX);
        }
        return;
    }
    if (d->prompt == CELL) {
        cell_key(d, k);
        return;
    }
    if (d->prompt == SETTINGS) {
        settings_key(d, k);
        return;
    }
    if (d->prompt == TABLE_VIEW) {
        table_key(d, k);
        return;
    }
    d->notice = NULL;
    int pending = d->reading.pending;
    d->reading.pending = 0;
    if (d->prompt == PICK && k.code == KEY_MOUSE) {
        Picker *p = &d->picker;
        if (k.wheel) {
            if (k.wheel < 0)
                p->selected = p->selected > 3 ? p->selected - 3 : 0;
            else if (p->visible)
                p->selected = p->selected + 3 < p->visible ? p->selected + 3 : p->visible - 1;
        } else if (k.y >= 0 && k.y < d->page.height && p->first + (size_t)k.y < p->visible) {
            p->selected = p->first + (size_t)k.y;
            if (p->kind == OPEN_TABS || p->kind == PROJECT || p->kind == PATHS)
                pick_key(d, (Key){.code = 13});
        }
        return;
    }
    if (k.code == KEY_MOUSE) {
        mouse_key(d, k);
        return;
    }
    if (d->prompt == PICK) {
        pick_key(d, k);
        return;
    }
    if (!d->prompt && ((k.code == KEY_TREE && k.shift) ||
                       (k.code == KEY_TEXT && !k.paste && k.text[0] == '?' &&
                        (d->tree_focus || (!d->modal && d->tabs.active->mode == VIEW_PREVIEW))))) {
        browse(d, SHORTCUTS);
        return;
    }
    if (d->picker.kind == WIKI) {
        Completion *c = &d->picker.completion;
        if (c->count && (k.code == KEY_UP || k.code == KEY_DOWN)) {
            c->selected = (c->selected + (k.code == KEY_DOWN ? 1 : c->count - 1)) % c->count;
            return;
        }
        if (c->count && k.code == 9 && !k.shift) {
            if (completion_insert(c, &d->tabs.active->doc, term_ticks()))
                d->rebuild = 1;
            else
                d->notice = "Completion failed";
            scan_dismiss(&d->scans, &d->picker);
            return;
        }
        if (k.paste || (k.code != KEY_TEXT && k.code != 8 && k.code != KEY_DELETE)) {
            scan_dismiss(&d->scans, &d->picker);
            if (k.code == 27) return;
        }
    }
    int insert_keys = d->modal
                          ? d->vim.mode == VIM_INSERT
                          : d->tabs.active->preview_edit && d->tabs.active->mode == VIEW_HYBRID;
    if (!d->prompt && !d->tree_focus && insert_keys && d->tabs.active->mode != VIEW_PREVIEW &&
        (k.code == 1 || k.code == 5 || k.code == 23)) {
        Edit *doc = &d->tabs.active->doc;
        if (k.code == 23) {
            if (edit_erase_unit(doc, EDIT_WORD, 0, term_ticks()))
                d->notice = "Delete failed";
            else
                d->rebuild = 1;
        } else
            edit_move(doc, edit_boundary(doc, EDIT_LINE, k.code == 5), k.shift);
        return;
    }
    if (!d->prompt && !d->tree_focus && !d->modal && !k.paste && k.code == 9 &&
        d->tabs.active->mode == VIEW_PREVIEW)
        k.code = KEY_TREE;
    if (!d->prompt && d->tree_focus && k.code == KEY_TEXT && !k.paste && k.text[0] == 'q')
        k.code = 17;
    int settings = !d->prompt && ((k.code == KEY_LINK && k.shift) ||
                                  ((d->tree_focus || d->tabs.active->mode == VIEW_PREVIEW) &&
                                   k.code == KEY_TEXT && !k.paste && k.text[0] == 'c'));
    if (!d->prompt && !settings && tree_key(d, k)) return;
    if (k.paste) {
        if (d->prompt == LEAVE || d->prompt == CONFLICT ||
            (!d->prompt &&
             (d->tabs.active->mode == VIEW_PREVIEW || (d->modal && d->vim.mode != VIM_INSERT)))) {
            d->notice = "Paste disabled";
            return;
        }
        Edit *target = d->prompt ? &d->field : &d->tabs.active->doc;
        xie_undo_break(&target->history);
        int rc = d->prompt ? edit_replace(target, k.paste, term_ticks())
                           : page_type(&d->page, target, k.paste, 0, term_ticks(), &d->rebuild);
        if (rc) d->notice = "Paste failed";
        xie_undo_break(&target->history);
        return;
    }
    if (d->prompt) {
        prompt_key(d, k);
        return;
    }
    if (settings) {
        scan_dismiss(&d->scans, &d->picker);
        /* Compare with the live values so unrelated edits never persist a
           command-line override or another project's defaults. */
        d->project.theme = d->page.theme.index;
        d->project.math_mode = d->page.charts.math_mode;
        d->project.compact = d->page.compact_tables;
        d->settings = (Settings){.original = d->project,
                                 .first = d->page.first,
                                 .theme = d->page.theme.index,
                                 .compact = d->page.compact_tables,
                                 .auto_images = d->page.charts.auto_images,
                                 .math_mode = d->page.charts.math_mode};
        d->prompt = SETTINGS;
        return;
    }
    Edit *e = &d->tabs.active->doc;
    Page *p = &d->page;
    if (d->modal && d->vim.mode == VIM_NORMAL && (k.code == 15 || k.code == 9))
        k.code = k.code == 15 ? KEY_BACK : KEY_FORWARD;
    if (d->tabs.active->mode == VIEW_PREVIEW && (k.code == 13 || k.code == 10) &&
        p->cursor < p->count && !p->rows[p->cursor].chart) {
        char url[4097];
        if (picture_remote(&p->view.lines[p->rows[p->cursor].line], e->text.data, url)) {
            strcpy(p->charts.requested, url);
            d->rebuild = 1;
            d->notice = NULL;
            return;
        }
    }
    if (d->tabs.active->mode == VIEW_PREVIEW && (k.code == 13 || k.code == 10) &&
        p->cursor < p->count && view_toggle(&p->view, &p->view.lines[p->rows[p->cursor].line])) {
        edit_move(e, p->view.lines[p->rows[p->cursor].line].start, 0);
        d->rebuild = 1;
        return;
    }
    if (d->tabs.active->mode == VIEW_PREVIEW && (k.code == 13 || k.code == 10) &&
        page_table_open(p, &d->table)) {
        d->prompt = TABLE_VIEW;
        return;
    }
    if (!d->modal && d->tabs.active->mode == VIEW_PREVIEW && k.code == KEY_TEXT) {
        if (k.text[0] == 'x')
            k.code = 23;
        else if (k.text[0] == 'q')
            k.code = 17;
        else {
            preview_key(d, (unsigned char)k.text[0], pending);
            return;
        }
    }
    if (d->reading.lines) {
        if (!k.shift && !k.ctrl &&
            (k.code == KEY_DOWN || k.code == KEY_UP || k.code == KEY_PAGE_DOWN ||
             k.code == KEY_PAGE_UP)) {
            reading_scroll(&d->reading, e, p, k.code == KEY_DOWN || k.code == KEY_PAGE_DOWN,
                           k.code == KEY_DOWN || k.code == KEY_UP ? 1 : (size_t)p->height);
            return;
        }
        if (k.code == 27 || k.code == KEY_MODE || k.code == KEY_VIM || k.code == 1 ||
            (k.code >= KEY_LEFT && k.code <= KEY_PAGE_DOWN))
            reading_lines(&d->reading, e);
    }
    if (!d->modal && (k.code == 3 || k.code == 24 || k.code == 22)) {
        if (k.code == 3) {
            copy_selection(d);
            return;
        }
        if (d->tabs.active->mode == VIEW_PREVIEW) {
            d->notice = "Read only";
            return;
        }
        char *external = NULL;
        const char *text = "";
        if (k.code == 24) {
            if (!copy_selection(d)) return;
        } else {
            external = term_paste();
            text = external;
#ifndef _WIN32
            if (!text) text = d->copied;
#endif
        }
        xie_undo_break(&e->history);
        if (!text || page_type(p, e, text, 0, term_ticks(), &d->rebuild))
            d->notice = "Clipboard unavailable";
        xie_undo_break(&e->history);
        free(external);
        return;
    }
    switch (k.code) {
    case 18:
        if (!d->modal && d->tabs.active->mode == VIEW_HYBRID) {
            scan_dismiss(&d->scans, &d->picker);
            if (cell_open(&d->cell, p, e))
                show_cell(d);
            else
                d->notice = "Select a Markdown table";
            return;
        }
        break;
    case 2:
        browse(d, BACKLINKS);
        return;

    case 16:
        browse(d, k.shift ? OPEN_TABS : QUICK);
        return;
    case 7:
        browse(d, HEADINGS);
        return;
    case 17:
        d->original = d->tabs.active;
        d->pending = EXIT_ALL;
        d->review = 0;
        approved(d);
        return;
    case 23:
        close_tab(d, d->tabs.active);
        return;
    case 14:
        open_tab(d, NULL);
        return;
    case KEY_TAB_NEXT:
    case KEY_TAB_PREV:
        cycle(d, k.code == KEY_TAB_NEXT);
        return;
    case KEY_LINK:
        if (p->count) follow(d);
        return;
    case KEY_BACK:
    case KEY_FORWARD:
        if (tabs_history(&d->tabs, k.code == KEY_FORWARD))
            reset_input(d);
        else
            d->notice = "No more history";
        return;
    case 19:
        if (k.shift)
            ask(d, NAME);
        else
            save(d, 0);
        return;
    case KEY_SAVE_AS:
        ask(d, NAME);
        return;
    case 15:
        ask(d, OPEN);
        return;
    case 12:
        ask(d, LINE);
        return;
    case 20:
        browse(d, PROJECT);
        return;
    case 6:
        if (k.shift)
            browse(d, PROJECT);
        else
            ask(d, FIND);
        return;
    case KEY_NEXT:
        find(d, k.shift);
        return;
    case KEY_MODE:
        if (d->tabs.active->preview_edit) xie_undo_forget(&e->history);
        d->tabs.active->preview_edit = 0;
        d->tabs.active->mode = (ViewMode)((d->tabs.active->mode + 1) % 3);
        vim_reset(&d->vim);
        xie_undo_break(&e->history);
        return;
    case KEY_NUMBERS:
        d->project.numbers = !d->project.numbers;
        return;
    case KEY_VIM:
        d->modal = !d->modal;
        vim_reset(&d->vim);
        return;
    case 27:
        d->tabs.active->show_matches = 0;
        if (d->modal)
            vim_input(d, 27);
        else if (d->tabs.active->preview_edit)
            ask(d, EX);
        else
            edit_move(e, e->caret, 0);
        return;
    }
    if (d->modal && d->vim.mode != VIM_INSERT) {
        int ch = k.code == KEY_TEXT ? (unsigned char)k.text[0] : k.code;
        if (k.code == KEY_LEFT) ch = 'h';
        if (k.code == KEY_RIGHT) ch = 'l';
        if (k.code == KEY_UP) ch = 'k';
        if (k.code == KEY_DOWN) ch = 'j';
        vim_input(d, ch);
        return;
    }
    if (!p->count) return;
    TuiRow row = p->rows[p->cursor];
    switch (k.code) {
    case 1:
        edit_move(e, 0, 0);
        edit_move(e, e->text.len, 1);
        return;
    case KEY_LEFT:
    case KEY_RIGHT: {
        int forward = k.code == KEY_RIGHT;
        size_t pos =
            k.ctrl ? edit_boundary(e, EDIT_WORD, forward) : edit_step(e, e->caret, forward);
        edit_move(e, pos, k.shift);
        return;
    }
    case KEY_LINE_START:
    case KEY_LINE_END:
        edit_move(e, edit_boundary(e, EDIT_LINE, k.code == KEY_LINE_END), k.shift);
        return;
    case KEY_HOME:
    case KEY_END: {
        int end = k.code == KEY_END;
        size_t pos = k.ctrl      ? edit_boundary(e, EDIT_DOCUMENT, end)
                     : row.chart ? page_hit(p, p->cursor, 0)
                     : row.table ? page_hit(p, p->cursor, end ? p->tables[row.table - 1].width : 0)
                                 : view_source(&p->view.lines[row.line], end ? row.end : row.start);
        edit_move(e, pos, k.shift);
        return;
    }
    case KEY_UP:
    case KEY_DOWN:
    case KEY_PAGE_UP:
    case KEY_PAGE_DOWN: {
        size_t delta = k.code == KEY_UP || k.code == KEY_DOWN ? 1 : (size_t)p->height;
        size_t to = k.code == KEY_UP || k.code == KEY_PAGE_UP
                        ? (p->cursor > delta ? p->cursor - delta : 0)
                        : p->cursor + delta;
        if (to >= p->count) to = p->count - 1;
        while (to && to < p->cursor && row.chart && p->rows[to].chart == row.chart &&
               page_hit(p, to, 0) == page_hit(p, p->cursor, 0))
            to--;
        if (to != p->cursor) edit_move(e, page_hit(p, to, p->column), k.shift);
        return;
    }
    }
    if (d->tabs.active->mode == VIEW_PREVIEW) {
        d->notice = "Read only";
        return;
    }
    unsigned long long now = term_ticks();
    int rc;
    int local = k.code == KEY_TEXT || (!k.ctrl && (k.code == 8 || k.code == KEY_DELETE));
    if (local)
        rc = page_type(p, e, k.code == KEY_TEXT ? k.text : NULL, k.code == KEY_DELETE, now,
                       &d->rebuild);
    else
        switch (k.code) {
        case 13:
        case 10:
            rc = edit_replace(e, "\n", now);
            break;
        case 9:
            rc = edit_indent(e, k.shift, now);
            break;
        case 8:
        case KEY_DELETE:
            rc = edit_erase_unit(e, EDIT_WORD, k.code == KEY_DELETE, now);
            break;
        case 21:
        case 11:
            rc = edit_erase_unit(e, EDIT_LINE, k.code == 11, now);
            break;
        case 26:
        case 25:
            rc = edit_history(e, k.code == 25);
            break;
        default:
            return;
        }
    d->suggest = k.code == KEY_TEXT
                     ? (k.text[0] == '[' || k.text[0] == '#' || d->picker.kind == WIKI)
                     : k.code == 8 || k.code == KEY_DELETE;
    if (rc) d->notice = "Edit unavailable";
    if (!local) d->rebuild = 1;
}

#ifdef _WIN32
int wmain(int argc, wchar_t **argv)
#else
int main(int argc, char **argv)
#endif
{
#ifdef XIE_TUI_TIMING
    timing_entry();
#endif
    int command = reader_cli(argc, argv, "xie-tui");
    if (command >= 0) return command;
    Editor d = {.project = {.width = 88}};
    const char *images = getenv("XIE_REMOTE_IMAGES");
    d.page.charts.auto_images = images && !strcmp(images, "auto");
    d.page.charts.math_mode = d.page.compact_tables = -1;
    int auto_graphics = 1;
    const char *term = getenv("TERM");
    const char *program = getenv("TERM_PROGRAM");
    d.page.graphics_hint = term_multiplexer();
    if (!d.page.graphics_hint) {
        if (term && !strcmp(term, "xterm-kitty"))
            d.page.charts.graphics = GRAPHICS_KITTY;
        else if (term && !strcmp(term, "xterm-sixel"))
            d.page.charts.graphics = GRAPHICS_SIXEL;
        else if (program && (!strcmp(program, "iTerm.app") || !strcmp(program, "WezTerm")))
            d.page.charts.graphics = GRAPHICS_ITERM;
    }
    int columns = -1, stdin_requested = 0;
    ViewMode mode = VIEW_HYBRID;
    int result = 1;
    for (int i = 1; i < argc; i++) {
        char *arg = note_utf8(argv[i]);
        if (!arg) goto done;
        if (!strcmp(arg, "--help")) {
            puts(
                "xie-tui [--preview|--source] [--vim] [--width=N] [--root DIR] [DIR | file.md ...] [-]\n"
                "  -  Read redirected UTF-8 Markdown (automatic without paths)\n"
                "F2 views  F3 next  F4 numbers  F6 save as  F7 Vim  Ctrl+L line\n"
                "Shift+F8 settings (preview: c)  Tab theme/display  Enter apply  Esc cancel\n"
                "F8 link/original image  F9/F10 tabs  F11/F12 history  Ctrl+N new  Ctrl+W close\n"
                "Ctrl+E tree  F1 focus  o directory list (in tree)\n"
                "Ctrl+R table cells (Hybrid)  Tab next  Enter apply  Esc cancel\n"
                "Ctrl+P quick open  Ctrl+G outline  Tab anchors\n"
                "Shift+F1 help  Ctrl+Shift+P tabs  Preview: ? help  T tabs  n/N matches  q quit\n"
                "Ctrl+B backlinks  Tab links/graph  F5 refresh files\n"
                "Ctrl+T search notes  Tab content/path\n"
                "Preview: Enter table/Mermaid/image  h/j/k/l pan  gg reset  Esc close\n"
                "--graphics=kitty|iterm|sixel|text  F5 refresh images\n"
                "--math=auto|unicode|image  image typesets display blocks only\n"
                "--tables=wrap|compact  preview cell overflow\n"
                "[[ note  # heading  Up/Down select  Tab accept  Esc dismiss\n"
                "Ctrl+C/X/V copy/cut/paste  Preview: j/k d/u gg/G V y/yy i/I\n"
                "Ctrl+F find  Ctrl+S save  Ctrl+O open  Ctrl+Q quit");
            reader_help(stdout, "xie-tui");
            result = 0;
            free(arg);
            goto done;
        } else if (!strcmp(arg, "--root")) {
            free(arg);
            if (++i >= argc) goto done;
            arg = note_utf8(argv[i]);
            if (!arg || d.tabs.root || !tabs_set_root(&d.tabs, arg)) {
                free(arg);
                goto done;
            }
        } else if (!strcmp(arg, "--preview"))
            mode = VIEW_PREVIEW;
        else if (!strcmp(arg, "--source"))
            mode = VIEW_SOURCE;
        else if (!strcmp(arg, "--tables=compact"))
            d.page.compact_tables = 1;
        else if (!strcmp(arg, "--tables=wrap"))
            d.page.compact_tables = 0;
        else if (!strcmp(arg, "--math=auto"))
            d.page.charts.math_mode = MATH_AUTO;
        else if (!strcmp(arg, "--math=unicode"))
            d.page.charts.math_mode = MATH_UNICODE;
        else if (!strcmp(arg, "--math=image"))
            d.page.charts.math_mode = MATH_IMAGE;
        else if (!strcmp(arg, "--graphics=kitty") || !strcmp(arg, "--graphics=text") ||
                 !strcmp(arg, "--graphics=iterm") || !strcmp(arg, "--graphics=sixel")) {
            d.page.charts.graphics = !strcmp(arg, "--graphics=sixel")   ? GRAPHICS_SIXEL
                                     : !strcmp(arg, "--graphics=iterm") ? GRAPHICS_ITERM
                                     : !strcmp(arg, "--graphics=kitty") ? GRAPHICS_KITTY
                                                                        : GRAPHICS_TEXT;
            auto_graphics = 0;
            d.page.graphics_hint = NULL;
        } else if (!strcmp(arg, "--vim"))
            d.modal = 1;
        else if (!strcmp(arg, "-")) {
            if (stdin_requested) {
                free(arg);
                goto done;
            }
            stdin_requested = 1;
        } else if (!strncmp(arg, "--width=", 8)) {
            char *end;
            long w = strtol(arg + 8, &end, 10);
            if (*end || end == arg + 8 || w < 0 || w > 10000) {
                free(arg);
                goto done;
            }
            columns = (int)w;
        } else if (strncmp(arg, "--", 2)) {
            if (note_directory(arg)) {
                if (d.tabs.root || !tabs_set_root(&d.tabs, arg)) {
                    free(arg);
                    goto done;
                }
            } else if (!tabs_open(&d.tabs, arg, mode)) {
                free(arg);
                goto done;
            }
        } else {
            free(arg);
            goto done;
        }
        free(arg);
    }
    if (stdin_requested || (!d.tabs.count && !d.tabs.root)) {
        xie_buffer bytes = {0};
        int redirected = term_document(&bytes);
        if (redirected == 1) {
            Edit doc;
            if (edit_init(&doc, bytes.data ? bytes.data : "", bytes.len))
                redirected = -1;
            else if (!tabs_open(&d.tabs, NULL, mode)) {
                edit_free(&doc);
                redirected = -1;
            } else {
                Buffer *b = d.tabs.active;
                edit_free(&b->doc);
                b->doc = doc;
                b->from_stdin = 1;
            }
        }
        xie_buf_free(&bytes);
        if (redirected < 0 || (stdin_requested && !redirected)) {
            fputs("Expected redirected UTF-8 Markdown on stdin\n", stderr);
            goto done;
        }
    }
#ifdef XIE_TUI_TIMING
    timing_loaded();
#endif
    d.project.transient = d.tabs.count != 0;
    int restored = project_restore(&d.project, &d.tabs);
    if (restored < 0) d.notice = "Session unavailable";
    int directory_only = d.tabs.root && !d.tabs.count;
    if (!d.tabs.count && !tabs_open(&d.tabs, NULL, mode)) goto done;
    if (mode != VIEW_HYBRID || !restored)
        for (size_t i = 0; i < d.tabs.count; i++) d.tabs.items[i]->mode = mode;
    term_theme_set(&d.page.theme, d.project.theme);
    d.page.charts.mermaid_mode = d.project.mermaid_mode;
    d.page.charts.mermaid_layout = d.project.mermaid_layout;
    d.page.charts.mermaid_height = d.project.mermaid_height;
    d.page.charts.math_height = d.project.math_height;
    if (d.page.charts.math_mode < 0) d.page.charts.math_mode = d.project.math_mode;
    if (d.page.compact_tables < 0) d.page.compact_tables = d.project.compact;
    if (columns >= 0) d.project.width = columns;
    reset_input(&d);
    if (!term_start()) {
        fputs("An interactive VT terminal is required\n", stderr);
        goto done;
    }
#ifdef XIE_RELEASE_VERSION
    update_start(&updates, time(NULL), http_latest_release);
#endif
    int probing = auto_graphics && !d.page.charts.graphics && term_probe_graphics();
    if (directory_only) {
        browse(&d, FILES);
        d.initial_directory = d.prompt == PICK;
    }
#ifdef XIE_TUI_TIMING
    timing_begin();
#endif
    while (!d.quit) {
        Key key;
        if (!d.prompt && !d.reload.worker &&
            (d.force_reload || d.reload.revision != d.tabs.revision)) {
            if (!reload_start(&d.reload, &d.tabs, d.force_reload)) d.notice = "Watch unavailable";
            d.force_reload = 0;
        }
        if (d.project.tree)
            sidebar_sync(&d.sidebar, &d.tabs, 0);
        else if (d.sidebar.watch || d.sidebar.tree.ready || d.sidebar.failed)
            sidebar_hide(&d.sidebar);
        int visible = draw(&d);
#ifdef XIE_TUI_TIMING
        /* A target scan can draw a loading prompt before the destination. */
        if (visible && !(d.prompt == PICK && d.picker.kind == TARGETS)) timing_frame();
#endif
        intptr_t disk = d.prompt ? changes_event(d.picker.changes) : reload_event(&d.reload);
        if (!visible) break;
        if (visible != 1 || d.prompt) d.drag = (Drag){0};
        /* Only a pending preview link needs a frame on release. */
        for (;;) {
            if (!term_read(&key, scan_event(&d.scans), disk, sidebar_event(&d.sidebar),
                           worker_event(d.page.highlight.thread),
                           worker_event(d.page.charts.thread), d.drag.deadline)) {
                visible = 0;
                break;
            }
            if (key.code == KEY_GRAPHICS && !probing) continue;
            if (key.code == KEY_RELEASE && !d.drag.anchor_click)
                d.drag = (Drag){0};
            else if (key.code != KEY_DRAG || d.drag.active)
                break;
        }
        if (!visible) break;
#ifdef XIE_TUI_TIMING
        if (key.code == KEY_TEXT || key.code == 8 || key.code == KEY_TAB_NEXT ||
            key.code == KEY_LINK)
            timing_key();
#endif
        if (key.code == KEY_GRAPHICS) {
            probing = 0;
            d.page.charts.graphics = GRAPHICS_KITTY;
            d.rebuild = 1;
        } else if (key.code == KEY_CHART) {
            charts_finish(&d.page.charts);
        } else if (key.code == KEY_HIGHLIGHT) {
            highlight_finish(&d.page.highlight, true);
        } else if (key.code == KEY_TREE_READY) {
            if (d.project.tree)
                sidebar_finish(&d.sidebar, &d.tabs);
            else
                sidebar_close(&d.sidebar);
        } else if (!d.prompt && key.code == KEY_REFRESH) {
            d.page.charts.generation++;
            d.rebuild = 1;
            if (d.project.tree) sidebar_sync(&d.sidebar, &d.tabs, 1);
            d.force_reload = 1;
        } else if (!d.prompt && key.code == KEY_DISK) {
            if (d.reload.worker) {
                int external = d.tabs.active->file.external;
                if (reload_finish(&d.reload, &d.tabs)) {
                    reset_input(&d);
                    d.notice = "Reloaded from disk";
                } else if (external != d.tabs.active->file.external)
                    d.notice = NULL;
            } else if (!reload_start(&d.reload, &d.tabs, 0))
                d.notice = "Watch unavailable";
        } else if (key.code == KEY_DISK || key.code == KEY_REFRESH) {
            if (d.prompt != PICK || d.picker.kind >= TARGETS || d.picker.loading) continue;
            if (!scan_refresh(&d.scans, &d.picker, &d.tabs, d.field.text.data)) {
                d.picker.loading = 0;
                d.picker.incomplete = 1;
            }
        } else if (key.code == KEY_READY) {
            if (!scan_finish(&d.scans, &d.picker, &d.tabs, d.field.text.data)) {
                picker_free(&d.picker);
                d.prompt = BODY;
                d.initial_directory = 0;
                d.notice = "Scan failed";
            } else if (d.picker.kind == WIKI && !d.picker.loading)
                d.suggest = 1;
            else if (d.picker.kind == TARGETS && !d.picker.loading && d.picker.count == 1)
                pick_key(&d, (Key){.code = 13});
        } else if (visible == 1)
            handle(&d, key);
        free(key.paste);
    }
    page_clear_images(&d.page);
    if (d.page.output.len) term_write(d.page.output.data, d.page.output.len);
    term_end();
#ifdef XIE_TUI_TIMING
    timing_flush();
#endif
    if (d.quit) {
        if (project_save(&d.project, &d.tabs))
            result = 0;
        else
            fputs("Could not save project session\n", stderr);
#ifdef XIE_RELEASE_VERSION
        const char *tag = update_notice(&updates, XIE_RELEASE_VERSION);
        if (tag)
            fprintf(
                stderr,
                "xie %s available (installed %s)  https://github.com/Coh1e/xie/releases/latest\n",
                tag, XIE_RELEASE_VERSION);
#endif
    }
done:
    sidebar_close(&d.sidebar);
    project_free(&d.project);
    free(d.copied);
    storage_cancel(&d.conflict);
    reload_free(&d.reload);
    scan_free(&d.scans);
    picker_free(&d.picker);
    tabs_free(&d.tabs);
    edit_free(&d.field);
    cell_free(&d.cell);
    page_free(&d.cell_page);
    page_free(&d.page);
    vim_free(&d.vim);
    return result;
}
