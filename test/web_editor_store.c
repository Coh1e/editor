#include <emscripten/emscripten.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* Hold the browser's completion callback until the editor has processed
   the command. Archive contents are exercised separately in browser-store. */
static void *owner, *stored, *pending;
static int size, pending_size;

void emscripten_idb_async_exists(const char *db, const char *key, void *arg, em_idb_exists_func yes,
                                 em_arg_callback_func no)
{
    if (strcmp(db, "xie-notes") || strcmp(key, "workspace-1"))
        no(arg);
    else
        yes(arg, stored != NULL);
}

void emscripten_idb_async_load(const char *db, const char *key, void *arg, em_idb_onload_func yes,
                               em_arg_callback_func no)
{
    if (!stored || strcmp(db, "xie-notes") || strcmp(key, "workspace-1"))
        no(arg);
    else
        yes(arg, stored, size);
}
static em_arg_callback_func commit, reject;

void emscripten_idb_async_store(const char *db, const char *key, void *data, int n, void *arg,
                                em_arg_callback_func yes, em_arg_callback_func no)
{
    if (commit || !data || n <= 0 || strcmp(db, "xie-notes") || strcmp(key, "workspace-1")) {
        no(arg);
        return;
    }
    pending = malloc((size_t)n);
    if (!pending) {
        no(arg);
        return;
    }
    memcpy(pending, data, (size_t)n);
    pending_size = n;
    owner = arg;
    commit = yes;
    reject = no;
}

bool web_editor_finish_write(bool success)
{
    em_arg_callback_func done = success ? commit : reject;
    if (!done) return false;
    commit = reject = NULL;
    if (success) {
        free(stored);
        stored = pending;
        size = pending_size;
    } else
        free(pending);
    pending = NULL;
    done(owner);
    return true;
}
