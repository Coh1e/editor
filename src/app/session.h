#pragma once
#include <stdbool.h>
#include "core/view.h"

typedef struct {
    char *path;
    size_t anchor, caret, first;
    ViewMode mode;
} SessionTab;

typedef struct {
    SessionTab *tabs;
    size_t count, current;
    int width, tree_width, text_width, formula_mode;
    bool tree, full_line, right, numbers, blank, compact;
} Session;

void session_free(Session *s);
char *session_file(const char *directory, const char *root);
bool session_save(const char *file, const char *root, const Session *s);
bool session_load(const char *file, const char *root, Session *s);
