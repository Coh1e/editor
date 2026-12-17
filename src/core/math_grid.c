#include "core/math_text.h"
#include "text_cells.h"
#include "core/grow.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* Bound expansion of sparse grids: one long entry can otherwise force
   every other row to allocate the same amount of padding. */
enum { MAX_COLUMNS = 128, MAX_CELLS = 4096, MAX_BYTES = 1024 * 1024 };
enum { GRID_STYLE = 1u << 7 };

typedef struct {
    const char *name;
    const char *left[4], *right[4]; /* single, top, middle, bottom */
} Environment;

static const Environment environments[] = {{"matrix", {"", "", "", ""}, {"", "", "", ""}},
                                           {"pmatrix", {"(", "⎛", "⎜", "⎝"}, {")", "⎞", "⎟", "⎠"}},
                                           {"bmatrix", {"[", "⎡", "⎢", "⎣"}, {"]", "⎤", "⎥", "⎦"}},
                                           {"Bmatrix", {"{", "⎧", "⎪", "⎩"}, {"}", "⎫", "⎪", "⎭"}},
                                           {"vmatrix", {"│", "│", "│", "│"}, {"│", "│", "│", "│"}},
                                           {"Vmatrix", {"║", "║", "║", "║"}, {"║", "║", "║", "║"}},
                                           {"cases", {"{", "⎧", "⎪", "⎩"}, {"", "", "", ""}},
                                           {"aligned", {"", "", "", ""}, {"", "", "", ""}},
                                           {"gathered", {"", "", "", ""}, {"", "", "", ""}},
                                           {"smallmatrix", {"", "", "", ""}, {"", "", "", ""}},
                                           {"split", {"", "", "", ""}, {"", "", "", ""}},
                                           {"align", {"", "", "", ""}, {"", "", "", ""}},
                                           {"align*", {"", "", "", ""}, {"", "", "", ""}},
                                           {"gather", {"", "", "", ""}, {"", "", "", ""}},
                                           {"gather*", {"", "", "", ""}, {"", "", "", ""}},
                                           {"alignedat", {"", "", "", ""}, {"", "", "", ""}},
                                           {"alignat", {"", "", "", ""}, {"", "", "", ""}},
                                           {"alignat*", {"", "", "", ""}, {"", "", "", ""}}};

typedef struct {
    InlineView text;
    size_t line, start, end, row, column;
    int width;
} Entry;

typedef struct {
    const Environment *env;
    Entry *cells;
    size_t count, capacity, columns, rows;
    int widths[MAX_COLUMNS];
    Entry prefix;
} Grid;

int math_grid_line(const ViewLine *l)
{
    return l->rich.nruns == 1 && (l->rich.runs[0].style & GRID_STYLE);
}

static int blank(char c)
{
    return c == ' ' || c == '\t' || c == '\n';
}

/* A nested environment is one part of the enclosing cell. Its ampersands
   and row breaks are interpreted only when parsing that environment. */
static size_t environment_end(const char *s, size_t at, size_t end)
{
    unsigned level = 0;
    while (at < end) {
        if (s[at] != '\\') {
            at++;
            continue;
        }
        if (end - at >= 7 && !memcmp(s + at, "\\begin{", 7)) {
            level++;
            at += 7;
        } else if (end - at >= 5 && !memcmp(s + at, "\\end{", 5)) {
            at += 5;
            while (at < end && s[at] != '}') at++;
            if (at == end) return 0;
            if (!--level) return at + 1;
            at++;
        } else
            at += 2;
    }
    return 0;
}

static int nested_cell(InlineView *out, const char *s, size_t n, unsigned depth);

static int parse_cell(Entry *e, const char *src, size_t start, size_t end, unsigned depth)
{
    while (start < end && blank(src[start])) start++;
    while (end > start && blank(src[end - 1])) end--;
    e->start = start;
    e->end = end;
    if (start == end) return 1;
    if (memchr(src + start, '\n', end - start) || memchr(src + start, '\t', end - start) ||
        (!math_convert(src + start, 0, end - start, &e->text) &&
         !nested_cell(&e->text, src + start, end - start, depth)))
        return 0;
    return text_fit(e->text.text, 0, e->text.len, INT_MAX, &e->width) == e->text.len;
}

static int parse(Grid *g, const ViewLine *lines, size_t count, const char *src, size_t delim,
                 unsigned depth)
{
    size_t start = lines->start, end = lines[count - 1].end;
    if (end - start > MAX_BYTES) return 0;
    while (start < end && blank(src[start])) start++;
    while (end > start && blank(src[end - 1])) end--;
    if (end - start < delim * 2 || memcmp(src + start, "$$", delim) ||
        memcmp(src + end - delim, "$$", delim))
        return 0;
    start += delim;
    end -= delim;
    while (end > start && blank(src[end - 1])) end--;
    size_t begin = start;
    while (begin + 7 <= end && memcmp(src + begin, "\\begin{", 7)) begin++;
    if (begin + 7 > end || !parse_cell(&g->prefix, src, start, begin, depth)) return 0;
    start = begin + 7;
    for (size_t i = 0; i < sizeof environments / sizeof *environments; i++) {
        const char *name = environments[i].name;
        size_t n = strlen(name);
        if (end - start < n * 2 + 7 || memcmp(src + start, name, n) || src[start + n] != '}')
            continue;
        if (memcmp(src + end - n - 6, "\\end{", 5) || memcmp(src + end - n - 1, name, n) ||
            src[end - 1] != '}')
            return 0;
        g->env = &environments[i];
        start += n + 1;
        end -= n + 6;
        break;
    }
    if (!g->env) return 0;
    size_t max_columns = MAX_COLUMNS;
    const char *name = g->env->name;
    if (!strcmp(name, "split"))
        max_columns = 2;
    else if (!strncmp(name, "gather", 6))
        max_columns = 1;
    else if (!strcmp(name, "alignedat") || !strncmp(name, "alignat", 7)) {
        while (start < end && blank(src[start])) start++;
        if (start == end || src[start++] != '{') return 0;
        size_t pairs = 0;
        while (start < end && src[start] >= '0' && src[start] <= '9') {
            pairs = pairs * 10 + (size_t)(src[start++] - '0');
            if (pairs > MAX_COLUMNS / 2) return 0;
        }
        if (!pairs || start == end || src[start++] != '}') return 0;
        max_columns = 2 * pairs;
    }
    size_t line = 0, column = 0;
    while (start < end && blank(src[start])) start++;
    while (start < end) {
        size_t stop = start;
        while (stop < end && src[stop] != '&') {
            if (src[stop] == '\\' && stop + 1 < end) {
                if (src[stop + 1] == '\\') break;
                if (end - stop >= 7 && !memcmp(src + stop, "\\begin{", 7)) {
                    stop = environment_end(src, stop, end);
                    if (!stop) return 0;
                    continue;
                }
                stop++;
            }
            stop++;
        }
        if (g->count == MAX_CELLS || column == max_columns ||
            xie_grow((void **)&g->cells, &g->capacity, g->count + 1, sizeof(Entry)))
            return 0;
        Entry *cell = &g->cells[g->count++];
        *cell = (Entry){.row = g->rows, .column = column};
        if (!parse_cell(cell, src, start, stop, depth)) return 0;
        while (line + 1 < count && lines[line].end < cell->start) line++;
        if (column && g->cells[g->count - 2].line != line) return 0;
        cell->line = line;
        if (cell->width > g->widths[column]) g->widths[column] = cell->width;
        column++;
        if (stop < end && src[stop] == '&') {
            start = stop + 1;
            continue;
        }
        if (column > g->columns) g->columns = column;
        column = 0;
        g->rows++;
        start = stop + 2;
        while (start < end && blank(src[start])) start++;
    }
    return !column && g->rows;
}

typedef struct {
    InlineView *out;
    size_t capacity, remaining;
} Writer;

static int reserve(Writer *w, size_t n)
{
    InlineView *v = w->out;
    if (n > w->remaining || xie_grow((void **)&v->text, &w->capacity, v->len + n + 1, 1)) return 0;
    w->remaining -= n;
    v->text[v->len + n] = 0;
    return 1;
}

static int slice(InlineView *v, size_t at, size_t src, size_t replaced)
{
    if (xie_grow((void **)&v->slices, &v->capacity, v->count + 1, sizeof(DisplaySlice))) return 0;
    v->slices[v->count++] = (DisplaySlice){at, src, replaced};
    return 1;
}

static int fill(Writer *w, size_t at, const char *s, size_t spaces)
{
    size_t len = s ? strlen(s) : spaces;
    if (!len) return 1;
    InlineView *v = w->out;
    if (!reserve(w, len) || !slice(v, v->len, at, 1)) return 0;
    if (s)
        memcpy(v->text + v->len, s, len);
    else
        memset(v->text + v->len, ' ', len);
    v->len += len;
    return 1;
}

static int content(Writer *w, const Entry *e, size_t base)
{
    InlineView *v = w->out;
    if (!e->text.len) return 1;
    if (!reserve(w, e->text.len)) return 0;
    for (size_t i = 0; i < e->text.count; i++) {
        DisplaySlice s = e->text.slices[i];
        if (!slice(v, v->len + s.visible, e->start - base + s.source, s.replaced)) return 0;
    }
    memcpy(v->text + v->len, e->text.text, e->text.len);
    v->len += e->text.len;
    return 1;
}

static int project(Grid *g, ViewLine *lines, size_t count)
{
    int aligned = !strncmp(g->env->name, "align", 5) || !strcmp(g->env->name, "split");
    int adjacent = !strcmp(g->env->name, "alignedat") || !strncmp(g->env->name, "alignat", 7);
    int cases = !strcmp(g->env->name, "cases");
    Writer w = {.remaining = MAX_BYTES};
    size_t i = 0;
    for (size_t k = 0; k < count; k++) {
        ViewLine *l = &lines[k];
        w.out = &l->rich;
        w.capacity = 0;
        l->length = 0;
        if (g->prefix.text.len && g->prefix.start >= l->start && g->prefix.start < l->end &&
            k != g->cells[0].line && !content(&w, &g->prefix, l->start))
            return 0;
        while (i < g->count && g->cells[i].line == k) {
            Entry *first = &g->cells[i];
            size_t row = first->row, at = first->start - l->start;
            int side = g->rows == 1 ? 0 : !row ? 1 : row + 1 == g->rows ? 3 : 2;
            const char *left = g->env->left[side], *right = g->env->right[side];
            if (g->rows >= 3 && row == g->rows / 2) {
                if (!strcmp(left, "⎪")) left = "⎨";
                if (!strcmp(right, "⎪")) right = "⎬";
            }
            if (w.out->len && !fill(&w, at - 1, "\n", 0)) return 0;
            if (g->prefix.text.len && g->prefix.start >= lines[g->cells[0].line].start) {
                if (!row) {
                    if (!content(&w, &g->prefix, l->start)) return 0;
                } else if (!fill(&w, at, NULL, g->prefix.width))
                    return 0;
            }
            if (!fill(&w, at, left, 0)) return 0;
            if (*left && !fill(&w, at, NULL, 1)) return 0;
            for (size_t j = 0; j < g->columns; j++) {
                Entry *c = i < g->count && g->cells[i].row == row ? &g->cells[i++] : NULL;
                int slack = g->widths[j] - (c ? c->width : 0);
                int before = aligned ? (j % 2 ? 0 : slack) : cases ? 0 : slack / 2;
                if (j && !fill(&w, at, NULL, adjacent || (aligned && j % 2) ? 0 : 2)) return 0;
                if (c) at = c->start - l->start;
                if (!fill(&w, at, NULL, before)) return 0;
                if (c) {
                    if (!content(&w, c, l->start)) return 0;
                    at = c->end - l->start;
                }
                if (!fill(&w, at, NULL, slack - before)) return 0;
            }
            if (*right && (!fill(&w, at, NULL, 1) || !fill(&w, at, right, 0))) return 0;
        }
        if (w.out->len && !slice(w.out, w.out->len, l->end - l->start, 0)) return 0;
        l->length = w.out->len;
        l->data = w.out->text ? w.out->text : "";
        w.out->runs = malloc(sizeof *w.out->runs);
        if (!w.out->runs) return 0;
        w.out->runs[0] = (xie_display_run){0, l->length, XIE_RUN_MATH | GRID_STYLE};
        w.out->nruns = 1;
    }
    return 1;
}

static void release(Grid *g)
{
    for (size_t i = 0; i < g->count; i++) inline_free(&g->cells[i].text);
    inline_free(&g->prefix.text);
    free(g->cells);
}

int math_grid(ViewLine *lines, size_t count, const char *src)
{
    Grid g = {0};
    int ok = parse(&g, lines, count, src, 2, 0) && project(&g, lines, count);
    release(&g);
    return ok;
}

/* A short inline matrix stays within the surrounding paragraph. Separators
   point back to the ampersands and row breaks, not the following cell. */
static int compact(const Grid *g, InlineView *out)
{
    Writer w = {.out = out, .remaining = MAX_BYTES};
    if (!content(&w, &g->prefix, 0) || !fill(&w, g->prefix.end, g->env->left[0], 0)) return 0;
    for (size_t i = 0; i < g->count; i++) {
        const Entry *c = &g->cells[i];
        if (i && !fill(&w, g->cells[i - 1].end, c->column ? ", " : "; ", 0)) return 0;
        if (!content(&w, c, 0)) return 0;
    }
    return fill(&w, g->cells[g->count - 1].end, g->env->right[0], 0);
}

/* Compact child rows to keep each source line independently addressable.
   Preserve the individual source slices of both child and surrounding text. */
static int nested_cell(InlineView *out, const char *s, size_t n, unsigned depth)
{
    if (depth >= 8) return 0;
    Writer w = {.out = out, .remaining = MAX_BYTES};
    size_t at = 0;
    while (at < n) {
        size_t begin = at;
        while (begin < n) {
            if (s[begin] == '\\') {
                if (n - begin >= 7 && !memcmp(s + begin, "\\begin{", 7)) break;
                if (begin + 1 < n) begin++;
            }
            begin++;
        }
        if (begin == n && !at) return 0;
        if (begin > at) {
            Entry part = {.start = at};
            int ok = math_convert(s + at, 0, begin - at, &part.text) && content(&w, &part, 0);
            inline_free(&part.text);
            if (!ok) return 0;
        }
        if (begin == n) break;
        at = environment_end(s, begin, n);
        if (!at) return 0;
        Grid child = {0};
        Entry part = {.start = begin};
        ViewLine line = {.end = at - begin};
        int ok = parse(&child, &line, 1, s + begin, 0, depth + 1) && compact(&child, &part.text) &&
                 content(&w, &part, 0);
        inline_free(&part.text);
        release(&child);
        if (!ok) return 0;
    }
    return out->len != 0;
}

int math_grid_inline(const char *src, size_t length, InlineView *out)
{
    Grid g = {0};
    ViewLine line = {.end = length};
    int ok = parse(&g, &line, 1, src, 1, 0) && compact(&g, out);
    release(&g);
    if (!ok) inline_free(out);
    return ok;
}
