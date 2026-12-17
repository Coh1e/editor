#pragma once
#include "store.h"
#include "core/view.h"
#include "core/navigation.h"

typedef struct {
    Edit doc;
    Folds folds;
    Storage file;
    ViewMode mode;
    size_t first;
    uint64_t layout_id; /* Cleared when a background reload replaces doc. */
    char *query;
    int show_matches, from_stdin;
    int preview_edit;
    size_t entry_anchor, entry_caret, entry_first;
} Buffer;

typedef struct {
    Buffer **items, *active, *alternate;
    Visit *trail;
    char *root;
    size_t count, capacity, visits, trail_capacity, current;
    size_t revision;
} Tabs;

static inline const char *buffer_name(const Buffer *b)
{
    return b && b->from_stdin ? "<stdin>" : "Untitled";
}

void buffer_checkpoint(Buffer *b);
int buffer_return(Buffer *b, int discard);
void tabs_free(Tabs *t);
int tabs_set_root(Tabs *t, const char *path);
char *tabs_root(const Tabs *t);
char *tabs_path(const Tabs *t, const char *path);
size_t tabs_index(const Tabs *t);
Buffer *tabs_find(const Tabs *t, const char *path);
int tabs_open(Tabs *t, const char *path, ViewMode mode);
int tabs_restore(Tabs *t, const char *path, ViewMode mode);
int tabs_tree_open(Tabs *t, const char *path, int keep);
int tabs_reference(Tabs *t, const char *path, size_t begin, const char *excerpt, size_t offset);
int tabs_visit(Tabs *t, Buffer *target);
int tabs_history(Tabs *t, int forward);
int tabs_jump(Tabs *t, size_t target);
void tabs_close(Tabs *t);
typedef struct {
    char *path, *anchor;
} WikiLookup;

const char *tabs_heading(Tabs *t, char *anchor, int local);
const char *tabs_follow(Tabs *t, const ViewLine *line, size_t cursor, WikiLookup *lookup);
