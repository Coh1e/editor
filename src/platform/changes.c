#include "changes.h"
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#elif defined(__linux__)
#include <sys/inotify.h>
#include <sys/vfs.h>
#include <unistd.h>
#elif defined(__APPLE__)
#include "core/grow.h"
#include <fcntl.h>
#include <sys/event.h>
#include <unistd.h>
#endif

#ifdef _WIN32
typedef struct Subscription {
    HANDLE directory, wait;
    struct Subscription *next;
} Subscription;

static HANDLE subscribe(const char *root, int recursive)
{
    HANDLE handle = INVALID_HANDLE_VALUE;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, root, -1, NULL, 0);
    wchar_t *wide = n ? calloc((size_t)n, sizeof *wide) : NULL;
    if (wide && MultiByteToWideChar(CP_UTF8, 0, root, -1, wide, n)) {
        for (int i = 0; i < n; i++)
            if (wide[i] == '/') wide[i] = L'\\';
        handle = FindFirstChangeNotificationW(
            wide, recursive,
            FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE);
    }
    free(wide);
    return handle;
}

static VOID CALLBACK changed(void *context, BOOLEAN timeout)
{
    (void)timeout;
    SetEvent((HANDLE)context);
}
#endif

struct Changes {
    intptr_t event;
    int partial;
#ifdef _WIN32
    int group;
    Worker *owner;
    Subscription *subscriptions;
#endif
#ifdef __APPLE__
    int *files;
    size_t count, capacity;
#endif
};

void changes_include(Changes *c, const char *path, int folder)
{
    if (!c || c->event == -1) return;
#if defined(_WIN32)
    if (!c->group || !folder) return;
    Subscription *s = calloc(1, sizeof *s);
    if (!s) {
        c->partial = 1;
        return;
    }
    s->directory = subscribe(path, 0);
    if (s->directory == INVALID_HANDLE_VALUE ||
        !RegisterWaitForSingleObject(&s->wait, s->directory, changed, (HANDLE)c->event, INFINITE,
                                     WT_EXECUTEONLYONCE)) {
        if (s->directory != INVALID_HANDLE_VALUE) FindCloseChangeNotification(s->directory);
        free(s);
        c->partial = 1;
        return;
    }
    s->next = c->subscriptions;
    c->subscriptions = s;
#elif defined(__linux__)
    if (!folder) return;
    struct statfs fs;
    if (!statfs(path, &fs) && fs.f_type == 0x01021997) c->partial = 1;
    uint32_t flags = IN_CLOSE_WRITE | IN_CREATE | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF |
                     IN_MOVED_FROM | IN_MOVED_TO | IN_ONLYDIR | IN_DONT_FOLLOW;
    if (inotify_add_watch((int)c->event, path, flags) < 0) c->partial = 1;
#elif defined(__APPLE__)
    (void)folder;
    if (xie_grow((void **)&c->files, &c->capacity, c->count + 1, sizeof(int))) {
        c->partial = 1;
        return;
    }
    int fd = open(path, O_EVTONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) {
        c->partial = 1;
        return;
    }
    struct kevent change;
    EV_SET(&change, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
           NOTE_DELETE | NOTE_RENAME | NOTE_WRITE | NOTE_EXTEND | NOTE_REVOKE, 0, NULL);
    if (kevent((int)c->event, &change, 1, NULL, 0, NULL) < 0) {
        close(fd);
        c->partial = 1;
    } else
        c->files[c->count++] = fd;
#else
    (void)path;
    (void)folder;
#endif
}

Changes *changes_open(const char *root, int recursive)
{
    Changes *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->event = -1;
#ifdef _WIN32
    if (root)
        c->event = (intptr_t)subscribe(root, recursive);
    else {
        c->group = 1;
        HANDLE signal = CreateEventW(NULL, TRUE, FALSE, NULL);
        if (signal) c->event = (intptr_t)signal;
    }
#else
    (void)recursive;
#if defined(__linux__)
    c->event = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
#elif defined(__APPLE__)
    c->event = kqueue();
#endif
    if (root) changes_include(c, root, 1);
#endif
    return c;
}

Changes *changes_group(void)
{
    return changes_open(NULL, 0);
}

intptr_t changes_event(const Changes *c)
{
    return c ? c->event : -1;
}

int changes_partial(const Changes *c)
{
    return !c || c->event == -1 || c->partial;
}

void changes_collect(Worker *worker, Changes **result)
{
    Worker *owner = worker_collect_watch(worker);
#ifdef _WIN32
    if (*result && (*result)->event != -1) {
        (*result)->owner = owner;
        return;
    }
#else
    (void)result;
#endif
    worker_join(owner);
}

void changes_close(Changes *c)
{
    if (!c) return;
#ifdef _WIN32
    while (c->subscriptions) {
        Subscription *s = c->subscriptions;
        c->subscriptions = s->next;
        UnregisterWaitEx(s->wait, INVALID_HANDLE_VALUE);
        FindCloseChangeNotification(s->directory);
        free(s);
    }
    if (c->event != -1) {
        if (c->group)
            CloseHandle((HANDLE)c->event);
        else
            FindCloseChangeNotification((HANDLE)c->event);
    }
    worker_join(c->owner);
#elif defined(__linux__) || defined(__APPLE__)
    if (c->event != -1) close((int)c->event);
#ifdef __APPLE__
    for (size_t i = 0; i < c->count; i++) close(c->files[i]);
    free(c->files);
#endif
#endif
    free(c);
}
