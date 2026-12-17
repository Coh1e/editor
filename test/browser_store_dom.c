#include "app/browser_store.h"
#ifdef XIE_WEB_LOCKS
#include "app/browser_lock.h"
#endif
#include <SDL3/SDL.h>
#include <emscripten/emscripten.h>
#include <emscripten/eventloop.h>
#include <string.h>

static const char file[] = "计划.md";
static const char text[] = "# 计划\n\n你好 😀\n";

static long interval;

static void finish(const char *title)
{
    emscripten_clear_interval(interval);
    emscripten_set_window_title(title);
}

static void saved(void *ctx, BrowserResult result)
{
    (void)ctx;
    finish(result == STORE_SAVED ? "store committed" : "store failed");
}

#ifdef XIE_WEB_LOCKS
static BrowserLock peer;

static void failed(void *ctx)
{
    (void)ctx;
    browser_unlock(&peer);
    finish("peer failed");
}

static void changed(void *ctx)
{
    (void)ctx;
    browser_unlock(&peer);
}

static void replace_archive(void *ctx, void *data, int n)
{
    /* Same-length change to the first note, after our save was requested. */
    for (int i = 0; i + (int)sizeof text - 1 <= n; ++i) {
        char *at = (char *)data + i;
        if (!memcmp(at, text, sizeof text - 1)) {
            *at = '!';
            emscripten_idb_async_store("xie-store-probe", "workspace-1", data, n, ctx, changed,
                                       failed);
            return;
        }
    }
    failed(ctx);
}

static void verify_peer(void *ctx, void *data, int n)
{
    for (int i = 0; i + (int)sizeof text - 1 <= n; i++) {
        const char *at = (const char *)data + i;
        if (*at == '!' && !memcmp(at + 1, text + 1, sizeof text - 2)) {
            finish("store restored");
            return;
        }
    }
    failed(ctx);
}

static void conflict(void *ctx, BrowserResult result)
{
    (void)ctx;
    size_t n = 0;
    void *data = SDL_LoadFile(file, &n);
    bool ok = !peer.gate && result == STORE_STALE && data && n == sizeof text - 1 &&
              !memcmp(data, text, n);
    SDL_free(data);
    if (ok)
        emscripten_idb_async_load("xie-store-probe", "workspace-1", ctx, verify_peer, failed);
    else
        finish("conflict missed");
}

static void hold(void *ctx)
{
    if (!browser_store(file, "draft", 5, ctx, conflict)) {
        failed(ctx);
        return;
    }
    emscripten_idb_async_load("xie-store-probe", "workspace-1", ctx, replace_archive, failed);
}
#endif

static void ready(void *ctx, const char *active, bool ok)
{
    if (!ok) {
        finish("restore failed");
    } else if (!active) {
        if (!browser_store(file, text, sizeof text - 1, ctx, saved)) finish("save rejected");
    } else {
        size_t n = 0;
        void *data = SDL_LoadFile(file, &n);
        bool match =
            !strcmp(active, file) && data && n == sizeof text - 1 && !memcmp(data, text, n);
        SDL_free(data);
        if (!match) {
            finish("restore mismatch");
            return;
        }
#ifdef XIE_WEB_LOCKS
        peer = (BrowserLock){ctx, hold, failed, 0};
        if (!browser_lock(&peer, "xie-store-probe")) finish("no Web Locks");
#else
        finish("store restored");
#endif
    }
}

/* Keep the virtual clock from jumping straight to dump-dom's deadline
   while the browser process is doing real disk IO. */
static void waiting(void *ctx)
{
    (void)ctx;
}

int main(void)
{
    if (!SDL_SaveFile("/welcome.md", "welcome", 7)) return 1;
    emscripten_set_window_title("restoring");
    interval = emscripten_set_interval(waiting, 4, NULL);
    browser_restore(ready, NULL);
    emscripten_exit_with_live_runtime();
}
