#pragma once
#include <SDL3/SDL.h>
#include "core/syntax.h"

typedef struct {
    SDL_Color paper, ink, accent, panel, code, border, muted, selected, mark;
    SDL_Color syntax[SYNTAX_COMMENT + 1];
    int index;
    bool dark;
} Theme;

int theme_count(void);
const char *theme_name(int index);
int theme_find(const char *name);
Theme theme_get(int index);
bool theme_save(int index);
void theme_restore(void (*ready)(int index));
