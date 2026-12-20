#pragma once
#include "core/syntax.h"
#include "project.h"

typedef struct {
    int index, dark;
    char paper[64], panel[64], status[64], accent[32], code[32], role[SYNTAX_COMMENT + 1][32];
} TermTheme;

const char *term_theme_name(int index);
void term_theme_set(TermTheme *t, int index);
void term_preferences_load(Project *p);
int term_preferences_save(const Project *before, const Project *after);
const char *term_math_name(int mode);
const char *term_mermaid_name(int mode);
const char *term_layout_name(int layout);
int term_updates_enabled(void);
char *term_preference_file(const char *name);
int term_save_choice(const char *filename, const char *value);
