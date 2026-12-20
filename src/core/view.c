#include "view.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "grow.h"
#include "frontmatter.h"
#include "html.h"
#include "math_text.h"

static int render_fence(const View *v, const char *src, size_t first, size_t *last,
                        const char **body, size_t *length, int mermaid)
{
    if (first >= v->count || v->mode == VIEW_SOURCE) return 0;
    const ViewLine *line = &v->lines[first];
    if (line->kind != XIE_BLOCK_CODE || line->frontmatter || line->expanded || line->hidden ||
        line->start != line->range_start)
        return 0;
    size_t n = 0;
    while (n < line->length && !html_space(line->data[n])) n++;
    if (mermaid) {
        if (!html_equal(line->data, n, "mermaid")) return 0;
    } else if (!html_equal(line->data, n, "math") && !html_equal(line->data, n, "latex") &&
               !html_equal(line->data, n, "tex"))
        return 0;
    xie_fence marker = xie_fence_open(src + line->start, line->end - line->start);
    if (!marker.marker) return 0;
    size_t end = first;
    while (end + 1 < v->count && v->lines[end + 1].range_start == line->start) end++;
    const ViewLine *close = &v->lines[end];
    if (end < first + 2 || !xie_fence_close(src + close->start, close->end - close->start, marker))
        return 0;
    size_t a = line->end + 1, b = close->start;
    if (mermaid) {
        *last = end;
        *body = src + a;
        *length = b - a;
        return 1;
    }
    while (a < b && (html_space(src[a]) || src[a] == '\n')) a++;
    while (a < b && (html_space(src[b - 1]) || src[b - 1] == '\n')) b--;
    /* Already delimited examples are literal code, not nested math. */
    if (a == b || b - a > 65536 || src[a] == '$' || math_definitions_only(src + a, b - a)) return 0;
    *last = end;
    *body = src + a;
    *length = b - a;
    return 1;
}

int view_mermaid_fence(const View *v, const char *src, size_t first, size_t *last,
                       const char **body, size_t *length)
{
    return render_fence(v, src, first, last, body, length, 1);
}

int view_math_fence(const View *v, const char *src, size_t first, size_t *last, const char **body,
                    size_t *length)
{
    return render_fence(v, src, first, last, body, length, 0);
}

static void clear_lines(View *v)
{
    for (size_t i = 0; i < v->count; i++) {
        inline_free(&v->lines[i].rich);
        free(v->lines[i].cells);
    }
    v->count = 0;
}

void view_free(View *v)
{
    clear_lines(v);
    free(v->lines);
    *v = (View){0};
}

static int definition(const char *s, size_t start, size_t end, size_t len)
{
    if (end >= len || s[end] != ':') return 0;
    size_t p = start;
    while (p && start - p < 3 && s[p - 1] == ' ') p--;
    return !p || s[p - 1] == '\n';
}

int view_anchor_hit(const ViewLine *line, const Edit *doc, size_t pos)
{
    if (line->expanded || line->kind == XIE_BLOCK_CODE || pos < line->base || pos >= doc->text.len)
        return 0;
    size_t offset = pos - line->base, remaining = doc->text.len - line->base;
    for (size_t i = 0; i < line->rich.nlinks; i++) {
        ViewLink link = line->rich.links[i];
        if (offset < link.start || offset >= link.end) continue;
        return !link.footnote && link.target_len > 1 && link.target < remaining &&
               link.target_len <= remaining - link.target &&
               doc->text.data[line->base + link.target] == '#';
    }
    return 0;
}

int view_footnote(const Edit *e, size_t source, size_t *destination)
{
    const char *s = e->text.data;
    size_t len = e->text.len;
    if (source >= len || len - source < 4 || s[source] != '[' || s[source + 1] != '^') return 0;
    const char *close = memchr(s + source + 2, ']', len - source - 2);
    if (!close) return 0;
    size_t end = (size_t)(close - s) + 1;
    int from_definition = definition(s, source, end, len);
    /* Reproject only on activation. Source and hybrid rows can lack inline
       spans, and a raw text search would include fenced examples. */
    View preview = {0};
    int found = 0;
    if (!view_build(&preview, e, VIEW_PREVIEW)) {
        for (size_t i = 0; i < preview.count && !found; i++) {
            const ViewLine *line = &preview.lines[i];
            for (size_t j = 0; j < line->rich.nlinks; j++) {
                ViewLink link = line->rich.links[j];
                size_t at = line->base + link.start;
                if (!link.footnote || link.end - link.start != end - source ||
                    memcmp(s + at, s + source, end - source) ||
                    definition(s, at, line->base + link.end, len) == from_definition)
                    continue;
                *destination = at;
                found = 1;
                break;
            }
        }
    }
    view_free(&preview);
    return found;
}

static int expand(const ViewLine *line, size_t anchor, size_t caret)
{
    size_t lo = anchor < caret ? anchor : caret, hi = anchor > caret ? anchor : caret;
    if (caret >= line->range_start && caret <= line->range_end) return 1;
    return lo < hi && lo <= line->range_end && hi > line->range_start;
}

static ViewMarker list_marker(const char *s, size_t n, size_t *begin)
{
    size_t prefix = xie_list_item_len(s, n);
    if (!prefix) return MARK_NONE;
    ViewMarker plain = strchr("-+*", s[prefix - 1]) ? MARK_BULLET : MARK_NONE;
    size_t at = *begin = prefix + 1;
    if (n - at < 3 || s[at] != '[' || s[at + 2] != ']' ||
        (n > at + 3 && s[at + 3] != ' ' && s[at + 3] != '\t'))
        return plain;
    if (s[at + 1] == ' ') return MARK_TASK;
    return s[at + 1] == 'x' || s[at + 1] == 'X' ? MARK_DONE : plain;
}

size_t view_list_body(const ViewLine *line)
{
    if (!line->ordinal) return 0;
    size_t at = line->ordinal + 1;
    if (line->marker == MARK_TASK || line->marker == MARK_DONE) at += 3;
    if (at > line->length) return 0;
    while (at < line->length && (line->data[at] == ' ' || line->data[at] == '\t')) at++;
    return at;
}

int view_toggle_task(const View *view, const ViewLine *line, Edit *doc, unsigned long long now)
{
    if (view->mode != VIEW_HYBRID || line->expanded || line->kind != XIE_BLOCK_LIST ||
        (line->marker != MARK_TASK && line->marker != MARK_DONE) || line->start >= line->end ||
        line->end > doc->text.len)
        return 0;
    size_t begin = 0;
    if (list_marker(doc->text.data + line->start, line->end - line->start, &begin) != line->marker)
        return 0;
    size_t box = line->start + begin + 1;
    size_t anchor = doc->anchor, caret = doc->caret;
    edit_move(doc, box, 0);
    edit_move(doc, box + 1, 1);
    int rc = edit_replace(doc, line->marker == MARK_DONE ? " " : "x", now);
    edit_move(doc, anchor, 0);
    edit_move(doc, caret, 1);
    return rc ? -1 : 1;
}

static int project(ViewLine *line, const char *src, xie_fence *fence, InlineMath math)
{
    const char *s = src + line->start;
    size_t begin = 0, end = line->end - line->start;
    if (line->kind == XIE_BLOCK_CODE) {
        if (line->frontmatter) return 0;
        if (fence->marker) {
            if (xie_fence_close(s, end, *fence)) {
                line->code_fence = 1;
                fence->marker = 0;
                end = 0;
            }
        } else if ((*fence = xie_fence_open(s, end)).marker) {
            line->code_fence = 1;
            while (begin < end && (s[begin] == ' ' || s[begin] == fence->marker)) begin++;
        } else {
            /* Outside a fence the first four columns introduce literal code. */
            while (begin < end && begin < 4 && s[begin] == ' ') begin++;
            if (begin < end && begin < 4 && s[begin] == '\t') begin++;
        }
    } else if (line->kind == XIE_BLOCK_HEADING) {
        if (line->start == line->range_start && line->end == line->range_end)
            xie_heading_parse(s, end, &begin, &end);
        else if (line->end == line->range_end) {
            line->hidden = 1;
            line->length = 0;
            return 0;
        } else {
            while (begin < end && html_space(s[begin])) begin++;
            while (end > begin && html_space(s[end - 1])) end--;
        }
    } else if (line->kind == XIE_BLOCK_HR) {
        end = 0;
    } else if (line->kind == XIE_BLOCK_QUOTE) {
        begin = xie_quote_marker_len(s, end);
    } else if (line->kind == XIE_BLOCK_LIST) {
        line->marker = list_marker(s, end, &begin);
        if (begin && (s[begin - 2] == '.' || s[begin - 2] == ')')) {
            /* Keep the number in the text map so searching and selecting it
               still works. Longer numbers fall back to literal text. */
            size_t first;
            xie_indent_cols(s, end, &first);
            if (begin - 1 - first <= 10) {
                line->ordinal = (unsigned char)(begin - 1 - first);
                begin = first;
            } else {
                line->marker = MARK_NONE;
                begin = 0;
            }
        } else if (line->marker == MARK_TASK || line->marker == MARK_DONE) {
            begin += 3;
            if (begin < end) begin++;
        }
    }
    line->base += begin;
    line->data += begin;
    line->length = end - begin;
    if (line->kind == XIE_BLOCK_CODE || !line->length) return 0;
    size_t i = 0;
    while (i < line->length && !strchr(math ? "\\`*~=[$<&" : "\\`*~=[<&", line->data[i])) i++;
    if (i == line->length) return 0;
    if (line->kind == XIE_BLOCK_QUOTE && line->start == line->range_start) {
        if (inline_quote(&line->rich, line->data, line->length, math)) return -1;
    } else if (inline_build_math(&line->rich, line->data, line->length, math))
        return -1;
    line->length = line->rich.len;
    line->data = line->rich.text ? line->rich.text : "";
    return 0;
}

/* Split projected text so an alias separator hidden by the inline parser does
 * not create a column. Escaped pipes still have their original source offset. */
static int table_cells(ViewLine *line, const char *src)
{
    const char *text = line->data;
    line->hard_rows = 1;
    size_t first = 0, end = line->length, capacity = 0;
    while (first < end && strchr(" \t", text[first])) first++;
    while (end > first && strchr(" \t", text[end - 1])) end--;
    if (first < end && text[first] == '|' && view_source(line, first) == line->start + first)
        first++;
    for (size_t i = first; i <= end; i++) {
        if (i < end) {
            if (text[i] != '|') continue;
            size_t offset = view_source(line, i), p = offset;
            while (p > line->start && src[p - 1] == '\\') p--;
            if ((offset - p) % 2) continue;
        }
        if (i == end && first == end && line->columns) break;
        size_t a = first, b = i;
        while (a < b && strchr(" \t", text[a])) a++;
        while (b > a && strchr(" \t", text[b - 1])) b--;
        if (xie_grow((void **)&line->cells, &capacity, line->columns + 1, sizeof(ViewCell)))
            return -1;
        xie_align align = XIE_ALIGN_LEFT;
        if (line->separator && b > a && text[b - 1] == ':')
            align = text[a] == ':' ? XIE_ALIGN_CENTER : XIE_ALIGN_RIGHT;
        line->cells[line->columns++] = (ViewCell){a, b, align};
        size_t height = 1;
        for (size_t k = a; k < b; k++) height += text[k] == '\n';
        if (height > line->hard_rows) line->hard_rows = height;
        first = i + 1;
    }
    return 0;
}

ViewCell view_cell_part(const ViewLine *line, size_t column, size_t part)
{
    ViewCell cell = line->cells[column];
    if (line->hard_rows <= 1) return cell;
    for (;;) {
        const char *lf = memchr(line->data + cell.left, '\n', cell.right - cell.left);
        if (!lf) {
            if (part) cell.left = cell.right;
            break;
        }
        size_t at = (size_t)(lf - line->data);
        if (!part) {
            cell.right = at;
            break;
        }
        cell.left = at + 1;
        part--;
    }
    return cell;
}

size_t view_table_rows(const View *v, size_t first, size_t last)
{
    if (last <= first + 1) return 0;
    return v->lines[last].table_offset + v->lines[last].hard_rows;
}

TableWindow view_table_window(const View *v, size_t first, size_t last, size_t height)
{
    size_t title = v->lines[first].hard_rows;
    size_t body = view_table_rows(v, first, last);
    if (!height) height = 1;
    if (title >= height) return (TableWindow){0, title + body, height};
    return (TableWindow){title, body, height - title};
}

size_t view_table_line(const View *v, size_t first, size_t last, TableWindow window, size_t *row)
{
    if (!window.pinned) {
        size_t title = v->lines[first].hard_rows;
        if (*row < title) return first;
        *row -= title;
    }
    size_t lo = first + 2, hi = last + 1;
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (v->lines[mid].table_offset > *row)
            hi = mid;
        else
            lo = mid;
    }
    if (lo <= last) *row -= v->lines[lo].table_offset;
    return lo;
}

void folds_free(Folds *f)
{
    free(f->positions);
    *f = (Folds){0};
}

static size_t fold_index(const Folds *f, size_t pos)
{
    size_t lo = 0, hi = f->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (f->positions[mid] < pos)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

int view_toggle(View *v, const ViewLine *line)
{
    Folds *f = v->folds;
    if (!f || (line->marker != MARK_OPEN && line->marker != MARK_CLOSED)) return 0;
    size_t i = fold_index(f, line->start);
    if (i < f->count && f->positions[i] == line->start) {
        f->count--;
        memmove(f->positions + i, f->positions + i + 1, (f->count - i) * sizeof(size_t));
    } else {
        if (xie_grow((void **)&f->positions, &f->capacity, f->count + 1, sizeof(size_t))) return 0;
        memmove(f->positions + i + 1, f->positions + i, (f->count - i) * sizeof(size_t));
        f->positions[i] = line->start;
        f->count++;
    }
    return 1;
}

static int summary(const char *src, size_t a, size_t b, size_t *base, size_t *length)
{
    while (a < b && html_space(src[a])) a++;
    while (a < b && html_space(src[b - 1])) b--;
    if (b - a <= 19 || !html_equal(src + a, 9, "<summary>") ||
        !html_equal(src + b - 10, 10, "</summary>"))
        return 0;
    *base = a + 9;
    *length = b - a - 19;
    return 1;
}

static int details(View *v, const char *src)
{
    /* Use unmatched openers as a linked stack. A valid closing index is
       always greater than its opener, unlike a link to the previous opener. */
    size_t top = 0;
    for (size_t i = 0; i < v->count; i++) {
        ViewLine *l = v->lines + i;
        if (l->kind != XIE_BLOCK_PARAGRAPH) continue;
        size_t a = l->start, b = l->end;
        while (a < b && html_space(src[a])) a++;
        while (a < b && html_space(src[b - 1])) b--;
        if (b - a < 9 || src[a] != '<') continue;
        if (html_equal(src + a, b - a, "</details>")) {
            if (top) {
                ViewLine *head = v->lines + top - 1;
                top = head->close_line;
                head->close_line = i;
            }
            continue;
        }
        if (html_equal(src + a, 9, "<details>"))
            a += 9;
        else if (b - a >= 14 && html_equal(src + a, 14, "<details open>"))
            a += 14;
        else
            continue;
        size_t base, len;
        if (a != b && !summary(src, a, b, &base, &len)) continue;
        l->close_line = top;
        top = i + 1;
    }
    for (size_t i = 0; i < v->count; i++) {
        ViewLine *l = v->lines + i;
        size_t end = l->close_line;
        if (end <= i) continue;
        size_t a = l->start, base, length, body = i + 1;
        while (html_space(src[a])) a++;
        int open = src[a + 8] == ' ';
        a += open ? 14 : 9;
        if (!summary(src, a, l->end, &base, &length)) {
            if (body < end && summary(src, l[1].start, l[1].end, &base, &length)) {
                l[1].hidden = 1;
                body++;
            } else {
                base = a - (open ? 13 : 8);
                length = 7;
            }
        }
        Folds *f = v->folds;
        size_t at = fold_index(f, l->start);
        if (at < f->count && f->positions[at] == l->start) open = !open;
        if (!open && v->caret >= v->lines[body].start && v->caret < v->lines[end].start) {
            l->marker = MARK_CLOSED;
            if (!view_toggle(v, l)) return -1;
            open = 1;
        }
        inline_free(&l->rich);
        l->base = base;
        if (inline_build_math(&l->rich, src + base, length, v->math)) return -1;
        l->length = l->rich.len;
        l->data = l->rich.text ? l->rich.text : "";
        l->marker = open ? MARK_OPEN : MARK_CLOSED;
        v->lines[end].hidden = 1;
        if (!open) {
            for (size_t j = body; j < end; j++) v->lines[j].hidden = 1;
            i = end;
        }
    }
    return 0;
}

static size_t skip_space(const char *s, size_t pos, size_t n)
{
    while (pos < n && (html_space(s[pos]) || s[pos] == '\n')) pos++;
    return pos;
}

static int tag_at(const char *s, size_t pos, size_t n, const char *tag)
{
    size_t len = strlen(tag);
    return len <= n - pos && html_equal(s + pos, len, tag);
}

static int cell_open(const char *s, size_t *pos, size_t n, xie_align *align)
{
    size_t a = *pos;
    int header = tag_at(s, a, n, "<th");
    if (!header && !tag_at(s, a, n, "<td")) return 0;
    a = skip_space(s, a + 3, n);
    *align = XIE_ALIGN_LEFT;
    if (tag_at(s, a, n, "align=") && a > *pos + 3) {
        a += 6;
        char quote = a < n && (s[a] == '"' || s[a] == '\'') ? s[a++] : 0;
        if (tag_at(s, a, n, "center")) {
            *align = XIE_ALIGN_CENTER;
            a += 6;
        } else if (tag_at(s, a, n, "right")) {
            *align = XIE_ALIGN_RIGHT;
            a += 5;
        } else if (tag_at(s, a, n, "left"))
            a += 4;
        else
            return 0;
        if (quote && (a == n || s[a++] != quote)) return 0;
        a = skip_space(s, a, n);
    }
    if (a == n || s[a] != '>') return 0;
    *pos = a + 1;
    return header ? 2 : 1;
}

static ViewLine *new_table_line(View *v, size_t start)
{
    if (xie_grow((void **)&v->lines, &v->capacity, v->count + 1, sizeof(ViewLine))) return NULL;
    ViewLine *line = &v->lines[v->count++];
    *line = (ViewLine){
        .kind = XIE_BLOCK_TABLE, .start = start, .base = start, .hard_rows = 1, .data = ""};
    return line;
}

/* Parse into a temporary view. Only publish a complete, rectangular table.
   Unsupported attributes and malformed rows leave the source visible. */
static int html_table(View *rows, const char *s, size_t start, size_t pos, size_t n,
                      InlineMath math)
{
    size_t offset = 0;
    const char *section = NULL;
    pos += 7;
    for (;;) {
        pos = skip_space(s, pos, n);
        if (section && tag_at(s, pos, n, section)) {
            pos += strlen(section);
            section = NULL;
            continue;
        }
        if (!section && tag_at(s, pos, n, "</table>")) break;
        if (!section && tag_at(s, pos, n, "<thead>")) {
            section = "</thead>";
            pos += 7;
            continue;
        }
        if (!section && tag_at(s, pos, n, "<tbody>")) {
            section = "</tbody>";
            pos += 7;
            continue;
        }
        if (!section && tag_at(s, pos, n, "<tfoot>")) {
            section = "</tfoot>";
            pos += 7;
            continue;
        }
        if (!tag_at(s, pos, n, "<tr>")) return 0;
        ViewLine *row = new_table_line(rows, rows->count ? pos : start);
        if (!row) return -1;
        pos += 4;
        size_t capacity = 0;
        for (;;) {
            pos = skip_space(s, pos, n);
            if (tag_at(s, pos, n, "</tr>")) break;
            xie_align align;
            int kind = cell_open(s, &pos, n, &align);
            if (!kind) return 0;
            size_t a = skip_space(s, pos, n);
            pos = a;
            while (pos < n && !tag_at(s, pos, n, kind == 2 ? "</th>" : "</td>")) {
                if (s[pos] == '<' && (tag_at(s, pos, n, "<table") || tag_at(s, pos, n, "</table") ||
                                      tag_at(s, pos, n, "<td") || tag_at(s, pos, n, "<th") ||
                                      tag_at(s, pos, n, "</tr") || tag_at(s, pos, n, "</td") ||
                                      tag_at(s, pos, n, "</th")))
                    return 0;
                pos++;
            }
            if (pos == n) return 0;
            size_t b = pos;
            while (b > a && (html_space(s[b - 1]) || s[b - 1] == '\n')) b--;
            if (xie_grow((void **)&row->cells, &capacity, row->columns + 1, sizeof(ViewCell)))
                return -1;
            row->cells[row->columns++] = (ViewCell){a - row->base, b - row->base, align};
            pos += 5;
        }
        if (!row->columns || row->columns != rows->lines[0].columns) return 0;
        row->end = pos;
        if (inline_cells(&row->rich, s + row->base, row->cells, row->columns, math)) return -1;
        row->data = row->rich.text ? row->rich.text : "";
        row->length = row->rich.len;
        for (size_t j = 0; j < row->columns; j++) {
            size_t height = 1;
            for (size_t k = row->cells[j].left; k < row->cells[j].right; k++)
                height += row->data[k] == '\n';
            if (height > row->hard_rows) row->hard_rows = height;
        }
        if (rows->count == 1) {
            ViewLine *rule = new_table_line(rows, pos);
            if (!rule) return -1;
            rule->separator = 1;
            rule->end = pos + 5;
            rule->columns = rows->lines[0].columns;
            rule->cells = calloc(rule->columns, sizeof(ViewCell));
            if (!rule->cells) return -1;
            for (size_t j = 0; j < rule->columns; j++)
                rule->cells[j].align = rows->lines[0].cells[j].align;
        } else {
            row->table_offset = offset;
            offset += row->hard_rows;
        }
        pos += 5;
    }
    pos += 8;
    while (pos < n && html_space(s[pos])) pos++;
    if (!rows->count || (pos < n && s[pos] != '\n')) return 0;
    for (size_t i = 0; i < rows->count; i++) {
        rows->lines[i].range_start = start;
        rows->lines[i].range_end = pos;
    }
    return 1;
}

unsigned view_progress(size_t count, size_t row)
{
    if (!count) return 0;
    if (row >= count - 1) return 100;
    /* Only the final visual row reaches 100%, even after floating-point rounding. */
    unsigned percent = (unsigned)(100.0 * row / (count - 1));
    return percent < 100 ? percent : 99;
}

size_t view_center_first(size_t count, size_t height, size_t row)
{
    if (!height || count <= height || row <= height / 2) return 0;
    size_t first = row - height / 2;
    return first < count - height ? first : count - height;
}

size_t view_line_target(const View *v, const Edit *e, const char *text)
{
    if (!*text || !v->count || !v->source_count) return SIZE_MAX;
    size_t line = 0;
    for (; *text; text++) {
        if (*text < '0' || *text > '9') return SIZE_MAX;
        unsigned digit = (unsigned)(*text - '0');
        line = line > (SIZE_MAX - digit) / 10 ? SIZE_MAX : line * 10 + digit;
    }
    return view_line_start(v, e, line ? line : 1);
}

size_t view_line_start(const View *v, const Edit *e, size_t number)
{
    if (!number || !v->count) return 0;
    if (number > v->source_count) number = v->source_count;
    size_t lo = 0, hi = v->count;
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (v->lines[mid].number <= number)
            lo = mid;
        else
            hi = mid;
    }
    size_t pos = v->lines[lo].start;
    if (pos > e->text.len) return e->text.len;
    while (pos && e->text.data[pos - 1] != '\n') pos--;
    for (size_t i = v->lines[lo].number; i < number && pos < e->text.len; i++) {
        pos = xie_buf_line_end(&e->text, pos);
        if (pos < e->text.len) pos++;
    }
    return pos;
}

int view_build(View *v, const Edit *e, ViewMode mode)
{
    xie_blocks blocks = {0};
    const xie_buffer *b = &e->text;
    size_t meta = metadata(b->data, b->len);
    if (b->len > meta && xie_blocks_build_view(&blocks, b->data + meta, b->len - meta)) goto fail;
    clear_lines(v);
    /* The block scan already counted lines. Front matter and HTML can change
       the projected count, so keep normal growth as a fallback. */
    if (blocks.count && !v->capacity) {
        size_t rows = blocks.items[blocks.count - 1].last_line + 1 + (b->data[b->len - 1] == '\n');
        if (rows >= 1024 && rows <= SIZE_MAX / sizeof(ViewLine)) {
            v->lines = malloc(rows * sizeof(ViewLine));
            if (v->lines) v->capacity = rows;
        }
    }
    v->mode = mode;
    v->anchor = e->anchor;
    v->caret = e->caret;
    size_t pos = 0, block = 0, number = 1;
    /* Keep projection bounded even for adversarial stair-step indentation. */
    size_t indents[16], levels = 0;
    xie_fence fence = {0};
    for (;;) {
        size_t end = xie_buf_line_end(b, pos);
        if (xie_grow((void **)&v->lines, &v->capacity, v->count + 1, sizeof(ViewLine))) goto fail;
        ViewLine *line = &v->lines[v->count++];
        *line = (ViewLine){.start = pos,
                           .base = pos,
                           .end = end,
                           .data = b->data + pos,
                           .length = end - pos,
                           .range_start = pos,
                           .range_end = end};
        while (block < blocks.count && pos >= meta + blocks.items[block].end) block++;
        if (pos < meta) {
            line->frontmatter = 1;
            line->kind = XIE_BLOCK_CODE;
            line->range_start = 0;
            line->range_end = meta - (b->data[meta - 1] == '\n');
        } else if (block < blocks.count) {
            const xie_block *item = &blocks.items[block];
            if (mode != VIEW_SOURCE || item->kind == XIE_BLOCK_CODE) {
                line->kind = item->kind;
                line->level = item->level;
            }
            if (line->kind != XIE_BLOCK_LIST && line->kind != XIE_BLOCK_BLANK) {
                line->range_start = meta + item->start;
                line->range_end = meta + item->end - (b->data[meta + item->end - 1] == '\n');
            }
        }
        if (line->kind == XIE_BLOCK_LIST) {
            size_t cols = xie_indent_cols(line->data, line->length, NULL);
            while (levels && indents[levels - 1] > cols) levels--;
            if ((!levels || indents[levels - 1] < cols) &&
                levels < sizeof indents / sizeof *indents)
                indents[levels++] = cols;
            line->list_depth = (unsigned char)(levels - 1);
        } else
            levels = 0;
        line->expanded =
            mode == VIEW_SOURCE || (mode == VIEW_HYBRID && expand(line, e->anchor, e->caret));
        line->number = number;
        if (mode != VIEW_SOURCE && line->kind == XIE_BLOCK_PARAGRAPH) {
            size_t a = skip_space(b->data, pos, end);
            if (tag_at(b->data, a, end, "<table>")) {
                View rows = {0};
                int result = html_table(&rows, b->data, pos, a, b->len, v->math);
                if (result < 0 ||
                    (result && xie_grow((void **)&v->lines, &v->capacity, v->count - 1 + rows.count,
                                        sizeof(ViewLine)))) {
                    view_free(&rows);
                    goto fail;
                }
                if (result) {
                    v->count--;
                    end = rows.lines[0].range_end;
                    if (mode == VIEW_HYBRID && expand(rows.lines, e->anchor, e->caret)) {
                        view_free(&rows);
                        for (size_t at = pos;;) {
                            ViewLine *raw = new_table_line(v, at);
                            if (!raw) goto fail;
                            raw->range_start = pos;
                            raw->range_end = end;
                            raw->expanded = 1;
                            raw->number = number;
                            raw->end = xie_buf_line_end(b, at);
                            raw->data = b->data + at;
                            raw->length = raw->end - at;
                            if (raw->end >= end) break;
                            number++;
                            at = raw->end + 1;
                        }
                        goto next_line;
                    }
                    size_t at = pos;
                    for (size_t j = 0; j < rows.count; j++) {
                        while (at < rows.lines[j].start) number += b->data[at++] == '\n';
                        rows.lines[j].number = number;
                        v->lines[v->count++] = rows.lines[j];
                    }
                    while (at < end) number += b->data[at++] == '\n';
                    free(rows.lines);
                    goto next_line;
                }
                view_free(&rows);
            }
        }
        if (!line->expanded && project(line, b->data, &fence, v->math)) goto fail;
        if (!line->expanded && line->kind == XIE_BLOCK_TABLE) {
            line->separator = v->count > 1 && v->lines[v->count - 2].start == line->range_start;
            if (table_cells(line, b->data)) goto fail;
            if (v->count > 1 && line->start != line->range_start && !line->separator) {
                ViewLine *prev = line - 1;
                if (!prev->separator) line->table_offset = prev->table_offset + prev->hard_rows;
            }
        }
    next_line:
        if (end == b->len) break;
        pos = end + 1;
        number++;
    }
    v->source_count = number;
    if (mode == VIEW_PREVIEW && v->folds) {
        const xie_undo *h = &e->history;
        unsigned long long revision = h->cursor ? h->actions[h->cursor - 1].id : 0;
        if (v->folds->revision != revision) {
            v->folds->count = 0;
            v->folds->revision = revision;
        }
        if (details(v, b->data)) goto fail;
    }
    xie_blocks_free(&blocks);
    return 0;
fail:
    xie_blocks_free(&blocks);
    view_free(v);
    return -1;
}

size_t view_source(const ViewLine *line, size_t visible)
{
    if (visible > line->length) visible = line->length;
    const InlineView *r = &line->rich;
    for (size_t i = r->count; i; i--) {
        DisplaySlice s = r->slices[i - 1];
        if (visible >= s.visible) {
            if (s.replaced) return line->base + s.source + (visible == r->len ? s.replaced : 0);
            return line->base + s.source + (visible - s.visible);
        }
    }
    return line->base + visible;
}

size_t view_visible(const ViewLine *line, size_t source)
{
    if (source <= line->base) return 0;
    size_t offset = source - line->base;
    const InlineView *r = &line->rich;
    for (size_t i = r->count; i; i--) {
        DisplaySlice s = r->slices[i - 1];
        if (offset < s.source) continue;
        size_t limit = i == r->count ? r->len : r->slices[i].visible;
        if (s.replaced) return offset - s.source < s.replaced ? s.visible : limit;
        size_t pos = s.visible + (offset - s.source);
        return pos < limit ? pos : limit;
    }
    if (r->count) return 0;
    return offset < line->length ? offset : line->length;
}

void view_selection(const ViewLine *line, size_t a, size_t b, size_t *left, size_t *right)
{
    *left = view_visible(line, a);
    *right = view_visible(line, b);
    if (a < b && b > line->base) {
        for (size_t i = line->rich.count; i; i--) {
            DisplaySlice s = line->rich.slices[i - 1];
            if (s.source >= b - line->base) continue;
            if (s.replaced && b - line->base - s.source < s.replaced)
                *right = i == line->rich.count ? line->length : line->rich.slices[i].visible;
            break;
        }
    }
    for (size_t i = 0; i < line->rich.nlinks; i++) {
        ViewLink link = line->rich.links[i];
        size_t from = line->base + link.target;
        if (a >= from + link.target_len || b <= from) continue;
        if (*left > link.label) *left = link.label;
        if (*right < link.label + link.length) *right = link.label + link.length;
    }
}

/* Search source bytes only for lines intersecting this viewport. Reuse the
   selection mapper for hidden link targets, math commands and other slices.
   A wrapped line shares one mask across all its screen rows. */
int view_matches(const Edit *doc, const ViewLine *l, const char *query, size_t n,
                 unsigned char **mask, size_t *capacity)
{
    int found = 0;
    if (!n || !l->length || n > doc->text.len) return 0;
    const char *src = doc->text.data;
    size_t start = l->start >= n ? l->start - n + 1 : 0;
    size_t limit = doc->text.len - n + 1;
    if (limit > l->end) limit = l->end;
    while (start < limit) {
        const char *hit = memchr(src + start, (unsigned char)*query, limit - start);
        if (!hit) break;
        size_t a = (size_t)(hit - src);
        start = a + 1;
        if (memcmp(hit, query, n)) continue;
        size_t left, right;
        view_selection(l, a, a + n, &left, &right);
        if (left >= right || right > l->length) continue;
        if (!found) {
            if (xie_grow((void **)mask, capacity, l->length, 1)) return 0;
            memset(*mask, 0, l->length);
            found = 1;
        }
        memset(*mask + left, 1, right - left);
    }
    return found;
}

static size_t find_line(const View *v, size_t pos)
{
    size_t lo = 0, hi = v->count;
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (v->lines[mid].start <= pos)
            lo = mid;
        else
            hi = mid;
    }
    return lo;
}

static const char structural[] = "|\n\r$\\<>";

static int ordinary(const char *s, size_t n)
{
    if (!n) return 0;
    unsigned char first = (unsigned char)s[0];
    if (first < 128 && !(first >= 'A' && first <= 'Z') && !(first >= 'a' && first <= 'z')) return 0;
    for (size_t i = 0; i < n; i++)
        if (strchr(structural, s[i])) return 0;
    return 1;
}

int view_edit_line(View *v, Edit *doc, size_t index, const char *text, int forward,
                   unsigned long long now, int *rebuild, size_t *offset)
{
    if (!*rebuild && v->mode == VIEW_PREVIEW) return -1;
    ViewLine *line = index < v->count ? &v->lines[index] : NULL;
    size_t before = doc->text.len;
    int patch = !*rebuild && line && line->expanded && line->kind == XIE_BLOCK_PARAGRAPH &&
                !line->columns && !line->rich.text && line->base == line->start &&
                line->end <= before && line->length == line->end - line->start &&
                (v->anchor == v->caret || (v->anchor >= line->start && v->anchor <= line->end &&
                                           v->caret >= line->start && v->caret <= line->end)) &&
                doc->anchor >= line->start && doc->anchor <= line->end &&
                doc->caret >= line->start && doc->caret <= line->end &&
                (text || doc->anchor != doc->caret ||
                 (forward ? doc->caret < line->end : doc->caret > line->start)) &&
                (line->plain_edit || ordinary(doc->text.data + line->start, line->length)) &&
                (!text || !strpbrk(text, structural));
    size_t changed = doc->anchor < doc->caret ? doc->anchor : doc->caret;
    *rebuild = 1;
    size_t capacity = doc->text.cap;
    int rc = text ? edit_replace(doc, text, now) : edit_erase(doc, forward, now);
    if (rc || !patch) return rc;
    /* Unsigned addition shifts offsets backwards for deletion. All shifted
       positions are at or beyond the end of the removed bytes. */
    size_t delta = doc->text.len - before;
    /* Deletion cannot introduce structural bytes, but it can expose a
       heading or list marker at the beginning of a formerly plain line. */
    if (!(line->length + delta) || !ordinary(doc->text.data + line->start, 1)) return 0;
    line->plain_edit = 1;
    if (doc->caret < changed) changed = doc->caret;
    line->length += delta;
    line->end += delta;
    /* Refresh borrowed pointers on every buffer growth, even in place.
       Lines in the same paragraph also share the edited range end. */
    if (capacity != doc->text.cap) {
        for (size_t i = 0; i <= index; i++) {
            ViewLine *l = &v->lines[i];
            if (!l->rich.text) l->data = doc->text.data + l->base;
        }
    }
    if (delta) {
        for (size_t i = index + 1; i && v->lines[i - 1].range_end >= line->start; i--)
            v->lines[i - 1].range_end += delta;
        for (size_t i = index + 1; i < v->count; i++) {
            ViewLine *l = &v->lines[i];
            l->start += delta;
            l->end += delta;
            l->base += delta;
            if (l->range_start > line->start) l->range_start += delta;
            l->range_end += delta;
            if (!l->rich.text) l->data = doc->text.data + l->base;
        }
    }
    v->anchor = doc->anchor;
    v->caret = doc->caret;
    *offset = changed - line->start;
    *rebuild = 0;
    return 0;
}

int view_moved(const View *v, const Edit *e)
{
    if (v->mode == VIEW_PREVIEW && v->folds && v->count && e->caret != v->caret)
        return v->lines[find_line(v, e->caret)].hidden;
    if (v->mode != VIEW_HYBRID || !v->count) return 0;
    if (e->anchor == v->anchor && e->caret == v->caret) return 0;
    size_t points[] = {v->anchor, v->caret, e->anchor, e->caret};
    for (size_t i = 0; i < 4; i++) {
        const ViewLine *line = &v->lines[find_line(v, points[i])];
        if (line->expanded != expand(line, e->anchor, e->caret)) return 1;
    }
    return 0;
}
