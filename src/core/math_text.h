#pragma once
#include "core/view.h"

typedef struct MathMacros MathMacros;
void math_macros_free(MathMacros *m);
int math_definitions_only(const char *s, size_t n);
int math_collect(View *v, const Edit *doc, ViewMode mode, MathMacros **macros);
int math_build(View *v, const Edit *doc, ViewMode mode, MathMacros **macros);
int math_expand(const MathMacros *m, const char *s, size_t n, xie_buffer *out);
int math_macro_call(const char *s, size_t end, size_t from, size_t *at, InlineView *result);

size_t math_text(const char *src, size_t length, InlineView *out);
int math_blocks(View *v, const char *src);
int math_convert(const char *src, size_t start, size_t end, InlineView *out);
int math_grid(ViewLine *lines, size_t count, const char *src);
int math_grid_line(const ViewLine *line);
int math_grid_inline(const char *src, size_t length, InlineView *out);
