#pragma once
#include "tabs.h"
#include "platform/worker.h"
#include "platform/changes.h"

typedef struct ReloadFile ReloadFile;

typedef struct {
    Worker *worker;
    Changes *changes, *next;
    ReloadFile *files;
    size_t revision, count;
} Reload;

int reload_start(Reload *r, const Tabs *tabs, int force);
intptr_t reload_event(const Reload *r);
/* Reports whether the active document was replaced. */
int reload_finish(Reload *r, Tabs *tabs);
void reload_free(Reload *r);
