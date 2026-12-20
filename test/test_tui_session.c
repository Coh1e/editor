#include "tui/project.h"
#include "tui/theme.h"
#include "tui/update.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <poll.h>
#endif
#include "tui/chart.h"
#include "app/session.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                     \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static const char *response;
static atomic_int release_response;
static int fake_release(char tag[64])
{
    while (!atomic_load(&release_response)) {
#ifdef _WIN32
        Sleep(1);
#else
        poll(NULL, 0, 1);
#endif
    }
    strcpy(tag, response);
    return 1;
}

static int finished(UpdateCheck *check)
{
    intptr_t event = worker_event(check->worker);
    if (event == -1) return 0;
#ifdef _WIN32
    return WaitForSingleObject((HANDLE)event, 3000) == WAIT_OBJECT_0;
#else
    struct pollfd fd = {(int)event, POLLIN, 0};
    return poll(&fd, 1, 3000) == 1 && (fd.revents & POLLIN);
#endif
}

static int check_updates(void)
{
    UpdateCheck first = {0}, again = {0}, expired = {0}, disabled = {0};
    response = "v1.10.0";
    CHECK(term_updates_enabled());
    update_start(&first, 100000, fake_release);
    CHECK(first.worker && !update_notice(&first, "1.9.99") && first.worker);
    atomic_store(&release_response, 1);
    CHECK(finished(&first));
    const char *notice = update_notice(&first, "1.9.99");
    CHECK(notice && !strcmp(notice, response) && !first.worker);
    CHECK(!update_notice(&first, "1.10.0") && !update_notice(&first, "2.0.0"));
    update_start(&again, 186399, fake_release);
    CHECK(!again.worker && update_notice(&again, "1.9.0"));
    response = "v2.0.0\033[2J";
    update_start(&expired, 186400, fake_release);
    CHECK(finished(&expired));
    notice = update_notice(&expired, "1.9.0");
    CHECK(notice && !strcmp(notice, "v1.10.0"));
    CHECK(term_save_choice("config.toml", "[updates]\ncheck_for_updates = false\n"));
    update_start(&disabled, 300000, fake_release);
    CHECK(!disabled.worker && !update_notice(&disabled, "1.0.0"));
    CHECK(term_save_choice("config.toml", "[other]\ncheck_for_updates = true\n"));
    CHECK(!term_updates_enabled());
    CHECK(term_save_choice("config.toml",
                           "[updates]\ncheck_for_updates = true\ncheck_for_updates = false\n"));
    CHECK(!term_updates_enabled());
    CHECK(term_save_choice("config.toml", "math_mode = 'text'\nmath_max_height = 1\n"));
    Project prefs = {0};
    term_preferences_load(&prefs);
    CHECK(prefs.math_mode == MATH_UNICODE && prefs.math_height == 4);
    CHECK(term_save_choice("config.toml", "mermaid_mode = 'image'\n"));
    term_preferences_load(&prefs);
    CHECK(prefs.mermaid_mode == MERMAID_IMAGE);
    CHECK(term_save_choice("config.toml", "mermaid_mode = \"text\"\n"));
    term_preferences_load(&prefs);
    CHECK(prefs.mermaid_mode == MERMAID_TEXT);
    return 0;
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    if (!strcmp(argv[1], "updates")) return check_updates();
    Tabs tabs = {0};
    Project p = {.width = 88};
    CHECK(tabs_set_root(&tabs, "."));
    int restored = project_restore(&p, &tabs);
    if (!strcmp(argv[1], "preferences")) {
        CHECK(restored == 1 && p.numbers && p.tree && p.right && p.full_line);
        CHECK(p.width == 72 && p.tree_width == 32);
        CHECK(p.source_first && p.mermaid_height == 8 && p.math_height == 13);
        CHECK(!strcmp(term_theme_name(p.theme), "Solarized Dark"));
        CHECK(p.math_mode == MATH_IMAGE && !p.compact);
        p.transient = 1;
        CHECK(!project_restore(&p, &tabs) && !p.file && !p.numbers && !p.tree && !p.right &&
              !p.full_line);
        CHECK(p.width == 0 && p.tree_width == 12);
        Project next = p;
        next.width = 10000;
        next.tree_width = 120;
        next.tree = next.numbers = next.right = next.full_line = 1;
        next.theme = 3;
        next.math_mode = MATH_AUTO;
        next.compact = 1;
        CHECK(term_preferences_save(&p, &next));
        CHECK(!project_restore(&p, &tabs) && p.tree && p.numbers && p.right && p.full_line);
        CHECK(!strcmp(term_theme_name(p.theme), "Dracula"));
        CHECK(p.math_mode == MATH_AUTO && p.compact);
        CHECK(p.width == 10000 && p.tree_width == 120);
        CHECK(p.source_first && p.mermaid_height == 8 && p.math_height == 13);
        next = p;
        next.width = 42;
        next.tree_width = 26;
        CHECK(term_preferences_save(&p, &next));
        CHECK(!project_restore(&p, &tabs) && p.width == 42 && p.tree_width == 26);
    } else if (!strcmp(argv[1], "badprefs")) {
        CHECK(!strcmp(term_theme_name(p.theme), "Nord"));
        CHECK(p.math_mode == MATH_UNICODE && p.compact);
        p.transient = 1;
        CHECK(!project_restore(&p, &tabs) && !p.numbers && !p.tree && !p.right);
        CHECK(p.width == 88 && !p.tree_width);
        Project next = p;
        next.theme = 3;
        CHECK(!term_preferences_save(&p, &next));
    } else if (!strcmp(argv[1], "write")) {
        CHECK(!restored && p.file && !tabs.count);
        CHECK(tabs_open(&tabs, "长文.md", VIEW_SOURCE));
        Buffer *a = tabs.active;
        a->first = 9;
        edit_move(&a->doc, 55, 0);
        edit_move(&a->doc, 52, 1);
        CHECK(tabs_open(&tabs, "missing.md", VIEW_HYBRID));
        CHECK(tabs_open(&tabs, "子目录/摘录.md", VIEW_PREVIEW));
        Edit *e = &tabs.active->doc;
        edit_move(e, e->text.len, 0);
        CHECK(!edit_replace(e, "PRIVATE-DRAFT", 1));
        edit_move(e, 2, 0);
        edit_move(e, e->text.len, 1);
        CHECK(tabs_open(&tabs, "untitled.md", VIEW_HYBRID));
        CHECK(tabs_open(&tabs, "../outside.md", VIEW_SOURCE));
        CHECK(tabs_visit(&tabs, a));
        p.width = 72;
        p.numbers = p.full_line = 1;
        p.tree = p.right = 1;
        p.tree_width = 32;
        CHECK(project_save(&p, &tabs));
    } else if (!strcmp(argv[1], "read")) {
        CHECK(restored == 1 && p.file && tabs.count == 2 && tabs.active == tabs.items[0]);
        Buffer *a = tabs.items[0], *b = tabs.items[1];
        CHECK(p.width == 72 && p.numbers && p.full_line);
        CHECK(p.tree && p.right && p.tree_width == 32);
        CHECK(note_same(a->file.path, "长文.md") && a->mode == VIEW_SOURCE && a->first == 9);
        CHECK(a->doc.anchor == 55 && a->doc.caret == 52);
        CHECK(note_same(b->file.path, "子目录/摘录.md") && b->mode == VIEW_PREVIEW);
        CHECK(!strcmp(b->doc.text.data, "新") && b->doc.anchor == 0 &&
              b->doc.caret == strlen("新"));
        CHECK(xie_undo_clean(&b->doc.history));
        SessionTab bad = {.path = "../outside.md"};
        Session invalid = {.tabs = &bad, .count = 1, .width = 72};
        CHECK(!session_save(p.file, tabs.root, &invalid));
        CHECK(!edit_replace(&a->doc, "DRAFT", 2));
        size_t caret = a->doc.caret;
        CHECK(tabs_set_root(&tabs, "../second") && !project_restore(&p, &tabs));
        CHECK(p.width == 88 && !p.numbers && !p.tree && !p.right && !p.tree_width && !p.full_line);
        CHECK(tabs_open(&tabs, "../second/readme.md", VIEW_SOURCE) && project_save(&p, &tabs));
        CHECK(tabs_set_root(&tabs, ".") && project_restore(&p, &tabs) == 1);
        CHECK(tabs.count == 3 && tabs.active == a && a->doc.caret == caret);
        CHECK(strstr(a->doc.text.data, "DRAFT") && !xie_undo_clean(&a->doc.history));
        p.transient = 1;
        CHECK(!project_restore(&p, &tabs) && !p.file && project_save(&p, &tabs));
        p.transient = 0;
        CHECK(project_restore(&p, &tabs) == 1 && p.file);
        Session original = {0};
        CHECK(session_load(p.file, tabs.root, &original) && original.count == 3);
        session_free(&original);
    } else {
        CHECK(!strcmp(argv[1], "broken") && restored == -1 && !p.file && !tabs.count);
        CHECK(project_save(&p, &tabs));
    }
    tabs_free(&tabs);
    project_free(&p);
    return 0;
}
