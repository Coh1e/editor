#include "grid.h"

#include <stdlib.h>
#include <string.h>
#include "core/grow.h"

void grid_free(Grid *g)
{
    for (size_t i = 0; i < g->count; i++) {
        GridRow *r = &g->rows[i];
        for (size_t j = 0; j < r->columns; j++) free(r->cells[j].spans);
        free(r->cells);
    }
    free(g->rows);
    *g = (Grid){0};
}

int grid_align(xie_align align, int room, int width)
{
    int slack = SDL_max(0, room - width - 16);
    return 8 + (align == XIE_ALIGN_RIGHT ? slack : align == XIE_ALIGN_CENTER ? slack / 2 : 0);
}

static bool wrap_cell(GridCell *cell, TTF_Font *font, const char *text, ViewCell value,
                      bool compact)
{
    size_t p = value.left, end = p;
    bool more;
    do {
        if (p == value.left || p > end) {
            const char *lf = memchr(text + p, '\n', value.right - p);
            end = lf ? (size_t)(lf - text) : value.right;
        }
        size_t len = 0;
        int w = 0, dots = 0;
        if (p < end) {
            size_t limit = SDL_min(end - p, (size_t)512);
            for (;;) {
                while (p + limit < end && ((unsigned char)text[p + limit] & 0xc0) == 0x80) limit++;
                if (!TTF_MeasureString(font, text + p, limit, SDL_max(1, cell->width - 16), NULL,
                                       &len))
                    return false;
                if (len < limit || p + limit == end) break;
                limit += SDL_min(limit, end - p - limit);
            }
            if (compact && len < end - p) {
                if (!TTF_GetStringSize(font, "…", 3, &dots, NULL)) return false;
                int room = cell->width - 16 - dots;
                if (room <= 0 || !len)
                    len = 0;
                else if (!TTF_MeasureString(font, text + p, len, room, NULL, &len))
                    return false;
            } else if (!len) {
                len = 1;
                while (p + len < value.right && ((unsigned char)text[p + len] & 0xc0) == 0x80)
                    len++;
            }
            if (len && !TTF_GetStringSize(font, text + p, len, &w, NULL)) return false;
        }
        if (xie_grow((void **)&cell->spans, &cell->capacity, cell->count + 1, sizeof(GridSpan)))
            return false;
        size_t stop = compact ? end : p + len;
        cell->spans[cell->count++] =
            (GridSpan){p, p + len, stop, cell->x + grid_align(cell->align, cell->width, w + dots)};
        p = stop;
        more = p < value.right;
        if (more && p == end) p++;
    } while (more);
    return true;
}

static bool build_table(Grid *g, const View *v, size_t first, size_t last, TTF_Font *font,
                        TTF_Font *bold, int space, bool compact)
{
    const ViewLine *sep = &v->lines[first + 1];
    size_t cols = 0;
    for (size_t i = first; i <= last; i++) cols = SDL_max(cols, v->lines[i].columns);
    if (!cols) return true;
    int *sizes = calloc(cols, sizeof(int));
    if (!sizes) return false;
    bool ok = false;
    for (size_t i = first; i <= last; i++) {
        const ViewLine *line = &v->lines[i];
        if (line->separator) continue;
        for (size_t j = 0; j < line->columns; j++) {
            ViewCell a = line->cells[j];
            int w = 0;
            if (a.right > a.left &&
                !TTF_GetStringSize(i == first ? bold : font, line->data + a.left, a.right - a.left,
                                   &w, NULL))
                goto done;
            sizes[j] = SDL_max(sizes[j], SDL_max(56, w + 22));
        }
    }
    /* Cap wide columns only. Short columns give their unused space to long ones. */
    int low = 0, high = space;
    while (low < high) {
        int cap = low + (high - low + 1) / 2;
        Sint64 sum = 0;
        for (size_t j = 0; j < cols; j++) sum += SDL_min(cap, sizes[j]);
        if (sum > space)
            high = cap - 1;
        else
            low = cap;
    }
    int cap = SDL_max(40, low);
    for (size_t i = first; i <= last; i++) {
        const ViewLine *line = &v->lines[i];
        if (line->separator) continue;
        GridRow *r = &g->rows[i];
        r->cells = calloc(line->columns, sizeof(GridCell));
        if (!r->cells) goto done;
        r->columns = line->columns;
        r->height = 1;
        r->header = first;
        r->last = last;
        int x = 0;
        for (size_t j = 0; j < cols; j++) {
            int width = SDL_min(cap, sizes[j]);
            if (j < r->columns) {
                GridCell *cell = &r->cells[j];
                cell->x = x;
                cell->width = width;
                cell->natural = r->natural;
                cell->full = sizes[j];
                if (j < sep->columns) cell->align = sep->cells[j].align;
                if (!wrap_cell(cell, i == first ? bold : font, line->data, line->cells[j], compact))
                    goto done;
                r->height = SDL_max(r->height, cell->count);
            }
            if (sizes[j] > SDL_MAX_SINT32 - r->natural) goto done;
            r->natural += sizes[j];
            x += width;
        }
    }
    ok = true;
done:
    free(sizes);
    return ok;
}

bool grid_build(Grid *g, const View *v, TTF_Font *font, TTF_Font *bold, int space, bool compact)
{
    grid_free(g);
    for (size_t i = 0; i + 1 < v->count; i++) {
        if (v->lines[i].hidden) continue;
        if (!v->lines[i].columns || !v->lines[i + 1].separator) continue;
        if (!g->rows) {
            g->rows = calloc(v->count, sizeof(GridRow));
            if (!g->rows) return false;
            g->count = v->count;
        }
        size_t last = i + 1;
        while (last + 1 < v->count && v->lines[last + 1].columns &&
               v->lines[last + 1].range_start == v->lines[i].start)
            last++;
        if (!build_table(g, v, i, last, font, bold, space, compact && v->mode == VIEW_PREVIEW))
            return false;
        i = last;
    }
    return true;
}

size_t grid_part(const GridRow *r, size_t pos)
{
    for (size_t j = 0; j < r->columns; j++) {
        const GridCell *c = &r->cells[j];
        if (pos > c->spans[c->count - 1].logical_end && j + 1 < r->columns) continue;
        for (size_t k = 1; k < c->count; k++)
            if (pos < c->spans[k].begin) return k - 1;
        return c->count - 1;
    }
    return 0;
}
