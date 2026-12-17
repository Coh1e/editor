#pragma once
#include "view.h"

typedef struct {
    View view;
    Edit draft, field;
    size_t start, end, row, col, left, right;
    int rebuild;
} TableEdit;

int cell_begin(TableEdit *t, const ViewLine *line, const Edit *doc, InlineMath math);
void cell_free(TableEdit *t);
int cell_move(TableEdit *t, int horizontal, int vertical);
typedef enum { ROW_ADD, ROW_REMOVE, COLUMN_ADD, COLUMN_REMOVE, COLUMN_ALIGN } CellAction;
int cell_structure(TableEdit *t, CellAction action);
int cell_commit(TableEdit *t, Edit *doc, unsigned long long now);
