#pragma once

#include "edit.h"

typedef enum { VIM_NORMAL, VIM_INSERT, VIM_VISUAL, VIM_LINES } VimMode;
typedef enum {
    VIM_OK,
    VIM_CHANGED,
    VIM_YANKED,
    VIM_DELETED,
    VIM_ERROR,
    VIM_READONLY,
    VIM_SEARCH,
    VIM_NEXT,
    VIM_PREVIOUS,
    VIM_COMMAND,
    VIM_LINK
} VimResult;

typedef struct {
    VimMode mode;
    size_t origin, cursor, column;
    unsigned count, repeat;
    char op;
    int g, vertical, linewise;
    char *reg;
} Vim;

void vim_reset(Vim *v);
void vim_free(Vim *v);
size_t vim_cursor(const Vim *v, const Edit *e);
VimResult vim_key(Vim *v, Edit *e, int key, int readonly, unsigned long long now);
