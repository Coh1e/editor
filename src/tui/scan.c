#include "scan.h"
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>
#include "platform/worker.h"
#include "platform/notes.h"

struct Scan {
    Picker result;
    atomic_int cancelled;
    int ok, refreshing;
    Worker *worker;
    Changes *previous;
};

static int cancelled(void *owner)
{
    Scan *job = owner;
    return atomic_load(&job->cancelled);
}

static void run(void *owner)
{
    Scan *job = owner;
    changes_close(job->previous);
    job->previous = NULL;
    if (!cancelled(job)) job->ok = picker_scan(&job->result, cancelled, job);
}

static void release(Scan *job)
{
    if (!job) return;
    changes_close(job->previous);
    picker_free(&job->result);
    free(job);
}

static int launch(Scans *q)
{
    Scan *job = q->pending;
    q->pending = NULL;
    job->worker = job->result.kind == WIKI || job->result.kind == TARGETS
                      ? worker_start(run, job)
                      : worker_start_watch(run, job);
    if (!job->worker) {
        release(job);
        return 0;
    }
    q->running = job;
    return 1;
}

void scan_cancel(Scans *q)
{
    if (q->running) atomic_store(&q->running->cancelled, 1);
    release(q->pending);
    q->pending = NULL;
}

#ifdef __linux__
static void close_watch(void *watch)
{
    changes_close(watch);
}
#endif

static void retire_watch(Scans *q, Picker *list)
{
#ifdef __linux__
    /* Closing the final inotify descriptor can stall for a scheduler
       grace period. Only the detached subscription crosses threads.
       Keep at most one cleanup worker, including its completion pipe. */
    if (list->changes) {
        worker_join(q->closing);
        q->closing = worker_start(close_watch, list->changes);
        if (q->closing) list->changes = NULL;
    }
#else
    (void)q;
    (void)list;
#endif
}

void scan_close(Scans *q, Picker *list)
{
    scan_cancel(q);
    retire_watch(q, list);
    picker_free(list);
}

void scan_dismiss(Scans *q, Picker *list)
{
    if (list->kind != WIKI) return;
    scan_cancel(q);
    picker_free(list);
}

/* A prefix owns one inventory request. Typing more characters only filters
   that result. Changing the target before # invalidates the whole request. */
int scan_complete(Scans *q, Picker *list, Tabs *tabs, int code)
{
    Edit *doc = &tabs->active->doc;
    size_t begin;
    if (code || tabs->active->mode == VIEW_PREVIEW || !completion_prefix(doc, &begin)) {
        scan_dismiss(q, list);
        return 1;
    }
    const char *text = doc->text.data, *name = text + begin;
    const char *hash = memchr(name, '#', doc->caret - begin);
    size_t len = hash ? (size_t)(hash - name) : 0;
    if (list->kind != WIKI || (!hash != !list->query) ||
        (hash && (strlen(list->query) != len || memcmp(list->query, name, len)))) {
        scan_cancel(q);
        picker_free(list);
        list->kind = WIKI;
        Scan *job = calloc(1, sizeof *job);
        if (!job) goto fail;
        q->pending = job;
        atomic_init(&job->cancelled, 0);
        Picker *result = &job->result;
        result->kind = WIKI;
        result->root = tabs_root(tabs);
        if (!result->root) goto fail;
        if (hash) {
            list->query = malloc(len + 1);
            if (!list->query) goto fail;
            memcpy(list->query, name, len);
            list->query[len] = 0;
            result->query = note_join("", 0, list->query);
            if (!result->query) goto fail;
        }
        if (!picker_snapshot(result, tabs)) goto fail;
        list->loading = 1;
        if (!q->running && !launch(q)) goto fail;
    }
    if (list->loading) return 1;
    Completion *c = &list->completion;
    c->start = hash ? (size_t)(hash - text) + 1 : begin;
    size_t n = doc->caret - c->start;
    char *query = malloc(n + 1);
    if (!query) goto fail;
    memcpy(query, text + c->start, n);
    query[n] = 0;
    int ok = completion_filter(c, query, hash != NULL);
    free(query);
    if (ok) return 1;
fail:
    scan_dismiss(q, list);
    return 0;
}

int scan_targets(Scans *q, Picker *list, Tabs *tabs, WikiLookup lookup)
{
    scan_cancel(q);
    picker_free(list);
    list->kind = TARGETS;
    Scan *job = calloc(1, sizeof *job);
    if (!job) {
        free(lookup.path);
        free(lookup.anchor);
        return 0;
    }
    atomic_init(&job->cancelled, 0);
    job->result.kind = TARGETS;
    job->result.lookup = lookup;
    job->result.root = tabs_root(tabs);
    if (!job->result.root || !picker_snapshot(&job->result, tabs)) {
        release(job);
        return 0;
    }
    q->pending = job;
    list->loading = 1;
    return q->running || launch(q);
}

static int schedule(Scans *q, Picker *list, Tabs *tabs, int kind, int refreshing, const char *query)
{
    Scan *job = calloc(1, sizeof *job);
    Changes *previous = list->changes;
    list->changes = NULL;
    if (!job) {
        changes_close(previous);
        return 0;
    }
    job->previous = previous;
    atomic_init(&job->cancelled, 0);
    job->refreshing = refreshing;
    if (!picker_prepare(&job->result, tabs, kind, list->root)) {
        release(job);
        return 0;
    }
    if (kind == PROJECT || kind == PATHS) {
        job->result.full_line = list->full_line;
        job->result.query = note_join("", 0, query);
        if (!job->result.query || !list->owners) {
            release(job);
            return 0;
        }
        job->result.owners = list->owners;
        ++*list->owners;
        job->result.links.open = list->links.open;
        job->result.links.opened = list->links.opened;
    } else if (!picker_snapshot(&job->result, tabs)) {
        release(job);
        return 0;
    }
    job->result.links.cache = &q->cache;
    q->pending = job;
    list->loading = 1;
    if (q->running || launch(q)) return 1;
    list->loading = 0;
    return 0;
}

int scan_start(Scans *q, Picker *list, Tabs *tabs, int kind, const char *root)
{
    scan_cancel(q);
    retire_watch(q, list);
    if (!picker_prepare(list, tabs, kind, root)) return 0;
    if (kind == PROJECT || kind == PATHS) return picker_snapshot(list, tabs);
    return kind > GRAPH || schedule(q, list, tabs, kind, 0, NULL);
}

int scan_directory(Scans *q, Picker *list, Tabs *tabs, int parent)
{
    char *up = parent ? picker_parent_path(list) : NULL;
    const char *root = up;
    if (!parent && list->selected < list->visible) {
        Choice c = list->items[list->rows[list->selected]];
        if (c.folder) root = c.path;
    }
    if (!root) return 0;
    Picker next = {0};
    int ok = scan_start(q, &next, tabs, FILES, root);
    free(up);
    if (!ok) {
        picker_free(&next);
        return -1;
    }
    if (parent) {
        next.return_path = list->root;
        list->root = NULL;
    }
    retire_watch(q, list);
    picker_free(list);
    *list = next;
    return 1;
}

int scan_refresh(Scans *q, Picker *list, Tabs *tabs, const char *query)
{
    /* One-shot handles stay signalled until retired. The replacement scan
       subscribes before enumerating, so writes in the gap are visible too. */
    if (list->kind == PROJECT || list->kind == PATHS) {
        scan_cancel(q);
        list->visible = list->selected = list->first = list->matches = 0;
        list->loading = list->truncated = list->incomplete = 0;
        if (!*query) {
            retire_watch(q, list);
            changes_close(list->changes);
            list->changes = NULL;
            return 1;
        }
        return schedule(q, list, tabs, list->kind, 0, query);
    }
    return schedule(q, list, tabs, list->kind, 1, NULL);
}

intptr_t scan_event(Scans *q)
{
    return q->running ? worker_event(q->running->worker) : -1;
}

static Scan *join(Scans *q)
{
    Scan *job = q->running;
    changes_collect(job->worker, &job->result.changes);
    q->running = NULL;
    return job;
}

int scan_finish(Scans *q, Picker *list, Tabs *tabs, const char *query)
{
    Scan *job = join(q);
    int ok = 1;
    /* Cancellation invalidates even a completed but unpublished result.
       Only the latest modal request can bind its snapshot to live tabs. */
    if (!cancelled(job)) {
        ok = job->ok;
        if (job->refreshing && (!ok || job->result.incomplete)) {
            list->changes = job->result.changes;
            job->result.changes = NULL;
            list->loading = 0;
            list->incomplete = 1;
            ok = 1;
        } else if (ok) {
            job->result.kind = list->kind;
            picker_bind(&job->result, tabs);
            picker_filter(&job->result, query);
            picker_restore(&job->result, list);
            if (list->return_path) {
                Picker *p = &job->result;
                for (size_t i = 0; i < p->visible; i++)
                    if (!strcmp(p->items[p->rows[i]].path, list->return_path)) p->selected = i;
            }
            picker_free(list);
            *list = job->result;
            job->result = (Picker){0};
        }
    }
    retire_watch(q, &job->result);
    release(job);
    return q->pending ? launch(q) : ok;
}

void scan_free(Scans *q)
{
    scan_cancel(q);
    if (q->running) release(join(q));
    worker_join(q->closing);
    q->closing = NULL;
    relations_cache_free(&q->cache);
}
