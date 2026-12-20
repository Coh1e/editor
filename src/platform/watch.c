#include "watch.h"
#include "notes.h"
#include <uv.h>
#include <stdlib.h>
#include <string.h>

typedef struct Folder {
    uv_fs_event_t handle;
    char *path;
    struct Folder *next;
} Folder;

struct Watch {
    uv_loop_t loop;
    uv_async_t stop;
    uv_timer_t timer;
    SDL_Thread *thread;
    SDL_Mutex *lock;
    Folder *folders;
    char **paths, *root;
    size_t count;
    Uint32 event;
    DiskBatch pending;
    bool names;
};

void watch_release(DiskBatch b)
{
    for (size_t i = 0; i < b.count; i++) SDL_free(b.files[i].data);
    free(b.files);
}

DiskBatch watch_take(Watch *w)
{
    if (!w) return (DiskBatch){0};
    SDL_LockMutex(w->lock);
    DiskBatch b = w->pending;
    w->pending = (DiskBatch){0};
    SDL_UnlockMutex(w->lock);
    return b;
}

static void subscribe(Watch *w, const char *path, bool recursive);

static void collect(uv_timer_t *timer)
{
    Watch *w = timer->data;
    DiskBatch b = {
        .files = calloc(w->count, sizeof(DiskFile)), .count = w->count, .names = w->names};
    if (!b.files) return;
    for (size_t i = 0; i < b.count; i++)
        if (w->paths[i]) b.files[i].data = SDL_LoadFile(w->paths[i], &b.files[i].size);
    SDL_LockMutex(w->lock);
    DiskBatch old = w->pending;
    b.names |= old.names;
    w->pending = b;
    SDL_UnlockMutex(w->lock);
    watch_release(old);
    w->names = false;
    SDL_Event wake = {.type = w->event};
    SDL_PushEvent(&wake);
}

static void changed(uv_fs_event_t *handle, const char *name, int events, int status)
{
    Watch *w = handle->data;
    bool rename = status < 0 || (events & UV_RENAME);
    if (name && status >= 0 && !(rename && w->root)) {
        const char *leaf = SDL_strrchr(name, '/');
        leaf = leaf ? leaf + 1 : name;
        const char *back = SDL_strrchr(leaf, '\\');
        if (back) leaf = back + 1;
        /* Markdown edits change Git colors even when no file was renamed. */
        if (w->root && (note_markdown(leaf) || !strcmp(leaf, ".gitignore") ||
                        !strcmp(leaf, "index") || !strcmp(leaf, "HEAD")))
            w->names = true;
        bool relevant = w->names;
        for (size_t i = 0; i < w->count; i++) {
            const char *path = w->paths[i];
            if (!path) continue;
            const char *base = strrchr(path, '/');
            if (!SDL_strcasecmp(base ? base + 1 : path, leaf)) {
                relevant = true;
                break;
            }
        }
        if (!relevant) return;
    }
    w->names |= rename;
    /* A continuous stream must not postpone refresh indefinitely. */
    if (!uv_is_active((uv_handle_t *)&w->timer)) uv_timer_start(&w->timer, collect, 120, 0);
}

static void subscribe(Watch *w, const char *path, bool recursive)
{
    if (!path) return;
    for (Folder *f = w->folders; f; f = f->next)
        if (!strcmp(f->path, path)) return;
    Folder *f = calloc(1, sizeof(*f));
    if (!f) return;
    f->path = SDL_strdup(path);
    if (!f->path || uv_fs_event_init(&w->loop, &f->handle)) {
        SDL_free(f->path);
        free(f);
        return;
    }
    f->next = w->folders;
    w->folders = f;
    f->handle.data = w;
    unsigned flags = 0;
#if defined(_WIN32) || defined(__APPLE__)
    if (recursive) flags = UV_FS_EVENT_RECURSIVE;
#endif
    int err = uv_fs_event_start(&f->handle, changed, path, flags);
    if (err) SDL_Log("Watch %s: %s", path, uv_strerror(err));
    if (!recursive || flags) return;
    uv_fs_t scan;
    if (uv_fs_scandir(&w->loop, &scan, path, 0, NULL) >= 0) {
        uv_dirent_t entry;
        while (!uv_fs_scandir_next(&scan, &entry)) {
            if (entry.type != UV_DIRENT_DIR || !strcmp(entry.name, ".git")) continue;
            char *child = note_join(path, strlen(path), entry.name);
            subscribe(w, child, true);
            free(child);
        }
    }
    uv_fs_req_cleanup(&scan);
}

static void shutdown_loop(uv_async_t *async)
{
    Watch *w = async->data;
    uv_close((uv_handle_t *)&w->timer, NULL);
    for (Folder *f = w->folders; f; f = f->next) uv_close((uv_handle_t *)&f->handle, NULL);
    uv_close((uv_handle_t *)async, NULL);
}

#ifdef __APPLE__
/* libuv 1.51 queues directory starts on its CF thread. Stopping a directory
   handle waits for that thread to rebuild the stream with the remaining
   subscriptions. Use one temporary registration per batch, off the UI thread.
   The handle stays alive on the monitor stack until uv_run drains its close. */
static int arm_directories(Watch *w, uv_fs_event_t *barrier)
{
    Folder *folder = w->folders;
    while (folder && !uv_is_active((uv_handle_t *)&folder->handle)) folder = folder->next;
    if (!folder) return UV_ENOENT;
    int err = uv_fs_event_init(&w->loop, barrier);
    if (err) return err;
    barrier->data = w;
    err = uv_fs_event_start(barrier, changed, folder->path, 0);
    if (!err) err = uv_fs_event_stop(barrier);
    uv_close((uv_handle_t *)barrier, NULL);
    return err;
}
#endif

static int monitor(void *arg)
{
    Watch *w = arg;
    subscribe(w, w->root, true);
    for (size_t i = 0; i < w->count; i++) {
        char *p = w->paths[i];
        char *slash = p ? strrchr(p, '/') : NULL;
        if (!slash) continue;
        char keep = slash[1];
        slash[1] = 0;
        subscribe(w, p, false);
        slash[1] = keep;
    }
#ifdef __APPLE__
    uv_fs_event_t barrier;
    int err = arm_directories(w, &barrier);
    if (err) SDL_Log("Directory registration: %s", uv_strerror(err));
    /* A tree entry can change before the first stream starts, too. */
    w->names = w->root != NULL;
#endif
    /* Reconcile writes between the initial read and directory registration. */
    collect(&w->timer);
    uv_run(&w->loop, UV_RUN_DEFAULT);
    return 0;
}

void watch_stop(Watch *w)
{
    if (!w) return;
    if (w->thread) {
        uv_async_send(&w->stop);
        SDL_WaitThread(w->thread, NULL);
        uv_loop_close(&w->loop);
    }
    while (w->folders) {
        Folder *f = w->folders;
        w->folders = f->next;
        SDL_free(f->path);
        free(f);
    }
    watch_release(w->pending);
    SDL_DestroyMutex(w->lock);
    for (size_t i = 0; i < w->count; i++) free(w->paths[i]);
    free(w->paths);
    SDL_free(w->root);
    free(w);
}

Watch *watch_start(const char *root, const char **paths, size_t count, Uint32 event)
{
    Watch *w = calloc(1, sizeof(*w));
    if (!w) return NULL;
    w->lock = SDL_CreateMutex();
    w->paths = calloc(count, sizeof(char *));
    w->event = event;
    if (root) w->root = SDL_strdup(root);
    if (!w->lock || !w->paths || uv_loop_init(&w->loop)) goto fail;
    w->count = count;
    for (size_t i = 0; i < count; i++)
        if (paths[i]) w->paths[i] = note_absolute(paths[i]);
    if (uv_async_init(&w->loop, &w->stop, shutdown_loop)) goto close_loop;
    uv_timer_init(&w->loop, &w->timer);
    w->stop.data = w->timer.data = w;
    w->thread = SDL_CreateThread(monitor, "disk", w);
    if (w->thread) return w;
    shutdown_loop(&w->stop);
    uv_run(&w->loop, UV_RUN_DEFAULT);
close_loop:
    uv_loop_close(&w->loop);
fail:
    watch_stop(w);
    return NULL;
}
