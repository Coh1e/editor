#pragma once
#include <stddef.h>
#include <stdbool.h>
#include "core/edit.h"

typedef struct {
    char *path, *text;
} Snapshot;

typedef struct {
    const char *path;
    char *context;
    size_t offset, line, begin;
    bool outgoing;
} Reference;

typedef struct IndexedNote IndexedNote;
typedef struct {
    IndexedNote **notes;
    size_t count;
    size_t parsed, reused, reads;
} XieLinkCache;

void relations_cache_free(XieLinkCache *cache);

typedef struct {
    const char *root, *focus;
    XieLinkCache *cache;
    char **items;
    size_t count, capacity;
    Snapshot *open;
    size_t opened;
    Reference *refs;
    size_t references, ref_capacity;
    bool both;
    int (*cancelled)(void *);
    void *owner;
    int (*load)(const char *, Edit *);
} Relations;

Snapshot *relations_snapshot(Relations *c, const char *path);
int relations_inventory(Relations *c);
int relations_scan(Relations *c);
