#pragma once
#include "core/edit.h"
#include "platform/notes.h"

typedef struct {
    char *path;
    xie_buffer disk;
    int exists, external, stamped;
    NoteStamp stamp;
} Storage;

int storage_load(Storage *s, Edit *e);
int storage_reload(Storage *s, Edit *e);
/* Zero-initialize before first use. Only a live conflict prompt owns a snapshot. */
typedef struct {
    const Storage *owner;
    xie_buffer bytes;
    int exists;
} StorageConflict;

/* 1 saved, 0 I/O error, -1 changed. Confirmation consumes its snapshot. */
int storage_save(Storage *s, Edit *e, StorageConflict *conflict);
int storage_confirm(Storage *s, Edit *e, StorageConflict *conflict);
void storage_cancel(StorageConflict *conflict);
