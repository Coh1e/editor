#pragma once
#include <SDL3_ttf/SDL_ttf.h>
#include "core/view.h"

typedef struct {
    size_t begin, end, logical_end;
    int x;
} GridSpan;

typedef struct {
    int x, width, natural, full;
    GridSpan *spans;
    size_t count, capacity;
    xie_align align;
} GridCell;

typedef struct {
    GridCell *cells;
    size_t columns, height, header, last;
    size_t math_begin, math_end;
    int natural;
} GridRow;

typedef struct {
    GridRow *rows;
    size_t count;
} Grid;

void grid_free(Grid *g);
bool grid_build(Grid *g, const View *v, TTF_Font *font, TTF_Font *bold, int space, bool compact);
int grid_align(xie_align align, int room, int width);
size_t grid_part(const GridRow *r, size_t pos);
