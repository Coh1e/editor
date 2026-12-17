#include "table.h"
#include "core/grow.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

void table_free(TuiTable *t)
{
    if (t->lines) {
        for (size_t i = 0; i <= t->last - t->first; i++) {
            TableLine *line = &t->lines[i];
            for (size_t j = 0; j < line->count; j++)
                if (line->cells[j].spans != &line->cells[j].single) free(line->cells[j].spans);
            free(line->cells);
        }
    }
    free(t->cols);
    free(t->lines);
    *t = (TuiTable){0};
}

static int aligned(const TableColumn *col, int width)
{
    int slack = col->width - width;
    return col->x + 2 +
           (col->align == XIE_ALIGN_RIGHT    ? slack
            : col->align == XIE_ALIGN_CENTER ? slack / 2
                                             : 0);
}

CellSpan table_full_cell(const TableColumn *col, const ViewLine *l, size_t index, size_t part)
{
    ViewCell value = view_cell_part(l, index, part);
    int width = 0;
    if (col->align == XIE_ALIGN_RIGHT || col->align == XIE_ALIGN_CENTER)
        text_fit(l->data, value.left, value.right, INT_MAX, &width);
    return (CellSpan){value.left, value.right, aligned(col, width), 0};
}

static int split(TableCell *cell, const TableColumn *col, const ViewLine *l, ViewCell value,
                 int compact)
{
    size_t at = value.left;
    cell->right = value.right;
    int hard;
    do {
        int width = 0;
        size_t end =
            l->separator ? value.right : text_fit(l->data, at, value.right, col->width, &width);
        hard = end < value.right && l->data[end] == '\n';
        if (!hard && at == end && at < value.right) return 0;
        CellSpan span = {at, end, l->separator ? col->x + 2 : aligned(col, width), 0};
        if (compact && !hard && end < value.right) {
            /* Cut only soft wraps. Retain the full source extent for cursor
               mapping and resume at the next explicit break, if present. */
            span.end = text_fit(l->data, at, end, col->width - 1, &width);
            span.x = aligned(col, width + 1);
            span.ellipsis = span.x + width;
            const char *lf = memchr(l->data + end, '\n', value.right - end);
            end = lf ? (size_t)(lf - l->data) : value.right;
            hard = lf != NULL;
        }
        if (!cell->count && end == value.right) {
            /* The row's fixed-size cell array never moves. */
            cell->single = span;
            cell->spans = &cell->single;
            cell->count = 1;
            return 1;
        }
        if (!cell->capacity) {
            cell->spans = malloc(2 * sizeof *cell->spans);
            if (!cell->spans) return 0;
            cell->capacity = 2;
        }
        if (xie_grow((void **)&cell->spans, &cell->capacity, cell->count + 1, sizeof(CellSpan)))
            return 0;
        cell->spans[cell->count++] = span;
        at = end + hard;
    } while (hard || at < value.right);
    return 1;
}

int table_build(TuiTable *t, const View *view, size_t first, int space)
{
    t->first = first;
    t->last = first + 1;
    while (t->last + 1 < view->count && view->lines[t->last + 1].columns &&
           view->lines[t->last + 1].range_start == view->lines[first].start)
        t->last++;
    for (size_t i = first; i <= t->last; i++)
        if (view->lines[i].columns > t->count) t->count = view->lines[i].columns;
    if (!t->count || t->count > (INT_MAX - 1) / 7) return 0;
    t->cols = calloc(t->count, 2 * sizeof *t->cols);
    t->lines = calloc(t->last - first + 1, sizeof *t->lines);
    if (!t->cols || !t->lines) return 0;
    t->natural = t->cols + t->count;
    const ViewLine *separator = &view->lines[first + 1];
    for (size_t j = 0; j < t->count; j++) {
        t->cols[j].width = 4; /* A tab can occupy four terminal cells. */
        if (j < separator->columns) t->cols[j].align = separator->cells[j].align;
    }
    for (size_t i = first; i <= t->last; i++) {
        const ViewLine *l = &view->lines[i];
        if (l->separator) continue;
        for (size_t j = 0; j < l->columns; j++) {
            int width;
            size_t at = l->cells[j].left;
            do {
                at = text_fit(l->data, at, l->cells[j].right, INT_MAX, &width);
                if (width > t->cols[j].width) t->cols[j].width = width;
            } while (at++ < l->cells[j].right);
        }
    }
    /* Reserve one rule and two spaces per column plus the closing rule. */
    int low = 4, high = space;
    while (!t->compact && low < high) {
        int cap = low + (high - low + 1) / 2;
        long long sum = 1;
        for (size_t j = 0; j < t->count; j++)
            sum += 3LL + (t->cols[j].width < cap ? t->cols[j].width : cap);
        if (sum > space)
            high = cap - 1;
        else
            low = cap;
    }
    for (size_t j = 0; j < t->count; j++) {
        TableColumn *col = &t->cols[j];
        /* Retain the unconstrained geometry for the full-screen viewer.
           Coordinates and the closing rule must fit the terminal's int API. */
        if (col->width > INT_MAX - 4 - t->natural_width) return 0;
        t->natural[j] = *col;
        t->natural[j].x = t->natural_width;
        t->natural_width += col->width + 3;
    }
    t->natural_width++;
    /* Compact cells need four content columns plus two spaces. Allocate
       remaining space in proportion to demand above that minimum. Using
       cumulative quotients spends every available cell without rounding up. */
    int minimum = 1 + (int)t->count * 7;
    int demand = t->natural_width - minimum;
    int extra = space > minimum ? space - minimum : 0;
    t->collapsed = t->compact && space < minimum;
    int used = 0, wanted = 0;
    for (size_t j = 0; j < t->count; j++) {
        TableColumn *col = &t->cols[j];
        if (t->compact && demand > extra) {
            wanted += col->width - 4;
            int share = (int)((long long)wanted * extra / demand);
            col->width = 4 + share - used;
            used = share;
        } else if (!t->compact && col->width > low)
            col->width = low;
        col->x = t->width;
        t->width += col->width + 3;
    }
    t->width++;
    for (size_t i = first; i <= t->last; i++) {
        const ViewLine *l = &view->lines[i];
        TableLine *line = &t->lines[i - first];
        line->height = 1;
        if (!l->columns) continue;
        line->cells = calloc(l->columns, sizeof *line->cells);
        if (!line->cells) return 0;
        line->count = l->columns;
        for (size_t j = 0; j < line->count; j++) {
            TableCell *c = &line->cells[j];
            if (!split(c, &t->cols[j], l, l->cells[j], t->compact)) return 0;
            if (t->compact && !t->truncated)
                for (size_t k = 0; k < c->count; k++)
                    if (c->spans[k].ellipsis) {
                        t->truncated = 1;
                        break;
                    }
            if (c->count > line->height) line->height = c->count;
        }
    }
    return 1;
}

size_t table_part(const TuiTable *t, size_t line, size_t pos, int *column)
{
    const TableLine *r = &t->lines[line - t->first];
    *column = 0;
    for (size_t j = 0; j < r->count; j++) {
        const TableCell *c = &r->cells[j];
        if (j + 1 < r->count && pos > c->right) continue;
        size_t lo = 0, hi = c->count;
        while (lo + 1 < hi) {
            size_t mid = lo + (hi - lo) / 2;
            if (pos < c->spans[mid].begin)
                hi = mid;
            else
                lo = mid;
        }
        *column = (int)j;
        return lo;
    }
    return 0;
}

size_t table_hit(const TuiTable *t, size_t line, size_t part, int col, const ViewLine *l)
{
    const TableLine *r = &t->lines[line - t->first];
    const TableCell *best = NULL;
    int distance = INT_MAX;
    for (size_t j = 0; j < r->count; j++) {
        if (part >= r->cells[j].count) continue;
        int x = t->cols[j].x, end = x + t->cols[j].width + 2;
        int delta = col < x ? x - col : col > end ? col - end : 0;
        if (delta < distance) {
            best = &r->cells[j];
            distance = delta;
        }
    }
    if (!best) return l->start;
    CellSpan s = best->spans[part];
    int used;
    size_t pos =
        col <= s.x || l->separator ? s.begin : text_fit(l->data, s.begin, s.end, col - s.x, &used);
    if (!s.ellipsis && pos == s.end && part + 1 < best->count && pos > s.begin) {
        do pos--;
        while (pos > s.begin && ((unsigned char)l->data[pos] & 0xc0) == 0x80);
    }
    return view_source(l, pos);
}
