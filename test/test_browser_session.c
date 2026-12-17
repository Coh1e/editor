#include "app/browser_session.h"
#include "app/session.h"
#include <SDL3/SDL.h>
#include <emscripten/emscripten.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                     \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

/* Node lacks IndexedDB. Complete writes explicitly to exercise the in-flight gate. */
static void *record, *owner;
static int length, writes, ready, errors;
static em_arg_callback_func commit, reject;

void emscripten_idb_async_exists(const char *db, const char *key, void *arg, em_idb_exists_func yes,
                                 em_arg_callback_func no)
{
    if (strcmp(db, "xie-notes") || strcmp(key, "session-1"))
        no(arg);
    else
        yes(arg, record != NULL);
}

void emscripten_idb_async_load(const char *db, const char *key, void *arg, em_idb_onload_func yes,
                               em_arg_callback_func no)
{
    if (strcmp(db, "xie-notes") || strcmp(key, "session-1"))
        no(arg);
    else
        yes(arg, record, length);
}

void emscripten_idb_async_store(const char *db, const char *key, void *data, int n, void *arg,
                                em_arg_callback_func yes, em_arg_callback_func no)
{
    if (strcmp(db, "xie-notes") || strcmp(key, "session-1")) {
        no(arg);
        return;
    }
    writes++;
    owner = arg;
    commit = yes;
    reject = no;
    free(record);
    record = malloc((size_t)n);
    if (!record) {
        no(arg);
        return;
    }
    memcpy(record, data, (size_t)n);
    length = n;
}

static void restored(void *arg, bool ok)
{
    if (ok && arg == &ready)
        ready++;
    else
        errors++;
}

static void failed(void *arg)
{
    if (arg == &ready) errors++;
}

int main(void)
{
    BrowserSession s = {.ready = restored, .owner = &ready, .failed = failed};
    char *path = session_file("/tmp", "/notes");
    CHECK(path);
    browser_session_restore(&s, "/tmp", "/notes");
    CHECK(ready == 1 && !errors && !s.path);
    SessionTab tabs[] = {{"welcome.md", 0, 0, 0, VIEW_SOURCE}, {"中文.md", 19, 6, 7, VIEW_PREVIEW}};
    Session a = {.tabs = tabs,
                 .count = 2,
                 .current = 1,
                 .width = 270,
                 .tree = true,
                 .numbers = true,
                 .full_line = true,
                 .right = true};
    CHECK(session_save(path, "/notes", &a));
    browser_session_save(&s, path);
    CHECK(s.busy && writes == 1 && record && commit && reject);
    tabs[1].first = 16;
    CHECK(session_save(path, "/notes", &a));
    browser_session_save(&s, path);
    CHECK(writes == 1);
    reject(owner);
    CHECK(errors == 1 && !s.busy && !s.last);
    browser_session_save(&s, path);
    CHECK(s.busy && writes == 2);
    commit(owner);
    browser_session_save(&s, path);
    CHECK(!s.busy && writes == 2);
    tabs[1].first = 23;
    a.text_width = 88;
    a.formula_mode = 2;
    a.compact = true;
    CHECK(session_save(path, "/notes", &a));
    browser_session_save(&s, path);
    CHECK(writes == 3 && s.busy);
    commit(owner);
    CHECK(!remove(path));
    browser_session_restore(&s, "/tmp", "/notes");
    Session b = {0};
    CHECK(ready == 2 && session_load(path, "/notes", &b));
    CHECK(b.count == 2 && b.current == 1 && b.width == 270 && b.text_width == 88 && b.tree &&
          b.right && b.numbers && b.full_line);
    CHECK(b.formula_mode == 2 && b.compact);
    CHECK(!strcmp(b.tabs[0].path, "welcome.md") && b.tabs[0].mode == VIEW_SOURCE);
    CHECK(!strcmp(b.tabs[1].path, "中文.md") && b.tabs[1].mode == VIEW_PREVIEW &&
          b.tabs[1].first == 23 && b.tabs[1].anchor == 19 && b.tabs[1].caret == 6);
    session_free(&b);
    CHECK(!session_load(path, "/other", &b));
    a.blank = true;
    CHECK(!session_save(path, "/notes", &a));
    a.current = a.count = 0;
    a.text_width = 10001;
    CHECK(!session_save(path, "/notes", &a));
    a.text_width = 0;
    CHECK(session_save(path, "/notes", &a));
    browser_session_save(&s, path);
    CHECK(writes == 4 && s.busy);
    commit(owner);
    CHECK(!remove(path));
    browser_session_restore(&s, "/tmp", "/notes");
    CHECK(ready == 3 && session_load(path, "/notes", &b));
    CHECK(b.blank && !b.count && b.width == 270 && b.text_width == 0);
    session_free(&b);
    length--;
    browser_session_restore(&s, "/tmp", "/notes");
    CHECK(ready == 4 && !session_load(path, "/notes", &b));
    CHECK(!remove(path));
    length = 0;
    browser_session_restore(&s, "/tmp", "/notes");
    CHECK(errors == 2 && ready == 4);
    free(record);
    free(path);
    SDL_free(s.last);
    return 0;
}
