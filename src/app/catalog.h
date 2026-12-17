#pragma once

#include <SDL3/SDL.h>
#include "platform/repository.h"

#include "relations.h"
#include "core/search_pattern.h"

typedef struct {
    const char *path;
    char *preview;
    size_t line, offset, begin, count;
    size_t pan;
    bool manual_pan, shortened;
} SearchHit;

typedef struct {
    char *query;
    SearchHit *hits;
    SearchPattern pattern;
    size_t count, capacity, matches, skipped;
    size_t preview_bytes, next_file;
    bool paths, sensitive, truncated, shortened;
} Search;

typedef struct {
    SDL_Thread *worker;
    SDL_ThreadFunction pending;
    SDL_AtomicInt cancelled, done;
    char *root, *target;
    Repository *repository;
    char **items;
    size_t count, capacity;
    int status;
    Snapshot *open;
    size_t opened;
    Reference *refs;
    size_t references, ref_capacity;
    char *focus;
    bool both;
    Search search;
    XieLinkCache cache;
} Catalog;

bool catalog_start(Catalog *catalog, const char *file, const char *root, Snapshot *open,
                   size_t count, bool both);
/* Resolve a bare Wiki filename without building the entire switcher. */
bool catalog_lookup(Catalog *catalog, const char *file, const char *root, const char *name);
int catalog_relations(Catalog *catalog);
int catalog_inventory(Catalog *catalog);
Snapshot *catalog_snapshot(Catalog *catalog, const char *path);
bool search_update(Catalog *catalog, const char *query, bool paths);
void search_free(Search *search);
bool catalog_poll(Catalog *catalog);
bool catalog_launch(Catalog *catalog, SDL_ThreadFunction fn, const char *name);
bool catalog_busy(const Catalog *catalog);
void catalog_free(Catalog *catalog);
