#pragma once
#include "app/tree.h"
#include "platform/changes.h"
#include "tabs.h"

typedef struct TreeJob TreeJob;
typedef struct {
    Tree tree;
    Changes *watch;
    TreeJob *job;
    size_t revision;
    int failed, pending, reveal;
} Sidebar;

void sidebar_hide(Sidebar *s);
void sidebar_close(Sidebar *s);
void sidebar_sync(Sidebar *s, Tabs *tabs, int refresh);
intptr_t sidebar_event(Sidebar *s);
void sidebar_finish(Sidebar *s, Tabs *tabs);
