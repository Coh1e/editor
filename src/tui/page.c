#include "page.h"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include "app/picture.h"
#include "core/math_text.h"
#include "app/palettes.h"
#include "core/grow.h"
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static int indent(const ViewLine *l)
{
    if (l->ordinal) return 0;
    if (!l->expanded && l->level && l->level <= 3) return 2;
    if (l->marker == MARK_DONE || l->marker == MARK_TASK) return 4;
    return l->marker || (!l->expanded && l->kind == XIE_BLOCK_QUOTE) ? 2 : 0;
}

static size_t row_at(const Page *p, size_t cursor)
{
    size_t lo = 0, hi = p->count;
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        TuiRow row = p->rows[mid];
        const ViewLine *line = &p->view.lines[row.line];
        if (row.chart) {
            if (cursor < line->start + row.chart_offset)
                hi = mid;
            else
                lo = mid;
            continue;
        }
        if (cursor < line->start || (!row.table && p->rows[mid - 1].line == row.line &&
                                     view_visible(line, cursor) < row.start))
            hi = mid;
        else
            lo = mid;
    }
    TuiRow row = p->rows[lo];
    if (row.table) {
        if (p->tables[row.table - 1].collapsed) return lo;
        int column;
        const ViewLine *l = &p->view.lines[row.line];
        return lo - row.part +
               table_part(&p->tables[row.table - 1], row.line, view_visible(l, cursor), &column);
    }
    return lo;
}

static void clear_tables(Page *p)
{
    for (size_t i = 0; i < p->table_count; i++) table_free(&p->tables[i]);
    p->table_count = 0;
}

static int add_table(Page *p, size_t first)
{
    if (xie_grow((void **)&p->tables, &p->table_capacity, p->table_count + 1, sizeof(TuiTable)))
        return 0;
    TuiTable *t = &p->tables[p->table_count++];
    *t = (TuiTable){.compact = p->compact_tables && p->view.mode == VIEW_PREVIEW};
    if (!table_build(t, &p->view, first, p->available)) return 0;
    if (t->collapsed) {
        if (xie_grow((void **)&p->rows, &p->capacity, p->count + 1, sizeof(TuiRow))) return 0;
        p->rows[p->count++] = (TuiRow){.line = first, .table = p->table_count};
        return 1;
    }
    for (size_t i = first; i <= t->last; i++) {
        TableLine *line = &t->lines[i - first];
        if (xie_grow((void **)&p->rows, &p->capacity, p->count + line->height, sizeof(TuiRow)))
            return 0;
        TuiRow *rows = p->rows + p->count;
        for (size_t k = 0; k < line->height; k++)
            rows[k] = (TuiRow){.line = i, .table = p->table_count, .part = k};
        for (size_t j = 0; j < line->count; j++) {
            for (size_t k = 0; k < line->cells[j].count; k++) {
                CellSpan span = line->cells[j].spans[k];
                if (!rows[k].end) rows[k].start = span.begin;
                rows[k].end = span.end;
            }
        }
        p->count += line->height;
    }
    if (t->truncated) {
        /* The hint follows the final part of the last document line.
           row_at subtracts part before locating the actual source cell. */
        if (xie_grow((void **)&p->rows, &p->capacity, p->count + 1, sizeof(TuiRow))) return 0;
        p->rows[p->count++] = (TuiRow){
            .line = t->last, .table = p->table_count, .part = t->lines[t->last - first].height};
    }
    return 1;
}

static int unwrapped(const ViewLine *line)
{
    return line->kind == XIE_BLOCK_CODE || (line->kind == XIE_BLOCK_TABLE && line->expanded) ||
           math_grid_line(line);
}

static int row_width(const Page *p, const ViewLine *line)
{
    if (!unwrapped(line)) return p->width;
    return p->available > 8 ? p->available - 4 : p->available;
}

/* A standalone fraction has a generated '(' at the start, a single
   generated ')/(' between operands and a closing ')'. Preserve the
   original source order by giving the rule its own cursor position. */
static int fraction_rows(Page *p, size_t index)
{
    const ViewLine *l = &p->view.lines[index];
    const InlineView *v = &l->rich;
    if (l->expanded || l->marker || v->nruns != 1 || v->runs[0].style != XIE_RUN_MATH ||
        v->runs[0].len != l->length || v->count < 3 || v->slices[0].source == 1 ||
        v->slices[0].replaced < 5 || l->data[0] != '(' || l->data[l->length - 1] != ')')
        return 0;
    size_t split = 0;
    int depth = 0;
    for (size_t j = 0; j < l->length; j++) {
        if (l->data[j] == '(') depth++;
        if (l->data[j] != ')') continue;
        if (--depth < 0) return 0;
        if (!depth && j + 1 < l->length) {
            if (split || j + 3 >= l->length || memcmp(l->data + j, ")/(", 3)) return 0;
            split = j;
        }
    }
    if (depth || split <= 1 || split + 3 >= l->length - 1) return 0;
    int a, b;
    if (text_fit(l->data, 1, split, p->available, &a) != split ||
        text_fit(l->data, split + 3, l->length - 1, p->available, &b) != l->length - 1 || !a || !b)
        return 0;
    int rule = a > b ? a : b;
    if (rule + 2 <= p->available) rule += 2;
    if (xie_grow((void **)&p->rows, &p->capacity, p->count + 3, sizeof(TuiRow))) return -1;
    p->rows[p->count++] = (TuiRow){.line = index, .start = 1, .end = split, .fraction = a};
    p->rows[p->count++] =
        (TuiRow){.line = index, .start = split, .end = split + 3, .fraction = -rule};
    p->rows[p->count++] =
        (TuiRow){.line = index, .start = split + 3, .end = l->length - 1, .fraction = b};
    return 1;
}

/* Two vertically stacked pixels per terminal cell. Limit inline height
   so portrait photos still leave room for surrounding text. */
static int image_width(const Chart *c, int available)
{
    int natural = c->formula ? (c->width + 7) / 8 : c->width;
    int w = natural < available ? natural : available;
    int limit = 2 * (c->preview_height ? c->preview_height : 24);
    if (w * c->height > limit * c->width) w = limit * c->width / c->height;
    return w > 0 ? w : 1;
}

static int image_height(const Chart *c, int width)
{
    int h = (width * c->height + c->width / 2) / c->width;
    if (c->preview_height && h > 2 * c->preview_height) h = 2 * c->preview_height;
    return h > 0 ? h : 1;
}

/* A drawing has no per-glyph source coordinates. Distribute row anchors
   over the original fence, always landing on UTF-8 boundaries. */
enum {
    FRAME_MATH = 1,
    FRAME_FIRST = 2,
    FRAME_LAST = 4,
    FRAME_TEXT = 8,
    FRAME_FAILED = 16,
    FRAME_UNAVAILABLE = 32
};

static int chart_rows(Page *p, Chart *chart, const char *src, size_t first, size_t last)
{
    size_t begin = p->view.lines[first].start, end = p->view.lines[last].end;
    size_t line = first;
    size_t rows = chart->pixels
                      ? (size_t)(image_height(chart, image_width(chart, p->width)) + 1) / 2
                      : chart->rows;
    if (xie_grow((void **)&p->rows, &p->capacity, p->count + rows, sizeof(TuiRow))) return 0;
    size_t points = 0;
    for (size_t i = begin; i < end; i++) points += ((unsigned char)src[i] & 0xc0) != 0x80;
    size_t at = begin, point = 0;
    for (size_t k = 0; k < rows; k++) {
        size_t target = (size_t)((uint64_t)points * k / rows);
        while (point < target && at < end) {
            at++;
            while (at < end && ((unsigned char)src[at] & 0xc0) == 0x80) at++;
            point++;
        }
        while (line < last && p->view.lines[line].end < at) line++;
        p->rows[p->count++] = (TuiRow){.line = line,
                                       .chart = chart,
                                       .chart_offset = at - p->view.lines[line].start,
                                       .part = k};
        if (chart->formula == 2 && chart->pixels)
            p->rows[p->count - 1].math_frame =
                FRAME_MATH | (k ? 0 : FRAME_FIRST) | (k + 1 == rows ? FRAME_LAST : 0);
    }
    return 1;
}

static int wrap_text(Page *p, size_t i, size_t at)
{
    const ViewLine *line = &p->view.lines[i];
    int hard = 0;
    int prefix = indent(line);
    if (prefix + 2 > p->width)
        prefix = 0;
    else if ((prefix || line->ordinal) && line->list_depth) {
        int extra = line->list_depth * 2;
        prefix += extra < p->width - prefix - 2 ? extra : p->width - prefix - 2;
    }
    int hanging = 0;
    size_t body = view_list_body(line);
    if (body && text_fit(line->data, 0, body, p->width - prefix, &hanging) != body) hanging = 0;
    if (hanging + 2 > p->width - prefix) hanging = 0;
    do {
        int w;
        int left = prefix + (at && at >= body ? hanging : 0);
        size_t end = unwrapped(line) ? line->length
                                     : text_fit(line->data, at, line->length, p->width - left, &w);
        hard = end < line->length && line->data[end] == '\n';
        if (!hard && end == at && at < line->length) {
            size_t n;
            text_cells(line->data + at, &n, 0);
            end += n;
        }
        if (xie_grow((void **)&p->rows, &p->capacity, p->count + 1, sizeof(TuiRow))) return 0;
        p->rows[p->count++] = (TuiRow){.line = i, .start = at, .end = end, .indent = left};
        at = end + hard;
    } while (hard || at < line->length);
    return 1;
}

/* A dollar pair inside prose, a code example or two separate expressions
   on one line must not turn the surrounding paragraph into a math block. */
static size_t display_end(const ViewLine *l, const char *src)
{
    if (l->expanded || l->kind != XIE_BLOCK_PARAGRAPH || l->marker) return 0;
    size_t a = l->start, b = l->end;
    while (a < b && (src[a] == ' ' || src[a] == '\t')) a++;
    if (b - a < 2 || memcmp(src + a, "$$", 2)) return 0;
    if (l->range_start == l->start && l->range_end > b) b = l->range_end;
    size_t end = b;
    while (b > a && (src[b - 1] == ' ' || src[b - 1] == '\t')) b--;
    if (b - a <= 4 || memcmp(src + b - 2, "$$", 2)) return 0;
    if (end == l->end && !math_grid_line(l)) {
        if (l->rich.nformulas != 1) return 0;
        InlineMathSource f = l->rich.formulas[0];
        if (l->base + f.source != a || f.bytes != b - a) return 0;
    }
    return end;
}

static int wrap(Page *p, const char *src)
{
    clear_tables(p);
    p->count = 0;
    p->chart_error = p->image_error = p->fence_math_error = 0;
    /* Reserve one screen row per projected line on first layout. Wrapping
       may need more, and folded or compact tables may need fewer. */
    if (!p->capacity && p->view.count >= 1024)
        xie_grow((void **)&p->rows, &p->capacity, p->view.count, sizeof(TuiRow));
    p->reusable = !p->charts.macros;
    size_t math_end = 0;
    int frame = 0;
    for (size_t i = 0; i < p->view.count; i++) {
        ViewLine *line = &p->view.lines[i];
        if (line->hidden) continue;
        size_t last = i;
        Chart *chart = chart_at(&p->charts, &p->view, src, i, &last);
        if (chart || line->kind == XIE_BLOCK_CODE || line->rich.nformulas) p->reusable = 0;
        if (chart && chart->done && chart->rows) {
            if (!chart_rows(p, chart, src, i, last)) return 0;
            i = last;
            continue;
        }
        char url[4097];
        line->remote = (!chart || chart->image == 2) && picture_remote(line, src, url);
        if ((chart && chart->image) || line->remote) {
            p->reusable = 0;
            if (chart) p->image_error |= chart->done;
            if (line->remote && chart && !chart->done) line->remote = 2;
            inline_free(&line->rich);
            line->rich = (InlineView){0};
            line->base = line->start;
            line->data = src + line->start;
            line->length = line->end - line->start;
        }
        if (last != i && line->kind == XIE_BLOCK_CODE &&
            (chart ? chart->done : !p->charts.overflow && !p->charts.waiting_for_slot)) {
            const char *body;
            size_t length;
            if (view_math_fence(&p->view, src, i, &last, &body, &length))
                p->fence_math_error = 1;
            else
                p->chart_error = 1;
        }
        if (line->columns && i + 1 < p->view.count && p->view.lines[i + 1].separator) {
            if (!add_table(p, i)) return 0;
            size_t end = p->tables[p->table_count - 1].last;
            for (size_t j = i + 1; p->reusable && j <= end; j++)
                if (p->view.lines[j].rich.nformulas) p->reusable = 0;
            i = end;
            continue;
        }
        size_t begin = p->count;
        if (math_grid_line(line)) {
            size_t from = 0;
            do {
                const char *lf = memchr(line->data + from, '\n', line->length - from);
                size_t to = lf ? (size_t)(lf - line->data) : line->length;
                if (xie_grow((void **)&p->rows, &p->capacity, p->count + 1, sizeof(TuiRow)))
                    return 0;
                p->rows[p->count++] = (TuiRow){.line = i, .start = from, .end = to};
                from = to + 1;
            } while (from < line->length);
        } else {
            int fraction = fraction_rows(p, i);
            if (fraction < 0 || (!fraction && !wrap_text(p, i, 0))) return 0;
        }
        if (!frame && (math_end = display_end(line, src))) {
            p->reusable = 0;
            frame = FRAME_MATH;
            if (p->charts.math_mode == MATH_IMAGE) {
                if (!p->charts.graphics) frame |= FRAME_TEXT;
#ifdef XIE_RATEX
                else if (!chart || chart->done)
                    frame |= FRAME_FAILED;
#else
                else
                    frame |= FRAME_UNAVAILABLE;
#endif
            }
            p->rows[begin].math_frame = FRAME_FIRST;
        }
        if (frame) {
            for (size_t j = begin; j < p->count; j++) p->rows[j].math_frame |= frame;
            if (line->end >= math_end) {
                p->rows[p->count - 1].math_frame |= FRAME_LAST;
                frame = 0;
            }
        }
    }
    return 1;
}

static int rewrap_line(Page *p, size_t index, size_t changed)
{
    size_t first = p->cursor, after = first + 1;
    /* A wide glyph can move back onto a short preceding row. At an exact
       boundary also reconsider combining marks attached to that row. */
    while (first && p->rows[first].start >= changed && p->rows[first - 1].line == index) first--;
    while (after < p->count && p->rows[after].line == index) after++;
    /* Use spare capacity after the last row as scratch space. On growth,
       move the scratch rows clear of the new tail before shifting it. */
    size_t old = p->count;
    if (!wrap_text(p, index, p->rows[first].start)) return 0;
    size_t added = p->count - old, next = first + added + (old - after);
    if (next > old) {
        if (xie_grow((void **)&p->rows, &p->capacity, next + added, sizeof(TuiRow))) return 0;
        memmove(p->rows + next, p->rows + old, added * sizeof(TuiRow));
    }
    if (next != old)
        memmove(p->rows + first + added, p->rows + after, (old - after) * sizeof(TuiRow));
    memcpy(p->rows + first, p->rows + (next > old ? next : old), added * sizeof(TuiRow));
    p->count = next;
    return 1;
}

int page_type(Page *p, Edit *doc, const char *text, int forward, unsigned long long now,
              int *rebuild)
{
    View *v = &p->view;
    size_t index = p->cursor < p->count ? p->rows[p->cursor].line : v->count;
    size_t offset = 0;
    int rc = view_edit_line(v, doc, index, text, forward, now, rebuild, &offset);
    if (!rc && !*rebuild && !rewrap_line(p, index, offset)) *rebuild = 1;
    return rc;
}

static void discard_layout(TabLayout *layout)
{
    for (size_t i = 0; i < layout->table_count; i++) table_free(&layout->tables[i]);
    free(layout->tables);
    view_free(&layout->view);
    free(layout->rows);
    *layout = (TabLayout){0};
}

/* Keep just the previous text layout. Use monotonically assigned tickets:
   a closed tab's address may be reused, and a background reload releases
   the source bytes. Never inspect a displaced view before matching its id. */
int page_buffer_layout(Page *p, Tabs *tabs, size_t cursor, int cols, int rows, int limit,
                       int numbers, int rebuild)
{
    Buffer *b = tabs->active;
    LayoutStamp stamp = {(uintptr_t)b->doc.text.data, b->doc.text.len,    b->doc.history.cursor,
                         b->doc.history.next_id,      b->folds.revision,  p->compact_tables,
                         p->charts.graphics,          p->charts.math_mode};
    if (!b->layout_id || b->layout_id != p->active_id) {
        TabLayout old = p->previous;
        int retained = 0;
        for (size_t i = 0; p->active_id && i < tabs->count; i++)
            if (tabs->items[i]->layout_id == p->active_id) {
                retained = 1;
                break;
            }
        if (retained && p->reusable) {
            p->previous = (TabLayout){p->view,   p->rows,        p->count,         p->capacity,
                                      p->width,  p->available,   p->active_id,     p->stamp,
                                      p->tables, p->table_count, p->table_capacity};
            p->tables = old.tables;
            p->table_count = old.table_count;
            p->table_capacity = old.table_capacity;
            p->view = old.view;
            p->rows = old.rows;
            p->count = old.count;
            p->capacity = old.capacity;
            p->width = old.width;
            p->available = old.available;
            rebuild = !old.id || old.id != b->layout_id || old.stamp.storage != stamp.storage ||
                      old.stamp.bytes != stamp.bytes ||
                      old.stamp.undo_cursor != stamp.undo_cursor ||
                      old.stamp.edit_id != stamp.edit_id || old.stamp.folds != stamp.folds ||
                      old.stamp.compact != stamp.compact || old.stamp.graphics != stamp.graphics ||
                      old.stamp.math_mode != stamp.math_mode;
        } else {
            discard_layout(&p->previous);
            rebuild = 1;
        }
        p->active_id = b->layout_id = ++p->sequence;
        p->first = b->first;
    }
    p->view.folds = &b->folds;
    p->charts.file = b->file.path;
    if (!page_layout(p, &b->doc, b->mode, cursor, cols, rows, limit, numbers, rebuild)) return 0;
    /* view_build synchronizes folds with the current edit revision. */
    stamp.folds = b->folds.revision;
    p->stamp = stamp;
    return 1;
}

int page_layout(Page *p, const Edit *doc, ViewMode mode, size_t cursor, int cols, int rows,
                int limit, int numbers, int rebuild)
{
    if (cols < 1 || rows < 2) return 0;
    p->source = doc->text.data;
    int old_width = p->width, old_available = p->available;
    int reflow = !rebuild && p->count && (p->view.mode != mode || view_moved(&p->view, doc));
    size_t before = reflow ? row_at(p, cursor) : 0;
    rebuild = rebuild || !p->view.count || reflow;
    if (rebuild) {
        if (!math_build(&p->view, doc, mode, &p->charts.macros) ||
            !highlight_build(&p->highlight, &p->view, doc->text.data))
            return 0;
    }
    p->height = rows - 1;
    p->gutter = 0;
    if (numbers) {
        p->gutter = 2;
        for (size_t n = p->view.source_count; n >= 10; n /= 10) p->gutter++;
        if (p->gutter + 4 > cols) p->gutter = 0;
    }
    int available = p->available = cols - p->gutter;
    int budget = p->charts.mermaid_layout == LAYOUT_AUTO && p->charts.mermaid_mode != MERMAID_IMAGE
                     ? available
                     : 0;
    int changed = !p->reusable && budget != p->charts.layout_width;
    p->charts.layout_width = budget;
    if (charts_sync(&p->charts, &p->view, doc->text.data, cursor, (size_t)p->height,
                    rebuild || changed))
        p->charts.dirty = 1;
    p->width = available > 8 ? available - 4 : available;
    if (limit > 0 && p->width > limit) p->width = limit;
    p->margin = (available - p->width) / 2;
    if ((rebuild || p->charts.dirty || p->width != old_width || p->available != old_available) &&
        !wrap(p, doc->text.data))
        return 0;
    p->charts.dirty = 0;
    p->cursor = row_at(p, cursor);
    if (reflow && before >= p->first && before - p->first < (size_t)p->height) {
        size_t offset = before - p->first;
        p->first = p->cursor > offset ? p->cursor - offset : 0;
    }
    if (p->center_match) {
        /* A query may span wraps. Center its start after laying out the new
           tab, then use normal caret visibility rules for long selections. */
        size_t hit = row_at(p, doc->anchor);
        p->first = view_center_first(p->count, (size_t)p->height, hit);
        p->center_match = 0;
    }
    if (p->cursor < p->first) p->first = p->cursor;
    if (p->cursor >= p->first + (size_t)p->height) p->first = p->cursor + 1 - p->height;
    TuiRow r = p->rows[p->cursor];
    /* Entering preview with the caret after the closing dollars maps to the
       denominator. Keep the numerator visible too when all three rows fit. */
    if (r.fraction && p->height >= 3) {
        size_t top = p->cursor;
        while (top && p->rows[top - 1].line == r.line) top--;
        if (p->first > top) p->first = top;
        if (top + 3 - p->first > (size_t)p->height) p->first = top + 3 - (size_t)p->height;
    }
    ViewLine *line = &p->view.lines[r.line];
    if (r.chart || math_grid_line(line)) {
        /* Cursor may be on the closing delimiter after a view switch.
           Keep the entire grid in view when possible. Bound the search
           by viewport height even on a grid with thousands of rows. */
        size_t top = p->cursor, bottom = top + 1;
        while (top && bottom - top <= (size_t)p->height &&
               p->view.lines[p->rows[top - 1].line].range_start == line->range_start)
            top--;
        while (bottom < p->count && bottom - top <= (size_t)p->height &&
               p->view.lines[p->rows[bottom].line].range_start == line->range_start)
            bottom++;
        if (bottom - top <= (size_t)p->height) {
            if (p->first > top) p->first = top;
            if (bottom - p->first > (size_t)p->height) p->first = bottom - (size_t)p->height;
        }
    }
    if (r.chart) {
        p->column = 0;
        p->pan = 0;
        return 1;
    }
    size_t pos = view_visible(line, cursor);
    if (r.table) {
        TuiTable *t = &p->tables[r.table - 1];
        if (t->collapsed) {
            p->pan = 0;
            p->column = 0;
            return 1;
        }
        TableLine *tr = &t->lines[r.line - t->first];
        int j;
        table_part(t, r.line, pos, &j);
        p->column = 0;
        if (tr->count) {
            CellSpan span = tr->cells[j].spans[r.part];
            int w = 0;
            if (!line->separator && pos > span.begin)
                text_fit(line->data, span.begin, pos < span.end ? pos : span.end, 0x7fffffff, &w);
            p->column = span.x + w;
        }
        int right = t->cols[j].x + t->cols[j].width + 4;
        if (right > t->width) right = t->width;
        int pan = right > available ? right - available : 0;
        p->pan = (size_t)(pan < p->column ? pan : p->column);
        return 1;
    }
    if (pos > r.end) pos = r.end;
    text_fit(line->data, r.start, pos, 0x7fffffff, &p->column);
    p->column += r.indent;
    int width = row_width(p, line);
    p->pan = unwrapped(line) && p->column >= width ? (size_t)(p->column - width + 1) : 0;
    return 1;
}

size_t page_hit(const Page *p, size_t index, int col)
{
    TuiRow row = p->rows[index];
    ViewLine *l = &p->view.lines[row.line];
    if (row.chart) return l->start + row.chart_offset;
    if (row.fraction < 0) return view_source(l, row.start);
    if (row.table) {
        const TuiTable *t = &p->tables[row.table - 1];
        if (t->collapsed) return col > 0 ? p->view.lines[t->last].end : l->start;
        if (row.part == t->lines[row.line - t->first].height) return l->end;
        return table_hit(t, row.line, row.part, col, l);
    }
    int used;
    size_t pos = col <= row.indent ? row.start
                                   : text_fit(l->data, row.start, row.end, col - row.indent, &used);
    if (pos == row.end && row.end < l->length && l->data[row.end] != '\n' && pos > row.start) {
        do pos--;
        while (pos > row.start && ((unsigned char)l->data[pos] & 0xc0) == 0x80);
    }
    return view_source(l, pos);
}

void page_wheel(Page *p, Edit *doc, int down)
{
    if (!p->count || p->height < 1) return;
    size_t height = (size_t)p->height;
    size_t last = p->count > height ? p->count - height : 0;
    /* Move the viewport even when the caret is far from either edge.
       Preserve its screen position until one of the two reaches a limit. */
    if (down) {
        if (p->first < last) p->first += last - p->first < 3 ? last - p->first : 3;
    } else
        p->first = p->first > 3 ? p->first - 3 : 0;

    size_t room = down ? p->count - 1 - p->cursor : p->cursor;
    size_t delta = room < 3 ? room : 3;
    size_t row = down ? p->cursor + delta : p->cursor - delta;
    /* Adjacent rows of a tall image may share a source position. */
    while (row != p->cursor) {
        size_t at = page_hit(p, row, p->column);
        if (row_at(p, at) != p->cursor) {
            edit_move(doc, at, 0);
            return;
        }
        if (down ? row + 1 == p->count : !row) return;
        row = down ? row + 1 : row - 1;
    }
}

void reading_position(Reading *r, Edit *doc, size_t at)
{
    if (!r->lines) {
        edit_move(doc, at, 0);
        return;
    }
    /* The moving end is a screen position. The selection includes the LF. */
    r->cursor = at;
    int reverse = at < r->origin;
    size_t left = xie_buf_line_begin(&doc->text, reverse ? at : r->origin);
    const char *lf = strchr(doc->text.data + (reverse ? r->origin : at), '\n');
    size_t right = lf ? (size_t)(lf - doc->text.data) + 1 : doc->text.len;
    edit_move(doc, reverse ? right : left, 0);
    edit_move(doc, reverse ? left : right, 1);
}

void reading_lines(Reading *r, Edit *doc)
{
    r->origin = r->lines ? r->cursor : doc->caret;
    r->lines = !r->lines;
    reading_position(r, doc, r->origin);
}

void reading_scroll(Reading *r, Edit *doc, const Page *p, int down, size_t rows)
{
    if (!p->count) return;
    size_t available = down ? p->count - 1 - p->cursor : p->cursor;
    if (rows > available) rows = available;
    size_t target = down ? p->cursor + rows : p->cursor - rows;
    while (target != p->cursor) {
        size_t at = page_hit(p, target, 0);
        if (row_at(p, at) != p->cursor) {
            reading_position(r, doc, at);
            break;
        }
        if (down ? target + 1 == p->count : !target) break;
        target = down ? target + 1 : target - 1;
    }
}

static void put(Page *p, const char *s, size_t n)
{
    if (!p->failed && xie_buf_insert(&p->output, p->output.len, s, n)) p->failed = 1;
}

static void literal(Page *p, const char *s)
{
    put(p, s, strlen(s));
}

static void move_to(Page *p, int y, int x)
{
    char seq[48];
    snprintf(seq, sizeof seq, "\033[%d;%dH", y + 1 + p->top,
             x + 1 + (y == p->height ? 0 : p->offset));
    literal(p, seq);
}

/* Never emit a file's escape/control bytes into the host terminal. */
static void glyph(Page *p, const char *s, size_t n, int w)
{
    if (w < 0)
        literal(p, "?");
    else if (*s == '\t')
        put(p, "    ", (size_t)w);
    else
        put(p, s, n);
}

static void style(Page *p, const ViewLine *l, unsigned flags, int selected)
{
    literal(p, p->theme.index ? p->theme.paper : "\033[0m");
    if (l->level && !l->expanded) {
        static const char *const normal[] = {"\033[1;4;36m", "\033[1;34m", "\033[1;35m",
                                             "\033[1m",      "\033[1;3m",  "\033[1;2m"};
        if (p->theme.index && l->level <= 3) {
            unsigned role = l->level == 1   ? SYNTAX_OPERATOR
                            : l->level == 2 ? SYNTAX_TYPE
                                            : SYNTAX_KEYWORD;
            literal(p, p->theme.role[role]);
            literal(p, l->level == 1 ? "\033[1;4m" : "\033[1m");
        } else
            literal(p, normal[l->level - 1]);
    }
    if (flags & XIE_RUN_CODE)
        literal(p, p->theme.index ? p->theme.role[SYNTAX_CONSTANT] : "\033[33m");
    if ((flags & XIE_RUN_STRONG) || (l->columns && l->start == l->range_start))
        literal(p, "\033[1m");
    if (flags & XIE_RUN_EMPH) literal(p, "\033[3m");
    if (flags & XIE_RUN_KBD) literal(p, "\033[1;7m");
    if (flags & XIE_RUN_MARK) literal(p, "\033[30;103m");
    if (flags & XIE_RUN_UNDERLINE) literal(p, "\033[4m");
    if (flags & XIE_RUN_LINK) {
        if (p->theme.index) {
            literal(p, p->theme.accent);
            literal(p, "\033[4m");
        } else
            literal(p, "\033[4;36m");
    }
    if (flags & (XIE_RUN_MATH | XIE_RUN_CALLOUT))
        literal(p, p->theme.index ? p->theme.accent : "\033[36m");
    if (flags & XIE_RUN_MATH_ERROR) {
        literal(p, p->theme.index ? p->theme.role[SYNTAX_CONSTANT] : "\033[33m");
        p->math_error = 1;
    }
    if ((flags & XIE_RUN_STRIKE) || l->marker == MARK_DONE) literal(p, "\033[9m");
    if (selected) literal(p, "\033[7m");
}

static int frame_edge(const ViewLine *l)
{
    /* Indented code and the last line of an unclosed fence are content. */
    return l->code_fence ||
           (l->frontmatter && (l->start == l->range_start || l->end == l->range_end));
}

static void paint_text(Page *p, const ViewLine *l, size_t begin, size_t end, int x, int origin,
                       int pan, int width, size_t left, size_t right, size_t *run)
{
    static const char *const colors[] = {
        [SYNTAX_PLAIN] = "\033[38;5;252m",    [SYNTAX_OPERATOR] = "\033[38;5;117m",
        [SYNTAX_KEYWORD] = "\033[38;5;213m",  [SYNTAX_TYPE] = "\033[38;5;81m",
        [SYNTAX_FUNCTION] = "\033[38;5;222m", [SYNTAX_CONSTANT] = "\033[38;5;215m",
        [SYNTAX_STRING] = "\033[38;5;150m",   [SYNTAX_PROPERTY] = "\033[38;5;111m",
        [SYNTAX_ESCAPE] = "\033[38;5;219m",   [SYNTAX_COMMENT] = "\033[38;5;109m"};
    int code = l->kind == XIE_BLOCK_CODE;
    const unsigned char *roles =
        code ? highlight_line(&p->highlight, (size_t)(l - p->view.lines)) : NULL;
    int old_select = -1;
    unsigned old_flags = 0, old_role = SYNTAX_PLAIN;
    size_t boundary = 0;
    for (size_t at = begin; at < end;) {
        size_t n;
        int w = text_cells(l->data + at, &n, x - origin);
        if (x - pan + abs(w) > width) break;
        if (x >= pan) {
            unsigned flags = old_flags;
            if (at >= boundary) {
                flags = 0;
                boundary = end;
                if (!l->rich.overlapping)
                    while (*run < l->rich.nruns &&
                           l->rich.runs[*run].start + l->rich.runs[*run].len <= at)
                        (*run)++;
                for (size_t i = *run; i < l->rich.nruns; i++) {
                    xie_display_run item = l->rich.runs[i];
                    if (item.start > at) {
                        if (item.start < boundary) boundary = item.start;
                    } else if (item.start + item.len > at) {
                        flags |= item.style;
                        if (item.start + item.len < boundary) boundary = item.start + item.len;
                    }
                    if (!l->rich.overlapping) break;
                }
            }
            int selected = at >= left && at < right                 ? 1
                           : p->matched_line == l && p->matches[at] ? 2
                                                                    : 0;
            unsigned role = roles ? roles[at] : SYNTAX_PLAIN;
            if (selected != old_select || old_flags != flags || role != old_role ||
                at == l->ordinal) {
                style(p, l, flags, selected == 1);
                if (at < l->ordinal) literal(p, p->theme.index ? p->theme.accent : "\033[36m");
                if (code) {
                    literal(p, p->theme.index ? p->theme.code : "\033[48;5;235m");
                    literal(p, p->theme.index ? p->theme.role[role] : colors[role]);
                }
                if (selected == 2) literal(p, "\033[27;30;103m");
            }
            old_role = role;
            old_select = selected;
            old_flags = flags;
            glyph(p, l->data + at, n, w);
        } else if (x + abs(w) > pan)
            put(p, "    ", (size_t)(x + abs(w) - pan));
        x += abs(w);
        at += n;
    }
    if (code && x - pan < width && (l->expanded || p->available <= 8 || !frame_edge(l))) {
        if (p->theme.index) {
            literal(p, p->theme.paper);
            literal(p, p->theme.code);
        } else
            literal(p, "\033[0;48;5;235m");
        for (int j = x > pan ? x - pan : 0; j < width; j++) literal(p, " ");
    }
}

static int margin(const Page *p, TuiRow r)
{
    if (r.chart) return r.chart->pixels ? (p->available - image_width(r.chart, p->width)) / 2 : 0;
    if (r.fraction) return (p->available - abs(r.fraction)) / 2;
    if (!r.table) return (p->available - row_width(p, &p->view.lines[r.line])) / 2;
    int extra = p->available - p->tables[r.table - 1].width;
    return extra > 0 ? extra / 2 : 0;
}

static int content_column(const Page *p, size_t index, int x)
{
    TuiRow r = p->rows[index], active = p->rows[p->cursor];
    const ViewLine *l = &p->view.lines[r.line];
    int shifted = r.table
                      ? active.table == r.table
                      : unwrapped(l) && l->range_start == p->view.lines[active.line].range_start;
    int col = x - p->offset - margin(p, r) - p->gutter;
    if (col < 0) return -1;
    return col + (shifted ? (int)p->pan : 0);
}

int page_task_hit(const Page *p, size_t index, int x)
{
    if (p->view.mode != VIEW_HYBRID || index >= p->count) return 0;
    TuiRow row = p->rows[index];
    const ViewLine *line = &p->view.lines[row.line];
    if (line->marker != MARK_TASK && line->marker != MARK_DONE) return 0;
    if (line->ordinal) {
        size_t pos;
        if (!page_text_hit(p, index, x, &pos)) return 0;
        size_t box = line->base + line->ordinal + 1;
        return pos >= box && pos - box < 3;
    }
    if (row.start || row.indent < 4) return 0;
    int col = content_column(p, index, x) - (row.indent - 4);
    return col >= 0 && col < 3;
}

size_t page_click(const Page *p, size_t index, int x)
{
    int col = content_column(p, index, x);
    return page_hit(p, index, col < 0 ? 0 : col);
}

static int can_scroll(const Page *p, int edge)
{
    return edge < 0 ? p->first > 0 : edge > 0 && p->first + (size_t)p->height < p->count;
}

void page_drag(Drag *drag, const Page *p, Edit *doc, int x, int y, unsigned long long now)
{
    if (!drag->active) return;
    if (x < p->offset || x >= p->offset + p->available + p->gutter || y < 0) {
        drag->deadline = 0;
        return;
    }
    int edge = y >= p->height - 1 ? 1 : y == 0 ? -1 : 0;
    if (y >= p->height) y = p->height - 1;
    size_t row = p->first + (size_t)y;
    edit_move(doc, row < p->count ? page_click(p, row, x) : doc->text.len, 1);
    /* Horizontal motion on the same edge must not restart the delay. */
    if (!can_scroll(p, edge))
        drag->deadline = 0;
    else if (!drag->deadline || drag->edge != edge)
        drag->deadline = now + 250;
    drag->edge = edge;
    drag->x = x;
}

void page_drag_tick(Drag *drag, const Page *p, Edit *doc, unsigned long long now)
{
    if (!drag->active || !drag->deadline || now < drag->deadline) return;
    drag->deadline = 0;
    if (!can_scroll(p, drag->edge)) return;
    int down = drag->edge > 0;
    size_t row = down ? p->first + (size_t)p->height : p->first - 1;
    /* Some diagram or table rows share a source position. Advance to an
       endpoint outside the viewport, or stop if none is reachable. */
    for (;;) {
        size_t pos = page_click(p, row, drag->x);
        size_t actual = row_at(p, pos);
        if (down ? actual >= p->first + (size_t)p->height : actual < p->first) {
            if (doc->caret == pos) return;
            edit_move(doc, pos, 1);
            if (down ? actual + 1 < p->count : actual > 0) drag->deadline = now + 70;
            return;
        }
        if (down ? row + 1 >= p->count : row == 0) return;
        if (down)
            row++;
        else
            row--;
    }
}

/* Link clicks must land on a glyph. Ordinary caret placement also accepts
   margins, empty cell padding and blank space after the last character. */
int page_text_hit(const Page *p, size_t index, int x, size_t *pos)
{
    int col = content_column(p, index, x);
    if (col < 0) return 0;
    TuiRow r = p->rows[index];
    const ViewLine *l = &p->view.lines[r.line];
    if (r.chart && r.chart->image && col < image_width(r.chart, p->width)) {
        *pos = l->start;
        return 1;
    }
    if (r.chart || r.fraction < 0) return 0;
    CellSpan span = {r.start, r.end, r.indent, 0};
    if (r.table) {
        if (l->separator) return 0;
        const TuiTable *t = &p->tables[r.table - 1];
        if (t->collapsed) return 0;
        const TableLine *line = &t->lines[r.line - t->first];
        size_t j = 0;
        while (j < line->count && t->cols[j].x + t->cols[j].width + 2 <= col) j++;
        if (j == line->count || r.part >= line->cells[j].count) return 0;
        span = line->cells[j].spans[r.part];
    }
    if (col < span.x) return 0;
    int used;
    size_t at = text_fit(l->data, span.begin, span.end, col - span.x, &used);
    if (at >= span.end) return 0;
    *pos = view_source(l, at);
    return 1;
}

static unsigned sample(const Chart *c, int x, int y, int w, int h, unsigned paper)
{
    if (y >= h) return paper;
    int sx = (2 * x + 1) * c->width / (2 * w), sy = (2 * y + 1) * c->height / (2 * h);
    const unsigned char *s = c->pixels + 4 * (sy * c->width + sx);
    unsigned color = 0;
    for (int i = 0; i < 3; i++) {
        unsigned bg = (paper >> (16 - 8 * i)) & 255;
        color = (color << 8) | ((s[i] * s[3] + bg * (255 - s[3]) + 127) / 255);
    }
    return color;
}

enum { KITTY_BASE = 0x58490000 };

/* Only delete IDs uploaded in this alternate-screen session. Lowercase i
   clears placements while retaining pixels for the next frame. */
static void clear_placements(Page *out, Charts *charts, int closing)
{
    uint32_t mask = charts->sent;
    for (unsigned i = 0; mask; i++, mask >>= 1) {
        if (!(mask & 1)) continue;
        Chart *item = charts->cache[i];
        int drop = closing || !item || !item->uploaded;
        char seq[64];
        snprintf(seq, sizeof seq, "\033_Ga=d,d=%c,i=%u,q=2\033\\", drop ? 'I' : 'i',
                 KITTY_BASE + i);
        literal(out, seq);
        if (drop) {
            charts->sent &= ~(UINT32_C(1) << i);
            if (item) item->uploaded = 0;
        }
    }
}

void page_clear_images(Page *p)
{
    p->output.len = 0;
    clear_placements(p, &p->charts, 1);
}

static void base64(Page *p, const unsigned char *pixels, size_t length)
{
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (size_t start = 0; start < length; start += 3072) {
        size_t end = length - start > 3072 ? start + 3072 : length;
        char buf[4096];
        size_t used = 0;
        for (size_t j = start; j < end; j += 3) {
            unsigned a = pixels[j], b = j + 1 < end ? pixels[j + 1] : 0;
            unsigned d = j + 2 < end ? pixels[j + 2] : 0;
            buf[used++] = alphabet[a >> 2];
            buf[used++] = alphabet[((a & 3) << 4) | (b >> 4)];
            buf[used++] = j + 1 < end ? alphabet[((b & 15) << 2) | (d >> 6)] : '=';
            buf[used++] = j + 2 < end ? alphabet[d & 63] : '=';
        }
        put(p, buf, used);
    }
}

static void upload(Page *p, const Chart *c, unsigned id)
{
    size_t length = (size_t)c->width * c->height * 4;
    /* 3072 bytes give one 4096-character payload without interior padding. */
    for (size_t start = 0; start < length; start += 3072) {
        size_t end = length - start > 3072 ? start + 3072 : length;
        char header[96];
        if (!start)
            snprintf(header, sizeof header, "\033_Ga=t,f=32,s=%d,v=%d,i=%u,q=2,m=%d;", c->width,
                     c->height, id, end < length);
        else
            snprintf(header, sizeof header, "\033_Gm=%d,q=2;", end < length);
        literal(p, header);
        base64(p, c->pixels + start, end - start);
        literal(p, "\033\\");
    }
}

/* One sixel is a vertical column of six dots. Keep only the current band,
   with a separate bit mask for each of the 4x4x4 RGB palette entries. */
static void sixel(Page *out, const Charts *charts, const Chart *c, int first, int end, int pan,
                  int width, int cols, int rows)
{
    int cw = charts->cell_width, ch = charts->cell_height;
    if (cw < 1 || cw > 256) cw = 8;
    if (ch < 1 || ch > 512) ch = 16;
    /* Bound scratch memory and work even for bogus terminal geometry. */
    int w = cols > 4096 / cw ? 4096 : cols * cw;
    int h = rows > 4096 / ch ? 4096 : rows * ch;
    if (w <= 0 || h <= 0) return;
    unsigned char *mask = malloc((size_t)w * 64);
    if (!mask) {
        out->failed = 1;
        return;
    }
    unsigned paper = out->theme.index ? palettes[out->theme.index - 1].paper : 0x181818;
    char seq[64];
    snprintf(seq, sizeof seq, "\033P0;1;0q\"1;1;%d;%d", w, h);
    literal(out, seq);
    int defined[64] = {0};
    for (int y = 0; y < h && !out->failed; y += 6) {
        if (y) literal(out, "-");
        int last[64] = {0};
        memset(mask, 0, (size_t)w * 64);
        for (int dy = 0; dy < 6 && y + dy < h; dy++) {
            /* Include every source pixel when shrinking. Center sampling
               alone can discard an entire one-pixel connector or border. */
            int top = first + (y + dy) * (end - first) / h;
            int bottom = first + (y + dy + 1) * (end - first) / h;
            if (bottom <= top) bottom = top + 1;
            for (int x = 0; x < w; x++) {
                int left = pan + x * width / w, right = pan + (x + 1) * width / w;
                if (right <= left) right = left + 1;
                unsigned red = 0, green = 0, blue = 0;
                for (int sy = top; sy < bottom; sy++) {
                    for (int sx = left; sx < right; sx++) {
                        unsigned color = sample(c, sx, sy, c->width, c->height, paper);
                        red += color >> 16;
                        green += (color >> 8) & 255;
                        blue += color & 255;
                    }
                }
                unsigned count = (right - left) * (bottom - top);
                unsigned rgb = (red / count << 16) | (green / count << 8) | (blue / count);
                int k = ((rgb >> 18) & 48) | ((rgb >> 12) & 12) | ((rgb >> 6) & 3);
                mask[k * w + x] |= 1u << dy;
                last[k] = x + 1;
            }
        }
        int reset = 0;
        for (int k = 0; k < 64; k++) {
            if (!last[k]) continue;
            if (reset) literal(out, "$");
            reset = 1;
            if (!defined[k]) {
                snprintf(seq, sizeof seq, "#%d;2;%d;%d;%d", k, (k >> 4) * 100 / 3,
                         ((k >> 2) & 3) * 100 / 3, (k & 3) * 100 / 3);
                defined[k] = 1;
            } else
                snprintf(seq, sizeof seq, "#%d", k);
            literal(out, seq);
            const unsigned char *line = mask + k * w;
            for (int i = 0, j; i < last[k]; i = j) {
                for (j = i + 1; j < last[k] && line[j] == line[i] && j - i < 255; j++) {
                }
                if (j - i >= 4) {
                    snprintf(seq, sizeof seq, "!%d%c", j - i, 63 + line[i]);
                    literal(out, seq);
                } else {
                    memset(seq, 63 + line[i], j - i);
                    put(out, seq, j - i);
                }
            }
        }
    }
    literal(out, "\033\\");
    free(mask);
}

static void place_image(Page *out, Charts *charts, Chart *c, int y, int x, int top, int rows,
                        int total, int cols, int pan, int full)
{
    int first = full ? top * 2 : top * c->height / total;
    int end = full ? (top + rows) * 2 : (top + rows) * c->height / total;
    if (end > c->height) end = c->height;
    if (charts->graphics == GRAPHICS_SIXEL) {
        int width = full ? cols : c->width;
        if (first >= end || width <= 0 || pan < 0 || pan > c->width - width) return;
        move_to(out, y, x);
        sixel(out, charts, c, first, end, pan, width, cols, rows);
        return;
    }
    if (charts->graphics == GRAPHICS_ITERM) {
        int width = full ? cols : c->width;
        if (first >= end || width <= 0 || pan < 0 || pan > c->width - width) return;
        int size = 0;
        const unsigned char *pixels = c->pixels + ((size_t)first * c->width + pan) * 4;
        unsigned char *png =
            stbi_write_png_to_mem(pixels, c->width * 4, width, end - first, 4, &size);
        if (!png) {
            out->failed = 1;
            return;
        }
        char header[128];
        snprintf(header, sizeof header,
                 "\033]1337;File=inline=1;size=%d;width=%d;height=%d;preserveAspectRatio=0:", size,
                 cols, rows);
        move_to(out, y, x);
        literal(out, header);
        base64(out, png, (size_t)size);
        literal(out, "\007");
        free(png);
        return;
    }
    unsigned i = 0;
    while (i < 32 && charts->cache[i] != c) i++;
    if (i == 32) return;
    if (!c->uploaded) {
        upload(out, c, KITTY_BASE + i);
        charts->sent |= UINT32_C(1) << i;
        c->uploaded = 1;
    }
    char seq[160];
    snprintf(seq, sizeof seq, "\033_Ga=p,i=%u,q=2,C=1,x=%d,y=%d,w=%d,h=%d,c=%d,r=%d\033\\",
             KITTY_BASE + i, pan, first, full ? cols : c->width, end - first, cols, rows);
    move_to(out, y, x);
    literal(out, seq);
}

static void paint_image(Page *p, const Chart *c, size_t row, int pan, int width, int full,
                        int selected)
{
    unsigned paper = p->theme.index ? palettes[p->theme.index - 1].paper : 0x181818;
    int w = full ? c->width : image_width(c, p->width);
    int h = full ? c->height : image_height(c, w);
    unsigned prev_top = 0, prev_bottom = 0;
    if (selected) literal(p, "\033[7m");
    for (int x = pan; x < w && x - pan < width; x++) {
        unsigned top = sample(c, x, (int)row * 2, w, h, paper);
        unsigned bottom = sample(c, x, (int)row * 2 + 1, w, h, paper);
        if (x == pan || top != prev_top || bottom != prev_bottom) {
            char color[64];
            snprintf(color, sizeof color, "\033[38;2;%u;%u;%u;48;2;%u;%u;%um", top >> 16,
                     (top >> 8) & 255, top & 255, bottom >> 16, (bottom >> 8) & 255, bottom & 255);
            literal(p, color);
            prev_top = top;
            prev_bottom = bottom;
        }
        literal(p, "▀");
    }
    literal(p, p->theme.index ? p->theme.paper : "\033[0m");
}

static void paint_chart(Page *p, const Chart *chart, size_t row, int pan, int width, int selected)
{
    const char *s = chart->text + chart->offset[row];
    size_t n = chart->offset[row + 1] - chart->offset[row] - 1;
    ViewLine l = {.data = s, .length = n};
    size_t run = 0;
    paint_text(p, &l, 0, n, 0, 0, pan, width, 0, selected ? n : 0, &run);
}

#ifdef XIE_RATEX
/* Reserve exactly the columns of the text projection. A split expression
   or selection stays textual so no placement obscures the next line. */
static int paint_formulas(Page *p, Page *owner, const ViewLine *l, CellSpan cell, int y, int base,
                          int width, int pan, size_t left, size_t right)
{
    if (!owner->charts.graphics || owner->charts.overlay || !l->rich.nformulas) return 0;
    size_t run = 0, begin = cell.begin;
    int x = cell.x;
    for (size_t i = 0; i < l->rich.nformulas; i++) {
        InlineMathSource span = l->rich.formulas[i];
        xie_display_run part = l->rich.runs[span.run];
        size_t end = part.start + part.len;
        if (part.start < begin || end > cell.end || (left < end && right > part.start)) continue;
        if (p->matched_line == l && memchr(p->matches + part.start, 1, part.len)) continue;
        Chart *c = chart_inline(&owner->charts, l, owner->source, i);
        if (!c || !c->done || !c->pixels) continue;
        int start = x, finish = x;
        for (size_t at = begin; at < end;) {
            if (at == part.start) start = finish;
            size_t n;
            finish += abs(text_cells(l->data + at, &n, finish - cell.x));
            at += n;
        }
        if (finish <= start || start < pan || finish - pan > width) continue;
        paint_text(p, l, begin, part.start, x, cell.x, pan, width, left, right, &run);
        place_image(p, &owner->charts, c, y, base + start - pan, 0, 1, 1, finish - start, 0, 0);
        if (end < cell.end) move_to(p, y, base + finish - pan);
        x = finish;
        begin = end;
    }
    if (begin == cell.begin) return 0;
    if (begin < cell.end)
        paint_text(p, l, begin, cell.end, x, cell.x, pan, width, left, right, &run);
    return 1;
}
#endif

static void paint_table(Page *p, Page *owner, const TuiTable *t, TuiRow r, const ViewLine *l, int y,
                        size_t left, size_t right, int full, int pan)
{
    (void)owner;
    const TableLine *line = &t->lines[r.line - t->first];
    const TableColumn *cols = full ? t->natural : t->cols;
    int width = full ? t->natural_width : t->width;
    int base =
        full ? (width < p->available ? (p->available - width) / 2 : 0) : margin(p, r) + p->gutter;
    size_t run = 0;
    for (size_t j = 0; j <= t->count; j++) {
        int x = j == t->count ? width - 1 : cols[j].x;
        if (x - pan >= p->available) break;
        if (x >= pan) {
            move_to(p, y, base + x - pan);
            literal(p, p->theme.index ? p->theme.accent : "\033[0;36m");
            literal(p, l->separator ? (j == 0 ? "├" : j == t->count ? "┤" : "┼") : "│");
        }
        if (j == t->count) break;
        if (x + cols[j].width + 3 <= pan) continue;
        if (l->separator) {
            int first = x + 1 < pan ? pan : x + 1;
            int end = x + cols[j].width + 3;
            if (first >= end || first - pan >= p->available) continue;
            move_to(p, y, base + first - pan);
            literal(p, p->theme.index ? p->theme.accent : "\033[0;36m");
            for (int k = first; k < end && k - pan < p->available; k++) literal(p, "─");
        } else if (j < line->count && r.part < line->cells[j].count) {
            CellSpan span =
                full ? table_full_cell(&cols[j], l, j, r.part) : line->cells[j].spans[r.part];
            if (span.x - pan >= p->available) continue;
            move_to(p, y, base + (span.x > pan ? span.x - pan : 0));
            int drawn = 0;
#ifdef XIE_RATEX
            drawn = paint_formulas(p, owner, l, span, y, base, p->available, pan, left, right);
#endif
            if (!drawn)
                paint_text(p, l, span.begin, span.end, span.x, span.x, pan, p->available, left,
                           right, &run);
            if (span.ellipsis && span.ellipsis >= pan && span.ellipsis - pan < p->available) {
                const TableCell *cell = &line->cells[j];
                size_t end =
                    r.part + 1 < cell->count ? cell->spans[r.part + 1].begin - 1 : cell->right;
                move_to(p, y, base + span.ellipsis - pan);
                if (left < end && right > span.end)
                    literal(p, "\033[0;7m");
                else if (p->matched_line == l && memchr(p->matches + span.end, 1, end - span.end))
                    literal(p, "\033[0;30;103m");
                else
                    literal(p, p->theme.index ? p->theme.accent : "\033[0;36m");
                literal(p, "…");
            }
        }
    }
}

static int label(Page *p, const char *s, int x, int cols);

/* Use the existing code margins. The source delimiters, line numbers and
   hit testing stay in the same cells as in the unframed editor. */
static void code_frame(Page *p, const ViewLine *l, int y, int pan)
{
    if (l->expanded || p->available <= 8) return;
    int first = l->start == l->range_start;
    int edge = p->gutter + p->available - 1;
    move_to(p, y, p->gutter);
    if (p->theme.index) {
        literal(p, p->theme.paper);
        literal(p, p->theme.accent);
    } else
        literal(p, "\033[0;36m");
    if (!frame_edge(l)) {
        literal(p, "│");
        move_to(p, y, edge);
        literal(p, "│");
        return;
    }
    literal(p, first ? "┌─" : "└─");
    int used = 0;
    int width = row_width(p, l);
    text_fit(l->data, 0, l->length, pan > INT_MAX - width ? INT_MAX : width + pan, &used);
    int x = p->gutter + 2 + (used > pan ? used - pan : 0);
    move_to(p, y, x);
    if (l->frontmatter && first && edge - x >= 13) {
        const char *title = edge - x >= 18
                                ? (l->data[0] == '+' ? " frontmatter TOML " : " frontmatter YAML ")
                                : " frontmatter ";
        literal(p, title);
        x += (int)strlen(title);
    }
    static const char rule[] = "────────────────";
    while (x < edge) {
        int n = edge - x < 16 ? edge - x : 16;
        put(p, rule, (size_t)n * (sizeof("─") - 1));
        x += n;
    }
    literal(p, first ? "┐" : "┘");
}

static const char *math_reason(int frame)
{
    if (frame & FRAME_TEXT) return " Math: no graphics ";
    if (frame & FRAME_FAILED) return " Math: render failed ";
    if (frame & FRAME_UNAVAILABLE) return " Math: no RaTeX ";
    return NULL;
}

static void math_frame(Page *p, TuiRow row, int y)
{
    int first = row.math_frame & FRAME_FIRST, last = row.math_frame & FRAME_LAST;
    int width = p->available, left = margin(p, row);
    if (width <= 8 || left < 1) return;
    const ViewLine *l = &p->view.lines[row.line];
    int blank = !row.chart && row.start == row.end && !row.fraction;
    const char *title = last ? math_reason(row.math_frame) : NULL;
    if (!title && first) title = " math ";
    /* Only use unoccupied cells. A wide matrix can pan independently. */
    if (title && !blank) {
        int room = width - left - 2 - (int)strlen(title);
        int used;
        if (room < 0 ||
            (row.chart      ? image_width(row.chart, p->width) > room
             : row.fraction ? abs(row.fraction) > room
                            : text_fit(l->data, row.start, row.end, room, &used) != row.end))
            title = NULL;
    }
    if (title && (int)strlen(title) > width - 2) title = NULL;
    move_to(p, y, p->gutter);
    if (p->theme.index) {
        literal(p, p->theme.paper);
        literal(p, p->theme.accent);
    } else
        literal(p, "\033[0;36m");
    literal(p, first && last ? "│" : first ? "┌" : last ? "└" : "│");
    if (blank && (first || last)) {
        int x = 1;
        if (title) {
            literal(p, title);
            x += (int)strlen(title);
        }
        for (; x < width - 1; x++) literal(p, "─");
    } else {
        move_to(p, y, p->gutter + width - 1 - (title ? (int)strlen(title) : 0));
        if (title) literal(p, title);
    }
    literal(p, first && last ? "│" : first ? "┐" : last ? "┘" : "│");
}

static void paint_row(Page *p, size_t index, const Edit *e, int y)
{
    TuiRow r = p->rows[index];
    ViewLine *l = &p->view.lines[r.line];
    if (p->gutter) {
        char number[40];
        if (r.chart      ? !r.part || p->rows[index - 1].line != r.line
            : r.table    ? !r.part
            : r.fraction ? r.start == 1
                         : !r.start) {
            snprintf(number, sizeof number, "\033[2m%*zu \033[0m", p->gutter - 1, l->number);
            literal(p, number);
            if (p->theme.index) literal(p, p->theme.paper);
        } else
            put(p, "                        ", (size_t)p->gutter);
        if (r.math_frame || l->kind == XIE_BLOCK_CODE) move_to(p, y, p->gutter + margin(p, r));
    }
    if (r.indent) {
        int pad = r.indent - (r.start ? 0 : indent(l));
        for (int j = 0; j < pad; j++) literal(p, " ");
        if (!r.start && l->level && l->level <= 3) {
            static const char *const bars[] = {"█ ", "▌ ", "▎ "};
            style(p, l, 0, 0);
            literal(p, bars[l->level - 1]);
            literal(p, p->theme.index ? p->theme.paper : "\033[0m");
        } else if (!r.start && l->marker == MARK_BULLET) {
            static const char *const bullets[] = {"• ", "◦ ", "▪ "};
            literal(p, p->theme.index ? p->theme.accent : "\033[36m");
            literal(p, bullets[l->list_depth % 3]);
            literal(p, p->theme.index ? p->theme.paper : "\033[0m");
        } else if (!r.start && !l->ordinal)
            literal(p, l->marker == MARK_DONE     ? "[x] "
                       : l->marker == MARK_TASK   ? "[ ] "
                       : l->marker == MARK_OPEN   ? "▾ "
                       : l->marker == MARK_CLOSED ? "▸ "
                                                  : "│ ");
    }
    if (l->kind == XIE_BLOCK_HR && !l->expanded) {
        for (int x = 0; x < p->width; x++) literal(p, "─");
        return;
    }
    const ViewLine *active = &p->view.lines[p->rows[p->cursor].line];
    int pan = unwrapped(l) && l->range_start == active->range_start ? (int)p->pan : 0;
    size_t a = e->anchor, b = e->caret;
    if (a > b) {
        size_t tmp = a;
        a = b;
        b = tmp;
    }
    size_t left = 0, right = 0;
    if (r.chart) {
        if (r.chart->pixels && p->charts.graphics && !p->charts.overlay) return;
        size_t anchor = l->start + r.chart_offset;
        if (r.chart->pixels)
            paint_image(p, r.chart, r.part, 0, p->available, 0, a <= anchor && b > anchor);
        else
            paint_chart(p, r.chart, r.part, 0, p->available, a <= anchor && b > anchor);
        return;
    }
    if (a != b && a <= l->end && b > l->start) view_selection(l, a, b, &left, &right);
    if (r.fraction < 0) {
        style(p, l, XIE_RUN_MATH, left < r.end && right > r.start);
        for (int j = 0; j < -r.fraction; j++) literal(p, "─");
        return;
    }
    if (r.table) {
        const TuiTable *t = &p->tables[r.table - 1];
        if (t->collapsed || r.part == t->lines[r.line - t->first].height) {
            int selected = t->collapsed && a != b && a < p->view.lines[t->last].end && b > l->start;
            literal(p, selected ? "\033[7m" : "\033[2m");
            const char *hint = t->collapsed && p->available >= 25 ? "[Table too narrow: Enter]"
                               : p->available >= 18               ? "[Enter full table]"
                               : p->available >= 11               ? "Table Enter"
                               : p->available >= 5                ? "Enter"
                                                                  : "↵";
            label(p, hint, 0, p->available);
            literal(p, "\033[0m");
            return;
        }
        int shift = p->rows[p->cursor].table == r.table ? (int)p->pan : 0;
        paint_table(p, p, t, r, l, y, left, right, 0, shift);
        return;
    }
#ifdef XIE_RATEX
    if (!pan && !r.fraction &&
        paint_formulas(p, p, l, (CellSpan){r.start, r.end, r.indent, 0}, y,
                       margin(p, r) + p->gutter, row_width(p, l), 0, left, right))
        return;
#endif
    size_t run = 0;
    paint_text(p, l, r.start, r.end, r.indent, r.indent, pan,
               r.fraction ? p->available : row_width(p, l), left, right, &run);
    if (l->kind == XIE_BLOCK_CODE) code_frame(p, l, y, pan);
}

int page_render(Page *p, const Edit *doc, const char *status, int cols)
{
    return page_render_find(p, doc, status, cols, NULL);
}

int page_render_find(Page *p, const Edit *doc, const char *status, int cols, const char *query)
{
    p->output.len = 0;
    p->failed = 0;
    p->math_error = p->fence_math_error;
    const char *fallback = NULL;
    const Chart *active = p->charts.active;
    /* The worker owns the render output until charts_finish. Only read
       the request metadata and the main thread's current document flag. */
    if (active && active->needed && !active->image && !active->formula)
        fallback = " Rendering Mermaid ";
    p->matched_line = NULL;
    size_t query_bytes = query ? strlen(query) : 0;
    size_t previous = SIZE_MAX;
    clear_placements(p, &p->charts, 0);
    literal(p, "\033[?25l");
    for (int y = 0; y < p->height; y++) {
        move_to(p, y, 0);
        literal(p, p->theme.index ? p->theme.paper : "\033[0m");
        literal(p, "\033[2K");
        if (p->first + y < p->count) {
            TuiRow row = p->rows[p->first + y];
            if (!fallback && row.chart && !p->charts.graphics) fallback = p->graphics_hint;
            if (!fallback && row.math_frame) fallback = math_reason(row.math_frame);
            if (query_bytes && row.line != previous) {
                previous = row.line;
                const ViewLine *line = &p->view.lines[row.line];
                p->matched_line = !row.chart && view_matches(doc, line, query, query_bytes,
                                                             &p->matches, &p->match_capacity)
                                      ? line
                                      : NULL;
            }
            if (!p->gutter || (!row.math_frame && p->view.lines[row.line].kind != XIE_BLOCK_CODE))
                move_to(p, y, margin(p, row));
            paint_row(p, p->first + y, doc, y);
            if (row.math_frame) math_frame(p, row, y);
        }
    }
    p->matched_line = NULL;
    if (p->charts.graphics && !p->charts.overlay) {
        for (int y = 0; y < p->height && p->first + y < p->count; y++) {
            TuiRow r = p->rows[p->first + y];
            if (!r.chart || !r.chart->pixels) continue;
            int w = image_width(r.chart, p->width);
            int total = (image_height(r.chart, w) + 1) / 2;
            int n = total - (int)r.part;
            if (n > p->height - y) n = p->height - y;
            place_image(p, &p->charts, r.chart, y, margin(p, r) + p->gutter, (int)r.part, n, total,
                        w, 0, 0);
            y += n - 1;
        }
    }
    move_to(p, p->height, 0);
    literal(p, p->theme.index ? p->theme.status : "\033[0;30;46m");
    literal(p, "\033[2K");
    int x = 0;
    if (p->image_error && cols >= 17 && status[0] && status[1] == '[') {
        literal(p, " Image failed ");
        x = 14;
    } else if (p->chart_error && cols >= 17 && status[0] && status[1] == '[') {
        literal(p, " Mermaid source ");
        x = 16;
    } else if (p->math_error && cols >= 14 && status[0] && status[1] == '[') {
        literal(p, " Math source ");
        x = 13;
    } else if (fallback && (int)strlen(fallback) < cols && status[0] && status[1] == '[') {
        literal(p, fallback);
        x = (int)strlen(fallback);
    }
    while (*status) {
        size_t n;
        int w = text_cells(status, &n, x);
        if (x + abs(w) > cols) break;
        glyph(p, status, n, w);
        x += abs(w);
        status += n;
    }
    literal(p, "\033[0m");
    int col = margin(p, p->rows[p->cursor]) + p->gutter + p->column - (int)p->pan;
    move_to(p, (int)(p->cursor - p->first), col < cols ? col : cols - 1);
    literal(p, "\033[?25h");
    return !p->failed;
}

static int label(Page *p, const char *s, int x, int cols)
{
    while (*s && x < cols) {
        size_t n;
        int w = text_cells(s, &n, x);
        if (x + abs(w) > cols) break;
        glyph(p, s, n, w);
        x += abs(w);
        s += n;
    }
    return x;
}

int cell_open(TableEdit *t, const Page *p, const Edit *doc)
{
    if (p->view.mode != VIEW_HYBRID || p->cursor >= p->count) return 0;
    const ViewLine *line = &p->view.lines[p->rows[p->cursor].line];
    return cell_begin(t, line, doc, math_text);
}

int cell_draw(TableEdit *t, Page *p, int cols, int rows, const char *notice)
{
    if (!page_layout(p, &t->draft, VIEW_PREVIEW, t->left, cols, rows, 0, 0, t->rebuild)) return 0;
    t->rebuild = 0;
    if (!page_render(p, &t->draft, "", cols)) return 0;
    char prefix[96];
    snprintf(prefix, sizeof prefix, " Cell %zu,%zu ", t->row ? t->row : 1, t->col + 1);
    if (!t->row) snprintf(prefix, sizeof prefix, " Header %zu ", t->col + 1);
    move_to(p, p->height, 0);
    literal(p, p->theme.index ? p->theme.status : "\033[0;30;46m");
    literal(p, "\033[2K");
    int x = label(p, notice ? notice : prefix, 0, cols / 2);
    Edit *f = &t->field;
    int caret, width = cols - x, pan = 0;
    text_fit(f->text.data, 0, f->caret, INT_MAX, &caret);
    if (caret >= width) pan = caret - width + 1;
    size_t a = f->anchor, b = f->caret;
    if (a > b) {
        size_t swap = a;
        a = b;
        b = swap;
    }
    ViewLine field = {.data = f->text.data, .length = f->text.len};
    size_t run = 0;
    paint_text(p, &field, 0, field.length, 0, 0, pan, width, a, b, &run);
    int used;
    text_fit(field.data, 0, field.length, INT_MAX, &used);
    if (used - pan < width - 1) {
        literal(p, p->theme.index ? p->theme.status : "\033[0;30;46m");
        label(p, "  Tab Next  Enter Apply  Esc Cancel  ^N/D Row +/-  ^G/K Col +/-  ^L Align",
              x + used - pan, cols);
    }
    literal(p, "\033[0m");
    move_to(p, p->height, x + caret - pan);
    return !p->failed;
}

int page_table_open(const Page *p, TableViewer *v)
{
    if (p->cursor < p->count && p->rows[p->cursor].chart) {
        *v = (TableViewer){.chart = p->rows[p->cursor].chart};
        return 1;
    }
    for (size_t i = p->first; i < p->count && i - p->first < (size_t)p->height; i++) {
        if (p->rows[i].chart) {
            *v = (TableViewer){.chart = p->rows[i].chart};
            return 1;
        }
        if (p->rows[i].table) {
            *v = (TableViewer){.table = p->rows[i].table};
            return 1;
        }
    }
    return 0;
}

void page_table_scroll(TableViewer *v, int dx, int dy)
{
    long long x = (long long)v->pan + dx;
    v->pan = x < 0 ? 0 : x > v->max_pan ? v->max_pan : (int)x;
    if (v->top > v->last) v->top = v->last;
    if (dy < 0) {
        size_t up = (size_t)-(long long)dy;
        v->top = up > v->top ? 0 : v->top - up;
    } else
        v->top += (size_t)dy > v->last - v->top ? v->last - v->top : (size_t)dy;
}

void page_table_column(const Page *p, TableViewer *v, int forward)
{
    if (!v->table || v->table > p->table_count) return;
    const TuiTable *t = &p->tables[v->table - 1];
    /* Binary search natural column rules, including when the preceding
       move stopped inside a wide cell. The final stop is the right edge. */
    size_t lo = 0, hi = t->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int x = t->natural[mid].x;
        if (x < v->pan || (forward && x == v->pan))
            lo = mid + 1;
        else
            hi = mid;
    }
    if (!forward)
        v->pan = lo ? t->natural[lo - 1].x : 0;
    else
        v->pan = lo < t->count && t->natural[lo].x < v->max_pan ? t->natural[lo].x : v->max_pan;
}

int page_table_outside(const TableViewer *v, int x, int y)
{
    return v->table && (x < v->left || x >= v->right || y < 0 || y >= v->bottom);
}

int page_table_draw(Page *p, TableViewer *v, int cols, int rows)
{
    if (cols < 1 || rows < 2) return 0;
    if (v->chart) {
        Chart *c = v->chart;
        Page canvas = {.theme = p->theme, .available = cols, .output = p->output};
        canvas.output.len = 0;
        clear_placements(&canvas, &p->charts, 0);
        int width = c->width;
        for (size_t i = 0; !c->pixels && i < c->rows; i++) {
            int w;
            text_fit(c->text, c->offset[i], c->offset[i + 1] - 1, 0x7fffffff, &w);
            if (w > width) width = w;
        }
        v->height = rows - 1;
        v->last = c->rows > (size_t)v->height ? c->rows - v->height : 0;
        v->max_pan = width > cols ? width - cols : 0;
        page_table_scroll(v, 0, 0);
        literal(&canvas, "\033[?25l");
        for (int y = 0; y < rows - 1; y++) {
            move_to(&canvas, y, 0);
            literal(&canvas, canvas.theme.index ? canvas.theme.paper : "\033[0m");
            literal(&canvas, "\033[2K");
            if (v->top + y >= c->rows) continue;
            if (c->pixels && p->charts.graphics) continue;
            if (c->pixels)
                paint_image(&canvas, c, v->top + y, v->pan, cols, 1, 0);
            else
                paint_chart(&canvas, c, v->top + y, v->pan, cols, 0);
        }
        if (c->pixels && p->charts.graphics) {
            int n = (int)(c->rows - v->top);
            place_image(&canvas, &p->charts, c, 0, 0, (int)v->top, n < v->height ? n : v->height,
                        (int)c->rows, cols < width ? cols : width, v->pan, 1);
        }
        move_to(&canvas, rows - 1, 0);
        literal(&canvas, canvas.theme.index ? canvas.theme.status : "\033[0;30;46m");
        literal(&canvas, "\033[2K");
        char status[128];
        snprintf(status, sizeof status, " %s %zu/%zu  x%d/%d  Esc Close%s",
                 c->image     ? "Image"
                 : c->formula ? "Formula"
                              : "Mermaid",
                 v->top + 1, c->rows, v->pan, v->max_pan, c->image ? "  F8 Original" : "");
        label(&canvas, status, 0, cols);
        literal(&canvas, "\033[0m");
        p->output = canvas.output;
        return !canvas.failed;
    }
    if (!v->table || v->table > p->table_count) return 0;
    const TuiTable *t = &p->tables[v->table - 1];
    /* Borrow only the output buffer. The document's wrapped rows, sidebar
       offset, cursor, and scroll position stay intact throughout the modal. */
    Page canvas = {.theme = p->theme, .available = cols, .output = p->output};
    canvas.output.len = 0;
    clear_placements(&canvas, &p->charts, 0);
    literal(&canvas, "\033[?25l");
    TableWindow window = view_table_window(&p->view, t->first, t->last, (size_t)rows - 1);
    size_t count = window.rows;
    int title = (int)window.pinned;
    int header = title + (title && window.page >= 2);
    v->height = rows - header - 1;
    v->cols = cols;
    v->left = t->natural_width < cols ? (cols - t->natural_width) / 2 : 0;
    v->right = v->left + (t->natural_width < cols ? t->natural_width : cols);
    v->bottom = header + (count < (size_t)v->height ? (int)count : v->height);
    v->last = count > (size_t)v->height ? count - (size_t)v->height : 0;
    v->max_pan = t->natural_width > cols ? t->natural_width - cols : 0;
    page_table_scroll(v, 0, 0);
    for (int y = 0; y < rows - 1; y++) {
        move_to(&canvas, y, 0);
        literal(&canvas, canvas.theme.index ? canvas.theme.paper : "\033[0m");
        literal(&canvas, "\033[2K");
        size_t index = t->first, part = (size_t)y;
        if (y >= header) {
            part = v->top + (size_t)(y - header);
            if (part >= count) continue;
            index = view_table_line(&p->view, t->first, t->last, window, &part);
        } else if (y >= title) {
            index++;
            part = 0;
        }
        if (index <= t->last)
            paint_table(&canvas, p, t, (TuiRow){.line = index, .part = part}, &p->view.lines[index],
                        y, 0, 0, 1, v->pan);
    }
    move_to(&canvas, rows - 1, 0);
    literal(&canvas, canvas.theme.index ? canvas.theme.status : "\033[0;30;46m");
    literal(&canvas, "\033[2K");
    char status[128];
    snprintf(status, sizeof status, " Table %zu/%zu  x%d/%d  %zu cols  %s  Esc Close",
             count && v->height ? v->top + 1 : 0, count, v->pan, v->max_pan, t->count,
             p->compact_tables ? "h/l Cell  H/L 10" : "h/l Column  H/L Half");
    label(&canvas, status, 0, cols);
    literal(&canvas, "\033[0m");
    p->output = canvas.output;
    return !canvas.failed;
}

/* Use the same fixed cell boundaries for rendering and pointer events.
   Keep the active tab visible without shifting the strip on every switch. */
int page_tabs(Page *p, const Tabs *tabs, int cols)
{
    p->tab_count = 0;
    if (!p->top || cols < 12 || tabs->count < 2) return 1;
    size_t active = tabs_index(tabs);
    if (active >= tabs->count) return 0;
    size_t shown = (size_t)cols / 12;
    if (shown > tabs->count) shown = tabs->count;
    int width = cols / (int)shown;
    p->tab_width = width = width > 24 ? 24 : width;
    p->tab_count = shown;
    if (p->tab_first > tabs->count - shown) p->tab_first = tabs->count - shown;
    if (active < p->tab_first) p->tab_first = active;
    if (active - p->tab_first >= shown) p->tab_first = active - shown + 1;
    literal(p, "\033[?25l\033[1;1H");
    literal(p, p->theme.index ? p->theme.panel : "\033[0m");
    literal(p, "\033[2K");
    for (size_t i = 0; i < shown; i++) {
        size_t index = p->tab_first + i;
        const Buffer *b = tabs->items[index];
        const char *path = b->file.path;
        const char *name = path ? strrchr(path, '/') : NULL;
        name = name ? name + 1 : path ? path : buffer_name(b);
        if (p->theme.index)
            literal(p, index == active ? p->theme.status : p->theme.panel);
        else
            literal(p, index == active ? "\033[0;30;46m" : "\033[0;7m");
        char prefix[32];
        snprintf(prefix, sizeof prefix, " %zu%c", index + 1,
                 b->file.external                  ? '!'
                 : xie_undo_clean(&b->doc.history) ? ' '
                                                   : '*');
        int x = label(p, prefix, 0, width - 3);
        x = label(p, name, x, width - 3);
        while (x++ < width - 3) literal(p, " ");
        literal(p, " × ");
    }
    literal(p, "\033[0m");
    int col = margin(p, p->rows[p->cursor]) + p->gutter + p->column - (int)p->pan;
    move_to(p, (int)(p->cursor - p->first), col < cols - p->side ? col : cols - p->side - 1);
    literal(p, "\033[?25h");
    return !p->failed;
}

Buffer *page_tab_hit(const Page *p, const Tabs *tabs, int x, int *close)
{
    *close = 0;
    if (!p->top || !p->tab_width || x < 0) return NULL;
    size_t slot = (size_t)(x / p->tab_width);
    if (slot >= p->tab_count || p->tab_first + slot >= tabs->count) return NULL;
    *close = x % p->tab_width == p->tab_width - 2;
    return tabs->items[p->tab_first + slot];
}

static void note_color(Page *p, NoteState state, int selected)
{
    if (state != NOTE_ADDED && state != NOTE_MODIFIED) return;
    if (p->theme.index) {
        if (selected) {
            literal(p, p->theme.panel);
            literal(p, "\033[7m");
        }
        if (state == NOTE_ADDED)
            literal(p, p->theme.dark ? "\033[38;2;117;222;149m" : "\033[38;2;20;123;57m");
        else
            literal(p, p->theme.dark ? "\033[38;2;255;208;94m" : "\033[38;2;148;94;0m");
    } else {
        if (selected) literal(p, "\033[0;7m");
        literal(p, state == NOTE_ADDED ? "\033[32m" : "\033[33m");
    }
}

int page_tree(Page *p, Sidebar *s, int width, int right, int focused, int cols)
{
    if (!width) return 1;
    Tree *t = &s->tree;
    int offset = p->offset;
    p->offset = 0;
    int x0 = right ? cols - width : 0;
    size_t height = (size_t)p->height - 1;
    if (t->first > t->selected) t->first = t->selected;
    if (height && t->selected - t->first >= height) t->first = t->selected - height + 1;
    literal(p, "\033[?25l");
    for (int y = 0; y < p->height; y++) {
        move_to(p, y, x0);
        size_t row = t->first + (size_t)y - 1;
        int selected = y && row < t->visible && row == t->selected;
        if (p->theme.index)
            literal(p, selected ? p->theme.status : p->theme.panel);
        else
            literal(p, selected && focused ? "\033[0;30;46m"
                       : selected          ? "\033[0;7m"
                                           : "\033[0;37;44m");
        int x = 0;
        if (!y) {
            const char *title = s->job                      ? " Files ..."
                                : s->failed                 ? " Files ! F5"
                                : changes_partial(s->watch) ? " Files  F5"
                                                            : " Files";
            x = label(p, title, 0, width);
        } else if (row < t->visible) {
            TreeNode *n = &t->nodes[t->rows[row]];
            note_color(p, n->state, selected);
            size_t depth = n->depth;
            while (depth-- && x + 7 < width) {
                literal(p, "  ");
                x += 2;
            }
            x = label(p,
                      n->state == NOTE_MODIFIED ? "M"
                      : n->state == NOTE_ADDED  ? "+"
                                                : " ",
                      x, width);
            x = label(p,
                      n->folder                    ? (n->expanded ? "- " : "+ ")
                      : t->rows[row] == t->current ? "* "
                                                   : "  ",
                      x, width);
            for (size_t i = 0; i < n->length;) {
                size_t len;
                int w = text_cells(n->name + i, &len, x);
                if (x + abs(w) > width || len > n->length - i) break;
                glyph(p, n->name + i, len, w);
                x += abs(w);
                i += len;
            }
        }
        while (x++ < width) literal(p, " ");
    }
    literal(p, "\033[0m");
    p->offset = offset;
    if (!focused) {
        int col = margin(p, p->rows[p->cursor]) + p->gutter + p->column - (int)p->pan;
        move_to(p, (int)(p->cursor - p->first), col < cols - width ? col : cols - width - 1);
        literal(p, "\033[?25h");
    }
    return !p->failed;
}

int page_suggest(Page *p, const Completion *c, int cols)
{
    if (!c->count || p->height < 2) return 1;
    int y = (int)(p->cursor - p->first);
    int below = p->height - 1 - y;
    int rows = below >= y ? below : y;
    if (rows > 6) rows = 6;
    if ((size_t)rows > c->count) rows = (int)c->count;
    int top = below >= rows ? y + 1 : y - rows;
    int col = margin(p, p->rows[p->cursor]) + p->gutter + p->column - (int)p->pan;
    int width = cols < 42 ? cols : 42;
    int left = col + width > cols ? cols - width : col;
    size_t first = c->selected / (size_t)rows * (size_t)rows;
    if (first + (size_t)rows > c->count) first = c->count - (size_t)rows;
    literal(p, "\033[?25l");
    for (int i = 0; i < rows; i++) {
        size_t index = first + (size_t)i;
        move_to(p, top + i, left);
        if (p->theme.index)
            literal(p, index == c->selected ? p->theme.status : p->theme.panel);
        else
            literal(p, index == c->selected ? "\033[0;30;46m" : "\033[0;37;44m");
        int x = label(p, index == c->selected ? "> " : "  ", left, left + width);
        x = label(p, c->items[index].value, x, left + width);
        while (x++ < left + width) literal(p, " ");
    }
    literal(p, "\033[0m");
    move_to(p, y, col < cols ? col : cols - 1);
    literal(p, "\033[?25h");
    return !p->failed;
}

/* Measure only through the first match or the right edge. A full-line
   preview may have megabytes of text before the match. */
static void project_label(Page *p, Choice *c, int selected, int x, int cols)
{
    if (!c->manual_pan) {
        c->pan = 0;
        if (selected && c->hit_end && x < cols) {
            int end = x;
            for (size_t i = 0; i < c->hit_end;) {
                size_t n;
                int w = abs(text_cells(c->label + i, &n, end));
                if (w > cols - end) {
                    c->pan = c->hit;
                    break;
                }
                end += w;
                i += n;
            }
            if (c->pan) {
                /* Retain the path prefix when there is room for both.
                   Reserve up to four cells per tab in the match. */
                int room = cols - x, need = 0;
                for (size_t i = c->hit; i < c->hit_end && need < room;) {
                    size_t n;
                    int w = abs(text_cells(c->label + i, &n, 0));
                    need += w;
                    i += n;
                }
                if (room > need) {
                    int prefix = room - need - 1;
                    if (prefix > room / 2) prefix = room / 2;
                    x = label(p, c->label, x, x + prefix);
                    x = label(p, "…", x, cols);
                }
            }
        }
    }
    label(p, c->label + c->pan, x, cols);
}

int page_picker(Page *p, Picker *list, const char *query, const char *notice, int cols, int rows)
{
    p->top = p->offset = 0;
    p->height = rows - 1; /* Full-screen lists reclaim the tab row for pointer hits. */
    const char *names[] = {"Files", "Quick",       "Backlinks", "Links", "Graph",   "Search",
                           "Paths", "Choose link", "Tabs",      "Help",  "Outline", "Anchors"};
    char header[96];
    snprintf(header, sizeof header, " %s%s [%zu/%zu] ", names[list->kind],
             list->loading ? " scanning" : "", list->visible ? list->selected + 1 : 0,
             list->visible);
    if (list->kind == PROJECT || list->kind == PATHS)
        snprintf(header, sizeof header, " %s%s [%zu%s/%zu hits] %s%s ", names[list->kind],
                 list->loading ? " scanning" : "", list->visible, list->truncated ? "+" : "",
                 list->matches, strpbrk(query, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") ? "Aa" : "aA",
                 list->kind == PATHS ? ""
                 : !list->full_line  ? " Snippet"
                 : list->shortened   ? " Full (partial)"
                                     : " Full");
    p->output.len = 0;
    p->failed = 0;
    clear_placements(p, &p->charts, 0);
    literal(p, "\033[?25l");
    size_t height = (size_t)rows - 1;
    if (list->selected < list->first) list->first = list->selected;
    if (list->selected - list->first >= height) list->first = list->selected - height + 1;
    for (int y = 0; y < rows - 1; y++) {
        size_t i = list->first + y;
        move_to(p, y, 0);
        if (p->theme.index) {
            literal(p, i == list->selected && list->visible ? p->theme.status : p->theme.paper);
            literal(p, "\033[2K");
        } else
            literal(p,
                    i == list->selected && list->visible ? "\033[0;7m\033[2K" : "\033[0m\033[2K");
        if (i >= list->visible) {
            if (!y) label(p, list->loading ? " Scanning..." : " No matches", 0, cols);
            continue;
        }
        Choice c = list->items[list->rows[i]];
        char prefix[64];
        if (list->kind == OPEN_TABS) {
            snprintf(prefix, sizeof prefix, " %3zu %c ", list->rows[i] + 1,
                     c.tab->file.external                  ? '!'
                     : xie_undo_clean(&c.tab->doc.history) ? ' '
                                                           : '*');
        } else if (list->kind >= HEADINGS) {
            ReaderHeading h = list->outline.items[c.heading];
            snprintf(prefix, sizeof prefix, " %4zu %*s", h.line, (int)h.level * 2, "# ");
        } else
            snprintf(prefix, sizeof prefix, " %s ",
                     c.folder ? "+"
                     : c.tab  ? (xie_undo_clean(&c.tab->doc.history) ? "=" : "*")
                              : " ");
        note_color(p, c.state, i == list->selected);
        int x = label(p, prefix, 0, cols);
        if (list->kind == PROJECT)
            project_label(p, &list->items[list->rows[i]], i == list->selected, x, cols);
        else
            label(p, picker_label(list, i), x, cols);
    }
    move_to(p, rows - 1, 0);
    literal(p, p->theme.index ? p->theme.status : "\033[0;30;46m");
    literal(p, "\033[2K");
    int x = label(p, header, 0, cols);
    x = label(p, query, x, cols);
    if (notice)
        label(p, notice, x + 1, cols);
    else if (list->kind == SHORTCUTS)
        label(p, "  Type to filter  Esc Close", x, cols);
    else if (list->kind == OPEN_TABS && list->tab_commands)
        label(p, "  j/k Move  Enter Switch  x Close  / Filter  T Cancel", x, cols);
    else if (list->kind == OPEN_TABS)
        label(p, "  Enter Switch  Ctrl+W Close  Esc Cancel", x, cols);
    else if (list->root) {
        const char *hint = list->incomplete ? "  Partial scan  "
                           : !list->loading &&
                                   (list->kind < PROJECT || (list->kind < TARGETS && *query)) &&
                                   changes_partial(list->changes)
                               ? "  Watch limited: F5  "
                               : "  ";
        int start = label(p, hint, x, cols);
        label(p, list->root, start, cols);
    }
    literal(p, "\033[0m");
    move_to(p, rows - 1, x < cols ? x : cols - 1);
    literal(p, "\033[?25h");
    return !p->failed;
}

void page_free(Page *p)
{
    charts_free(&p->charts);
    highlight_free(&p->highlight);
    view_free(&p->view);
    discard_layout(&p->previous);
    xie_buf_free(&p->output);
    clear_tables(p);
    free(p->tables);
    free(p->matches);
    free(p->rows);
    *p = (Page){0};
}
