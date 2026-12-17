#pragma once
#include <SDL3/SDL.h>

typedef struct Watch Watch;
typedef struct {
    void *data;
    size_t size;
} DiskFile;

typedef struct {
    DiskFile *files;
    size_t count;
    bool names;
} DiskBatch;

Watch *watch_start(const char *root, const char **paths, size_t count, Uint32 event);
DiskBatch watch_take(Watch *w);
void watch_release(DiskBatch batch);
void watch_stop(Watch *w);
