#pragma once

#include <stdbool.h>
#include "core/edit.h"
#include "core/reader.h"

typedef struct {
    const char *value;
    int score;
} Suggestion;

typedef struct {
    bool active, refresh, prepared;
    size_t start, selected, count, capacity;
    Suggestion *items;
    char **names;
    size_t note_count;
    ReaderOutline outline;
    char *target;
} Completion;

typedef struct {
    const char *root;
    char **items;
    size_t count;
} CompletionFiles;

int catalog_match(const char *path, const char *query);
void completion_clear(Completion *c);
bool completion_prefix(const Edit *e, size_t *start);
bool completion_prepare(Completion *c, CompletionFiles *files, const char *source);
const char *completion_target(const CompletionFiles *files, const char *source, char *query);
bool completion_headings(Completion *c, const char *target, const char *buffer, size_t len);
bool completion_filter(Completion *c, const char *query, bool headings);
bool completion_insert(Completion *c, Edit *e, unsigned long long now);
size_t heading_offset(const Edit *e, const char *name);
