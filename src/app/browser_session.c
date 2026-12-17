#include "browser_session.h"
#include "session.h"
#include <SDL3/SDL.h>
#include <emscripten/emscripten.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define DB "xie-notes"
#define KEY "session-1"

static void restored(BrowserSession *s, bool ok)
{
    free(s->path);
    s->path = NULL;
    s->ready(s->owner, ok);
}

static void unavailable(void *arg)
{
    restored(arg, false);
}

static void loaded(void *arg, void *data, int bytes)
{
    BrowserSession *s = arg;
    restored(s,
             bytes > 0 && bytes <= 16 * 1024 * 1024 && SDL_SaveFile(s->path, data, (size_t)bytes));
}

static void exists(void *arg, int present)
{
    if (present)
        emscripten_idb_async_load(DB, KEY, arg, loaded, unavailable);
    else
        restored(arg, true);
}

void browser_session_restore(BrowserSession *s, const char *directory, const char *root)
{
    s->path = session_file(directory, root);
    if (!s->path)
        unavailable(s);
    else
        emscripten_idb_async_exists(DB, KEY, s, exists, unavailable);
}

static void saved(void *arg)
{
    BrowserSession *s = arg;
    s->busy = false;
}

static void failed(void *arg)
{
    BrowserSession *s = arg;
    s->busy = false;
    SDL_free(s->last);
    s->last = NULL;
    s->failed(s->owner);
}

void browser_session_save(BrowserSession *s, const char *file)
{
    if (s->busy) return;
    size_t size = 0;
    void *data = SDL_LoadFile(file, &size);
    if (!data || !size || size > INT_MAX) {
        SDL_free(data);
        failed(s);
        return;
    }
    if (s->last && size == s->size && !memcmp(s->last, data, size)) {
        SDL_free(data);
        return;
    }
    SDL_free(s->last);
    s->last = data;
    s->size = size;
    s->busy = true;
    emscripten_idb_async_store(DB, KEY, data, (int)size, s, saved, failed);
}
