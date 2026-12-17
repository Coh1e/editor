#include "cell.h"
#include <string.h>

/* Use the projected separators, but edit the original byte range. A wiki
   alias, an escaped pipe and hidden Markdown delimiters belong to the cell. */
static int cell_bounds(const ViewLine *l, const char *s, size_t column, size_t *a, size_t *b)
{
    if (column >= l->columns) return 0;
    size_t left = l->start, right = l->end;
    while (left < right && (s[left] == ' ' || s[left] == '\t')) left++;
    while (right > left && (s[right - 1] == ' ' || s[right - 1] == '\t')) right--;
    if (left < right && s[left] == '|') left++;
    size_t index = 0;
    for (size_t i = 0; i < l->length; i++) {
        if (l->data[i] != '|') continue;
        size_t pipe = view_source(l, i), pos = pipe;
        if (pipe < left || pipe >= right || s[pipe] != '|') continue;
        while (pos > left && s[pos - 1] == '\\') pos--;
        if ((pipe - pos) % 2) continue;
        if (index++ == column) {
            right = pipe;
            break;
        }
        left = pipe + 1;
    }
    if (index < column) return 0;
    *a = left;
    *b = right;
    return 1;
}

static int cell_range(const ViewLine *l, const char *s, size_t column, size_t *a, size_t *b)
{
    size_t left, right;
    if (!cell_bounds(l, s, column, &left, &right)) return 0;
    while (left < right && (s[left] == ' ' || s[left] == '\t')) left++;
    while (right > left && (s[right - 1] == ' ' || s[right - 1] == '\t')) right--;
    *a = left;
    *b = right;
    return 1;
}

static int cell_select(TableEdit *t, size_t row, size_t col)
{
    size_t a, b;
    if (row >= t->view.count || row == 1 ||
        !cell_range(&t->view.lines[row], t->draft.text.data, col, &a, &b))
        return 0;
    Edit next;
    if (edit_init(&next, t->draft.text.data + a, b - a)) return 0;
    edit_free(&t->field);
    t->field = next;
    edit_move(&t->field, b - a, 1);
    edit_move(&t->draft, a, 0);
    edit_move(&t->draft, b, 1);
    t->left = a;
    t->right = b;
    t->row = row;
    t->col = col;
    return 1;
}

void cell_free(TableEdit *t)
{
    view_free(&t->view);
    edit_free(&t->draft);
    edit_free(&t->field);
    *t = (TableEdit){0};
}

int cell_begin(TableEdit *t, const ViewLine *line, const Edit *doc, InlineMath math)
{
    if (line->kind != XIE_BLOCK_TABLE || (!line->expanded && !line->columns) ||
        doc->caret < line->range_start || doc->caret > line->range_end)
        return 0;
    t->start = line->range_start;
    t->end = line->range_end;
    t->rebuild = 1;
    t->view.math = math;
    if (t->end > doc->text.len || t->end <= t->start ||
        edit_init(&t->draft, doc->text.data + t->start, t->end - t->start) ||
        view_build(&t->view, &t->draft, VIEW_PREVIEW))
        goto fail;
    View *v = &t->view;
    /* HTML creates a synthetic separator without Markdown source. */
    if (v->count < 2 || !v->lines[1].separator || !v->lines[1].length) goto fail;
    size_t row = 0, col = 0, pos = doc->caret - t->start;
    for (size_t i = 0; i < v->count; i++) {
        if (!v->lines[i].columns || v->lines[i].kind != XIE_BLOCK_TABLE) goto fail;
        if (i != 1 && v->lines[i].start <= pos) row = i;
    }
    const ViewLine *l = &v->lines[row];
    if (!row && pos >= v->lines[1].start) l = &v->lines[1];
    size_t visible = view_visible(l, pos);
    while (col + 1 < l->columns && visible > l->cells[col].right) col++;
    if (col >= v->lines[row].columns) col = v->lines[row].columns - 1;
    if (cell_select(t, row, col)) return 1;
fail:
    cell_free(t);
    return 0;
}

/* Commit to the private table first. Reject edits that accidentally split
   a cell or consume a neighbouring delimiter before publishing the draft. */
static int cell_flush(TableEdit *t)
{
    const char *s = t->field.text.data;
    size_t n = t->field.text.len;
    if (n == t->right - t->left && !memcmp(t->draft.text.data + t->left, s, n)) return 1;
    if (strpbrk(s, "\r\n")) return 0;
    xie_buffer next = {0};
    View check = {.math = t->view.math};
    int ok = 0;
    if (xie_buf_set(&next, t->draft.text.data, t->left) || xie_buf_insert(&next, next.len, s, n) ||
        xie_buf_insert(&next, next.len, t->draft.text.data + t->right,
                       t->draft.text.len - t->right))
        goto done;
    Edit candidate = {.text = next};
    if (view_build(&check, &candidate, VIEW_PREVIEW) || check.count != t->view.count) goto done;
    for (size_t i = 0; i < check.count; i++)
        if (check.lines[i].kind != XIE_BLOCK_TABLE ||
            check.lines[i].columns != t->view.lines[i].columns)
            goto done;
    const ViewLine *l = &check.lines[t->row];
    size_t a, b;
    if (!cell_range(l, next.data, t->col, &a, &b) || a < t->left || (b > t->left + n && a != b))
        goto done;
    xie_buf_free(&t->draft.text);
    t->draft.text = next;
    next = (xie_buffer){0};
    view_free(&t->view);
    t->view = check;
    check = (View){0};
    t->right = t->left + n;
    t->rebuild = 1;
    ok = 1;
done:
    view_free(&check);
    xie_buf_free(&next);
    return ok;
}

int cell_move(TableEdit *t, int horizontal, int vertical)
{
    if (!cell_flush(t)) return 0;
    View *v = &t->view;
    size_t row = t->row, col = t->col;
    if (horizontal > 0 && col + 1 < v->lines[row].columns)
        col++;
    else if (horizontal < 0 && col)
        col--;
    else {
        int down = horizontal > 0 || vertical > 0;
        do row = down ? (row + 1) % v->count : (row ? row - 1 : v->count - 1);
        while (row == 1);
        if (horizontal) col = down ? 0 : v->lines[row].columns - 1;
        if (col >= v->lines[row].columns) col = v->lines[row].columns - 1;
    }
    return cell_select(t, row, col);
}

static int append_row(xie_buffer *out, size_t columns)
{
    if (xie_buf_insert(out, out->len, "\n|", 2)) return 0;
    for (size_t i = 0; i < columns; i++)
        if (xie_buf_insert(out, out->len, "  |", 3)) return 0;
    return 1;
}

/* Splice only the affected bytes. Do not round-trip markup through its
   projected label, which would lose escapes, formatting and link targets. */
static int change_column(xie_buffer *out, const ViewLine *l, const char *s, size_t col,
                         CellAction action)
{
    size_t a, b;
    if (action == COLUMN_ALIGN && !l->separator)
        return !xie_buf_insert(out, out->len, s + l->start, l->end - l->start);
    if (!cell_bounds(l, s, col, &a, &b)) return 0;
    const char *insert = "";
    int enclose = 0;
    if (action == COLUMN_ADD) {
        a = b;
        int trailing = b < l->end && s[b] == '|';
        insert = l->separator ? (trailing ? "|---" : "|---|") : (trailing ? "|  " : "|  |");
    } else if (action == COLUMN_REMOVE) {
        if (col + 1 < l->columns) {
            if (b >= l->end || s[b] != '|') return 0;
            b++;
        } else {
            if (a == l->start || s[a - 1] != '|') return 0;
            a--;
        }
        /* A single remaining column needs outer rules even when the
           original table omitted them. Empty cells need both rules. */
        if (l->columns == 2) {
            if (!cell_bounds(l, s, 1 - col, &a, &b)) return 0;
            enclose = 1;
        }
    } else {
        if (!cell_range(l, s, col, &a, &b)) return 0;
        xie_align align = l->cells[col].align;
        insert = align == XIE_ALIGN_LEFT ? ":---:" : align == XIE_ALIGN_CENTER ? "---:" : ":---";
    }
    if (enclose)
        return !xie_buf_insert(out, out->len, "|", 1) &&
               !xie_buf_insert(out, out->len, s + a, b - a) &&
               !xie_buf_insert(out, out->len, "|", 1);
    return !xie_buf_insert(out, out->len, s + l->start, a - l->start) &&
           !xie_buf_insert(out, out->len, insert, strlen(insert)) &&
           !xie_buf_insert(out, out->len, s + b, l->end - b);
}

int cell_structure(TableEdit *t, CellAction action)
{
    if (!cell_flush(t)) return 0;
    const View *v = &t->view;
    size_t rows = v->count, columns = v->lines[0].columns;
    for (size_t i = 1; i < rows; i++)
        if (v->lines[i].columns != columns) return 0;
    if ((action == ROW_REMOVE && !t->row) || (action == COLUMN_REMOVE && columns == 1)) return 0;
    size_t row = t->row, col = t->col;
    size_t after = row ? row : 1;
    const char *s = t->draft.text.data;
    xie_buffer raw = {0};
    TableEdit next = {.start = t->start, .end = t->end};
    next.view.math = t->view.math;
    int ok = 0;
    for (size_t i = 0; i < rows; i++) {
        const ViewLine *l = &v->lines[i];
        if (action == ROW_REMOVE && i == row) continue;
        if (i && xie_buf_insert(&raw, raw.len, "\n", 1)) goto done;
        if (action == ROW_ADD || action == ROW_REMOVE) {
            if (xie_buf_insert(&raw, raw.len, s + l->start, l->end - l->start)) goto done;
            if (action == ROW_ADD && i == after && !append_row(&raw, columns)) goto done;
        } else if (!change_column(&raw, l, s, col, action))
            goto done;
    }
    if (action == ROW_ADD) {
        rows++;
        row = after + 1;
    }
    if (action == ROW_REMOVE) {
        rows--;
        if (row == rows) row = rows == 2 ? 0 : rows - 1;
    }
    if (action == COLUMN_ADD) {
        columns++;
        col++;
    }
    if (action == COLUMN_REMOVE) {
        columns--;
        if (col == columns) col--;
    }
    /* Publish only after parsing and selecting the new cell succeeded.
       Until Enter the original editor and its undo history are untouched. */
    if (edit_init(&next.draft, raw.data, raw.len) ||
        view_build(&next.view, &next.draft, VIEW_PREVIEW) || next.view.count != rows)
        goto done;
    for (size_t i = 0; i < rows; i++)
        if (next.view.lines[i].columns != columns) goto done;
    next.rebuild = 1;
    if (!cell_select(&next, row, col)) goto done;
    cell_free(t);
    *t = next;
    ok = 1;
done:
    if (!ok) cell_free(&next);
    xie_buf_free(&raw);
    return ok;
}

int cell_commit(TableEdit *t, Edit *doc, unsigned long long now)
{
    if (!cell_flush(t)) return 0;
    if (t->draft.text.len != t->end - t->start ||
        memcmp(doc->text.data + t->start, t->draft.text.data, t->draft.text.len)) {
        size_t anchor = doc->anchor, caret = doc->caret;
        edit_move(doc, t->start, 0);
        edit_move(doc, t->end, 1);
        if (edit_replace(doc, t->draft.text.data, now)) {
            edit_move(doc, anchor, 0);
            edit_move(doc, caret, 1);
            return 0;
        }
    }
    edit_move(doc, t->start + t->left + t->field.caret, 0);
    return 1;
}
