#pragma once
#include "core/view.h"

typedef struct {
    size_t begin, end;
    int x, ellipsis; /* Absolute table column, zero when unabridged. */
} CellSpan;

typedef struct {
    CellSpan single, *spans;
    size_t count, capacity, right;
} TableCell;

typedef struct {
    int x, width;
    xie_align align;
} TableColumn;

typedef struct {
    TableCell *cells;
    size_t count, height;
} TableLine;

typedef struct {
    TableColumn *cols, *natural;
    TableLine *lines;
    size_t count, first, last;
    int width, natural_width, compact, collapsed, truncated;
} TuiTable;

#include "core/text_cells.h"
int table_build(TuiTable *t, const View *view, size_t first, int space);
void table_free(TuiTable *t);
CellSpan table_full_cell(const TableColumn *col, const ViewLine *l, size_t index, size_t part);
size_t table_part(const TuiTable *t, size_t line, size_t pos, int *column);
size_t table_hit(const TuiTable *t, size_t line, size_t part, int col, const ViewLine *l);
