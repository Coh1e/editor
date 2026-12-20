#include "platform/watch.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <uv.h>

static uv_sem_t gate;
static atomic_bool started;
static atomic_bool closing;
static atomic_bool paused;

void watch_test_wait(void)
{
    if (!atomic_exchange(&paused, true)) uv_sem_wait(&gate);
}

void watch_test_close(void)
{
    if (!atomic_exchange(&closing, true)) uv_sem_post(&gate);
}

void watch_test_started(void)
{
    atomic_store(&started, true);
}

static bool expect_file(Watch *watch, Uint32 event, const char *expected)
{
    Uint64 end = SDL_GetTicks() + 3000;
    for (;;) {
        SDL_Event ev;
        Uint64 now = SDL_GetTicks();
        if (now >= end || !SDL_WaitEventTimeout(&ev, (Sint32)(end - now))) return false;
        if (ev.type != event) continue;
        DiskBatch b = watch_take(watch);
        bool ok = b.files && b.count == 1 && b.files[0].data &&
                  b.files[0].size == strlen(expected) &&
                  !memcmp(b.files[0].data, expected, strlen(expected));
        watch_release(b);
        return ok;
    }
}

static void unexpected_change(uv_fs_event_t *handle, const char *name, int events, int status)
{
    (void)handle;
    (void)name;
    (void)events;
    (void)status;
    SDL_Log("Unexpected change during registration control");
}

/* Reproduce the old ordering on the real backend. Returning from start
   alone must not pass the readiness check used for the first snapshot. */
static bool start_control(const char *dir)
{
    uv_loop_t loop;
    uv_fs_event_t handle;
    if (uv_loop_init(&loop) || uv_fs_event_init(&loop, &handle)) return false;
    int err = uv_fs_event_start(&handle, unexpected_change, dir, 0);
    bool premature = !err && !atomic_load(&started);
    uv_close((uv_handle_t *)&handle, NULL);
    uv_run(&loop, UV_RUN_DEFAULT);
    if (uv_loop_close(&loop) || !premature || !atomic_load(&closing)) return false;
    uv_sem_destroy(&gate);
    atomic_store(&paused, false);
    atomic_store(&started, false);
    atomic_store(&closing, false);
    return !uv_sem_init(&gate, 0);
}

int main(void)
{
    if (!SDL_Init(SDL_INIT_EVENTS) || uv_sem_init(&gate, 0)) return 1;
    Uint32 event = SDL_RegisterEvents(1);
    char dir[80], name[100];
    snprintf(dir, sizeof dir, "watch-start-%llu", (unsigned long long)SDL_GetTicksNS());
    snprintf(name, sizeof name, "%s/note.md", dir);
    const char *path = name;
    if (!event || !SDL_CreateDirectory(dir) || !SDL_SaveFile(path, "old", 3)) return 1;
    if (!start_control(dir)) return 1;
    Watch *watch = watch_start(NULL, &path, 1, event);
    bool ok = watch && expect_file(watch, event, "old");
    if (!ok || !atomic_load(&paused) || !atomic_load(&closing) || !atomic_load(&started)) {
        SDL_Log("Initial snapshot before subscription: paused=%d closing=%d started=%d",
                atomic_load(&paused), atomic_load(&closing), atomic_load(&started));
        ok = false;
    } else {
        ok = SDL_SaveFile(path, "new", 3) && expect_file(watch, event, "new");
        if (!ok) SDL_Log("Lost the first write after registration");
    }
    watch_test_close();
    watch_stop(watch);
    uv_sem_destroy(&gate);
    SDL_RemovePath(path);
    SDL_RemovePath(dir);
    SDL_Quit();
    return ok ? 0 : 1;
}
