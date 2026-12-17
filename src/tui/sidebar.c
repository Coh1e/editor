#include "sidebar.h"
#include "core/grow.h"
#include "platform/notes.h"
#include "platform/worker.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

struct TreeJob {
    Worker *worker;
    Tree next;
    Changes *watch, *previous;
    atomic_int cancelled;
    int ok;
};

static int skip(const char *path, void *owner)
{
    TreeJob *job = owner;
    if (atomic_load(&job->cancelled)) return -1;
    return repository_state(job->next.files.repository, path) == NOTE_IGNORED;
}

static void enter(const char *path, void *owner)
{
    TreeJob *job = owner;
    changes_include(job->watch, path, 1);
}

static int collect(const char *path, void *owner)
{
    TreeJob *job = owner;
    TreeFiles *f = &job->next.files;
    if (atomic_load(&job->cancelled) ||
        xie_grow((void **)&f->items, &f->capacity, f->count + 1, sizeof *f->items))
        return -1;
    char *copy = note_join("", 0, path);
    if (!copy) return -1;
    f->items[f->count++] = copy;
    changes_include(job->watch, path, 0);
    return 0;
}

static void scan(void *owner)
{
    TreeJob *job = owner;
    TreeFiles *f = &job->next.files;
    job->watch = changes_open(f->root, 1);
    changes_close(job->previous);
    job->previous = NULL;
    if (atomic_load(&job->cancelled)) return;
    f->repository = repository_read(f->root);
    job->ok = !note_scan_observed(f->root, collect, skip, enter, job) &&
              !atomic_load(&job->cancelled) && tree_build(&job->next, NULL);
}

static void release(TreeJob *job)
{
    changes_close(job->previous);
    changes_close(job->watch);
    tree_free(&job->next);
    free(job);
}

/* Retire the worker on its completion event, not on the hide keystroke. */
void sidebar_hide(Sidebar *s)
{
    if (s->job) atomic_store(&s->job->cancelled, 1);
    changes_close(s->watch);
    s->watch = NULL;
    tree_free(&s->tree);
    s->pending = s->failed = s->reveal = 0;
}

void sidebar_close(Sidebar *s)
{
    if (s->job) {
        atomic_store(&s->job->cancelled, 1);
        worker_join(s->job->worker);
        release(s->job);
    }
    changes_close(s->watch);
    tree_free(&s->tree);
    *s = (Sidebar){0};
}

intptr_t sidebar_event(Sidebar *s)
{
    return s->job ? worker_event(s->job->worker) : changes_event(s->watch);
}

void sidebar_sync(Sidebar *s, Tabs *tabs, int refresh)
{
    if (!refresh && (s->tree.ready || s->job || s->failed) && s->revision == tabs->revision) return;
    if (s->revision != tabs->revision) s->reveal = 1;
    s->revision = tabs->revision;
    char *root = tabs_root(tabs);
    if (s->job) {
        if (!root || strcmp(root, s->job->next.files.root)) {
            atomic_store(&s->job->cancelled, 1);
            tree_free(&s->tree);
        }
        s->pending |= refresh;
        free(root);
        return;
    }
    if (s->tree.ready && root && !strcmp(root, s->tree.files.root)) {
        if (!refresh) {
            tree_reveal(&s->tree, tabs->active->file.path);
            s->reveal = 0;
            free(root);
            return;
        }
    } else
        tree_free(&s->tree);
    TreeJob *job = root ? calloc(1, sizeof *job) : NULL;
    if (!job) {
        changes_close(s->watch);
        s->watch = NULL;
        free(root);
        s->failed = 1;
        return;
    }
    job->previous = s->watch;
    s->watch = NULL;
    atomic_init(&job->cancelled, 0);
    job->next.files.root = root;
    job->worker = worker_start_watch(scan, job);
    if (!job->worker) {
        release(job);
        s->failed = 1;
        return;
    }
    s->job = job;
}

void sidebar_finish(Sidebar *s, Tabs *tabs)
{
    TreeJob *job = s->job;
    if (!job) {
        sidebar_sync(s, tabs, 1);
        return;
    }
    changes_collect(job->worker, &job->watch);
    s->job = NULL;
    char *root = tabs_root(tabs);
    int retry =
        s->pending || atomic_load(&job->cancelled) || (root && strcmp(root, job->next.files.root));
    free(root);
    s->pending = 0;
    if (!retry) {
        s->watch = job->watch;
        job->watch = NULL;
        s->failed = !job->ok;
        if (job->ok) {
            if (!s->reveal) tree_reveal(&job->next, tabs->active->file.path);
            if (s->tree.ready)
                tree_replace(&s->tree, &job->next);
            else {
                s->tree = job->next;
                job->next = (Tree){0};
            }
            /* Merging a refresh restores the previous selection and collapsed
               folders. Navigation while scanning must take precedence. */
            if (s->reveal) tree_reveal(&s->tree, tabs->active->file.path);
            s->reveal = 0;
        }
    }
    release(job);
    if (retry) sidebar_sync(s, tabs, 1);
}
