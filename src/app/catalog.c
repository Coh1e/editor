#include "catalog.h"

#include <stdlib.h>
#include <string.h>

#include "core/grow.h"
#include "platform/notes.h"

static int append_path(const char *path, void *context)
{
    Catalog *c = context;
    if (SDL_GetAtomicInt(&c->cancelled)) return -1;
    if (xie_grow((void **)&c->items, &c->capacity, c->count + 1, sizeof(*c->items))) return -1;
    char *copy = note_join("", 0, path);
    if (!copy) return -1;
    c->items[c->count++] = copy;
    return 0;
}

static int ignored(const char *path, void *context)
{
    Catalog *c = context;
    return repository_state(c->repository, path) == NOTE_IGNORED;
}

static int cancelled(void *owner)
{
    Catalog *c = owner;
    return SDL_GetAtomicInt(&c->cancelled);
}

static Relations relation_view(Catalog *c)
{
    return (Relations){.root = c->root,
                       .focus = c->focus,
                       .items = c->items,
                       .count = c->count,
                       .capacity = c->capacity,
                       .open = c->open,
                       .opened = c->opened,
                       .refs = c->refs,
                       .references = c->references,
                       .ref_capacity = c->ref_capacity,
                       .both = c->both,
                       .cancelled = cancelled,
                       .owner = c,

                       .cache = &c->cache};
}

Snapshot *catalog_snapshot(Catalog *c, const char *path)
{
    Relations view = relation_view(c);
    return relations_snapshot(&view, path);
}

int catalog_inventory(Catalog *c)
{
    Relations view = relation_view(c);
    int result = relations_inventory(&view);
    c->items = view.items;
    c->count = view.count;
    c->capacity = view.capacity;
    return result;
}

int catalog_relations(Catalog *c)
{
    Relations view = relation_view(c);
    int result = relations_scan(&view);
    c->refs = view.refs;
    c->references = view.references;
    c->ref_capacity = view.ref_capacity;
    return result;
}

static int lookup_file(const char *path, void *context)
{
    Catalog *c = context;
    if (cancelled(c)) return -1;
    const char *leaf = strrchr(path, '/');
    if (!leaf || SDL_strcasecmp(leaf + 1, c->target) || repository_prune(c->repository, path, 0))
        return 0;
    return append_path(path, c);
}

static int lookup_directory(const char *path, void *context)
{
    Catalog *c = context;
    if (cancelled(c)) return -1;
    if (repository_prune(c->repository, path, 1)) return 0;
    return note_list(path, lookup_file, lookup_directory, c);
}

static int SDLCALL lookup(void *context)
{
    Catalog *c = context;
    c->repository = repository_probe(c->root);
    c->status = note_list(c->root, lookup_file, lookup_directory, c);
    repository_free(c->repository);
    c->repository = NULL;
    SDL_SetAtomicInt(&c->done, 1);
    return 0;
}

static int SDLCALL collect(void *context)
{
    Catalog *c = context;
    c->repository = repository_read(c->root);
    c->status = note_scan_filtered(c->root, append_path, ignored, c);
    if (c->open && catalog_inventory(c)) c->status = -1;
    if (c->focus && catalog_relations(c)) c->status = -1;
    SDL_SetAtomicInt(&c->done, 1);
    return 0;
}

static void clear_catalog(Catalog *c, bool keep_cache)
{
    if (c->worker) {
        SDL_SetAtomicInt(&c->cancelled, 1);
        SDL_WaitThread(c->worker, NULL);
    }
    for (size_t i = 0; i < c->count; i++) free(c->items[i]);
    free(c->items);
    free(c->root);
    SDL_free(c->target);
    repository_free(c->repository);
    free(c->focus);
    for (size_t i = 0; i < c->opened; i++) {
        free(c->open[i].path);
        SDL_free(c->open[i].text);
    }
    free(c->open);
    for (size_t i = 0; i < c->references; i++) free(c->refs[i].context);
    free(c->refs);
    search_free(&c->search);
    if (!keep_cache) relations_cache_free(&c->cache);
    *c = (Catalog){.cache = c->cache};
}

void catalog_free(Catalog *c)
{
    clear_catalog(c, false);
}

bool catalog_start(Catalog *c, const char *file, const char *root, Snapshot *open, size_t count,
                   bool both)
{
    clear_catalog(c, true);
    c->open = open;
    c->opened = count;
    c->both = both;
    if (open && file && !(c->focus = note_absolute(file))) return false;
    c->root = root ? note_absolute(root) : note_root(file);
    if (!c->root) return false;
    if (catalog_launch(c, collect, "xie-files")) return true;
    c->status = -1;
    return false;
}

bool catalog_lookup(Catalog *c, const char *file, const char *root, const char *name)
{
    clear_catalog(c, true);
    c->root = root ? note_absolute(root) : note_root(file);
    c->target = SDL_strdup(name);
    if (c->root && c->target && catalog_launch(c, lookup, "xie-wiki")) return true;
    c->status = -1;
    return false;
}

bool catalog_busy(const Catalog *c)
{
    return c->worker || c->pending;
}

bool catalog_launch(Catalog *c, SDL_ThreadFunction fn, const char *name)
{
#ifdef __EMSCRIPTEN__
    (void)name;
    c->pending = fn;
    return true;
#else
    c->worker = SDL_CreateThread(fn, name, c);
    return c->worker != NULL;
#endif
}

/* Only the worker touches the array until the join publishes the result. */
bool catalog_poll(Catalog *c)
{
    if (c->pending) {
        SDL_ThreadFunction fn = c->pending;
        c->pending = NULL;
        fn(c);
        /* A browser search can yield to the frame loop between files. */
        return !c->pending;
    }
    if (!c->worker || !SDL_GetAtomicInt(&c->done)) return false;
    SDL_WaitThread(c->worker, NULL);
    c->worker = NULL;
    return true;
}
