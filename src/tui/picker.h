#pragma once
#include "tabs.h"
#include "platform/changes.h"
#include "platform/repository.h"
#include "core/reader.h"
#include "app/relations.h"
#include "app/completion.h"

enum {
    FILES,
    QUICK,
    BACKLINKS,
    LINKS,
    GRAPH,
    PROJECT,
    PATHS,
    TARGETS,
    OPEN_TABS,
    SHORTCUTS,
    HEADINGS,
    ANCHORS,
    WIKI
};

typedef struct {
    char *path;
    Buffer *tab;
    size_t heading;
    int folder, open_match;
    NoteState state;
    char *label;
    size_t incoming, outgoing;
    char *excerpt;
    size_t pan, hit, hit_end; /* UTF-8 byte offsets in label, independent of source offsets. */
    int manual_pan;
    size_t begin, offset;
} Choice;

typedef struct {
    Changes *changes;
    Repository *repo;
    char *return_path;
    Completion completion;
    char *self;
    WikiLookup lookup;
    ReaderOutline outline;
    Relations links;
    Choice *items;
    size_t count, capacity, *rows, visible, selected, first;
    char *root;
    int kind, incomplete, loading, tab_commands;
    size_t pinned;
    size_t *owners;
    char *query;
    size_t matches;
    int truncated, full_line, shortened;
    size_t preview_bytes;
} Picker;

void picker_free(Picker *p);
int picker_open(Picker *p, Tabs *tabs, int kind, const char *root);
int picker_prepare(Picker *p, Tabs *tabs, int kind, const char *root);
int picker_snapshot(Picker *p, Tabs *tabs);
int picker_scan(Picker *p, int (*cancelled)(void *), void *owner);
void picker_bind(Picker *p, Tabs *tabs);
void picker_filter(Picker *p, const char *query);
void picker_restore(Picker *next, const Picker *old);
const char *picker_label(const Picker *p, size_t row);
int picker_enter(Picker *p, Tabs *tabs);
char *picker_parent_path(const Picker *p);
