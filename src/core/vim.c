#include "vim.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static void clear_prefix(Vim *v)
{
    v->op = 0;
    v->count = v->repeat = 0;
    v->g = 0;
}

void vim_reset(Vim *v)
{
    clear_prefix(v);
    v->mode = VIM_NORMAL;
    v->vertical = 0;
}

void vim_free(Vim *v)
{
    free(v->reg);
    *v = (Vim){0};
}

static int visual(const Vim *v)
{
    return v->mode == VIM_VISUAL || v->mode == VIM_LINES;
}

size_t vim_cursor(const Vim *v, const Edit *e)
{
    if (visual(v) && v->cursor <= e->text.len) return v->cursor;
    if (v->mode == VIM_NORMAL && e->anchor < e->caret) return e->anchor;
    return e->caret;
}

static size_t normal_pos(const Edit *e, size_t p)
{
    const xie_buffer *b = &e->text;
    if (p && (p == b->len || b->data[p] == '\n') && b->data[p - 1] != '\n')
        return edit_step(e, p, 0);
    return p;
}

static size_t first_nonblank(const xie_buffer *b, size_t p)
{
    p = xie_buf_line_begin(b, p);
    while (p < b->len && (b->data[p] == ' ' || b->data[p] == '\t')) p++;
    return p;
}

static size_t line_after(const xie_buffer *b, size_t p)
{
    p = xie_buf_line_end(b, p);
    return p < b->len ? p + 1 : p;
}

static void select_to(Vim *v, Edit *e, size_t p)
{
    p = normal_pos(e, p);
    if (!visual(v)) {
        edit_move(e, p, 0);
        return;
    }
    v->cursor = p;
    size_t a = v->origin < p ? v->origin : p;
    size_t b = v->origin < p ? p : v->origin;
    if (v->mode == VIM_LINES) {
        a = xie_buf_line_begin(&e->text, a);
        b = line_after(&e->text, b);
    } else
        b = edit_step(e, b, 1);
    edit_move(e, p < v->origin ? b : a, 0);
    edit_move(e, p < v->origin ? a : b, 1);
}

static int group(unsigned char c)
{
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') return 0;
    if (c >= 128 || c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
        (c >= 'A' && c <= 'Z'))
        return 1;
    return 2;
}

static size_t word(const Edit *e, size_t p, int key)
{
    const char *s = e->text.data;
    size_t n = e->text.len;
    if (key == 'b') {
        while (p && !group(s[p - 1])) p--;
        if (!p) return 0;
        int g = group(s[p - 1]);
        while (p && group(s[p - 1]) == g) p = edit_step(e, p, 0);
        return p;
    }
    if (p == n) return p;
    if (key == 'w') {
        int g = group(s[p]);
        while (p < n && group(s[p]) == g) p = edit_step(e, p, 1);
        while (p < n && !group(s[p])) p++;
        return p;
    }
    size_t next = edit_step(e, p, 1);
    while (next < n && !group(s[next])) next++;
    if (next == n) return p;
    int g = group(s[next]);
    while (next < n && group(s[next]) == g) next = edit_step(e, next, 1);
    return edit_step(e, next, 0);
}

static size_t motion(Vim *v, const Edit *e, size_t p, int key, unsigned count)
{
    const xie_buffer *b = &e->text;
    int vertical = key == 'j' || key == 'k';
    if (vertical && !v->vertical) {
        v->column = 0;
        for (size_t i = xie_buf_line_begin(b, p); i < p; i = edit_step(e, i, 1)) v->column++;
    }
    v->vertical = vertical;
    if (key == 'G' || key == 'g') {
        if (key == 'G' && !count) return first_nonblank(b, b->len);
        p = 0;
        while (count > 1 && p < b->len) {
            p = line_after(b, p);
            count--;
        }
        return first_nonblank(b, p);
    }
    if (!count) count = 1;
    for (unsigned i = 0; i < count; i++) {
        size_t old = p;
        switch (key) {
        case 'h':
            if (p && b->data[p - 1] != '\n') p = edit_step(e, p, 0);
            break;
        case 'l':
            if (p < b->len && b->data[p] != '\n') p = edit_step(e, p, 1);
            break;
        case '0':
            return xie_buf_line_begin(b, p);
        case '^':
            return first_nonblank(b, p);
        case '$':
            return xie_buf_line_end(b, p);
        case 'j': {
            size_t end = xie_buf_line_end(b, p);
            if (end < b->len) p = end + 1;
            break;
        }
        case 'k': {
            size_t begin = xie_buf_line_begin(b, p);
            if (begin) p = xie_buf_line_begin(b, begin - 1);
            break;
        }
        default:
            p = word(e, p, key);
            break;
        }
        if (p == old) break;
    }
    if (vertical) {
        p = xie_buf_line_begin(b, p);
        for (size_t i = 0; i < v->column && p < b->len && b->data[p] != '\n'; i++)
            p = edit_step(e, p, 1);
    }
    return p;
}

static VimResult replace(Edit *e, size_t a, size_t b, const char *text, unsigned long long now)
{
    size_t anchor = e->anchor, caret = e->caret;
    edit_move(e, a, 0);
    edit_move(e, b, 1);
    if (edit_replace(e, text, now)) {
        edit_move(e, anchor, 0);
        edit_move(e, caret, 1);
        return VIM_ERROR;
    }
    xie_undo_break(&e->history);
    return VIM_CHANGED;
}

static VimResult operate(Vim *v, Edit *e, int op, size_t a, size_t b, int lines,
                         unsigned long long now)
{
    vim_reset(v);
    if (a > b) {
        size_t tmp = a;
        a = b;
        b = tmp;
    }
    if (lines) {
        a = xie_buf_line_begin(&e->text, a);
        b = line_after(&e->text, b);
    }
    int add_lf = lines && (a == b || e->text.data[b - 1] != '\n');
    if (a == b && !lines) return VIM_OK;
    size_t n = b - a;
    if (n > SIZE_MAX - 2) return VIM_ERROR;
    char *reg = malloc(n + 2);
    if (!reg) return VIM_ERROR;
    memcpy(reg, e->text.data + a, n);
    if (add_lf) reg[n++] = '\n';
    reg[n] = 0;
    if (op != 'y') {
        if (lines && op == 'c' && !add_lf) b--;
        if (add_lf && op == 'd' && a) a--;
        if (replace(e, a, b, "", now) == VIM_ERROR) {
            free(reg);
            return VIM_ERROR;
        }
        if (op == 'c')
            v->mode = VIM_INSERT;
        else
            edit_move(e, normal_pos(e, lines ? first_nonblank(&e->text, a) : a), 0);
    } else
        edit_move(e, a, 0);
    free(v->reg);
    v->reg = reg;
    v->linewise = lines;
    return op == 'y' ? VIM_YANKED : VIM_DELETED;
}

static VimResult paste(Vim *v, Edit *e, size_t p, int before, unsigned count,
                       unsigned long long now)
{
    if (!v->reg || !*v->reg) return VIM_ERROR;
    size_t n = strlen(v->reg);
    if (!count) count = 1;
    if (n > (SIZE_MAX - 2) / count) return VIM_ERROR;
    size_t len = n * count;
    if (len > 64 * 1024 * 1024) return VIM_ERROR;
    char *text = malloc(len + 2);
    if (!text) return VIM_ERROR;
    size_t a = p, b = p;
    int leading = 0;
    if (visual(v)) {
        a = e->anchor < e->caret ? e->anchor : e->caret;
        b = e->anchor > e->caret ? e->anchor : e->caret;
    } else if (v->linewise) {
        if (before)
            a = xie_buf_line_begin(&e->text, p);
        else {
            a = xie_buf_line_end(&e->text, p);
            if (a == e->text.len)
                leading = 1;
            else
                a++;
        }
        b = a;
    } else if (!before && p < e->text.len && e->text.data[p] != '\n')
        b = a = edit_step(e, p, 1);
    if (leading) text[0] = '\n';
    for (unsigned i = 0; i < count; i++) memcpy(text + leading + i * n, v->reg, n);
    text[len] = 0; /* On the last line move the final newline to the front. */
    VimResult result = replace(e, a, b, text, now);
    free(text);
    if (result == VIM_CHANGED) {
        vim_reset(v);
        edit_move(
            e, v->linewise ? first_nonblank(&e->text, a + leading) : edit_step(e, e->caret, 0), 0);
    }
    return result;
}

VimResult vim_key(Vim *v, Edit *e, int key, int readonly, unsigned long long now)
{
    size_t p = vim_cursor(v, e);
    if (key == 27) {
        if (v->mode == VIM_INSERT && p && e->text.data[p - 1] != '\n') p = edit_step(e, p, 0);
        vim_reset(v);
        edit_move(e, normal_pos(e, p), 0);
        return VIM_OK;
    }
    if (v->mode == VIM_INSERT) return VIM_OK;
    p = normal_pos(e, p);
    if (key < 1 || key > 127) return VIM_OK;
    if (key >= '0' && key <= '9' && (key != '0' || v->count)) {
        if (v->count < 1000) v->count = v->count * 10 + (unsigned)(key - '0');
        return VIM_OK;
    }
    if (readonly && (strchr("iIaAoOpPxXdcDCu", key) || key == 18 || v->op == 'd' || v->op == 'c')) {
        clear_prefix(v);
        return VIM_READONLY;
    }
    if (key == 'g' && !v->g) {
        v->g = 1;
        return VIM_OK;
    }
    if (v->g && key != 'g') {
        clear_prefix(v);
        return VIM_OK;
    }
    unsigned count = v->count;
    if (v->repeat) count = (count ? count : 1) * v->repeat;
    if (count > 9999) count = 9999;
    int op = v->op;
    clear_prefix(v);
    if (key != 'j' && key != 'k') v->vertical = 0;
    if (op && key == op) {
        size_t end = p;
        while (count > 1) {
            size_t next = xie_buf_line_end(&e->text, end);
            if (next == e->text.len) break;
            end = next + 1;
            count--;
        }
        return operate(v, e, op, p, end, 1, now);
    }
    if (strchr("hjkl0^$wbeGg", key)) {
        if (op == 'c' && key == 'w' && p < e->text.len && group(e->text.data[p])) {
            size_t end = p;
            unsigned words = count ? count : 1;
            while (words-- && end < e->text.len) {
                while (end < e->text.len && !group(e->text.data[end])) end++;
                if (end == e->text.len) break;
                int g = group(e->text.data[end]);
                while (end < e->text.len && group(e->text.data[end]) == g)
                    end = edit_step(e, end, 1);
            }
            return operate(v, e, op, p, end, 0, now);
        }
        size_t to = motion(v, e, p, key, count);
        if (op) {
            if (key == 'e') to = edit_step(e, to, 1);
            return operate(v, e, op, p, to, !!strchr("jkGg", key), now);
        }
        select_to(v, e, to);
        return VIM_OK;
    }
    if (op) return VIM_OK;
    if (key == 'v' || key == 'V') {
        VimMode mode = key == 'V' ? VIM_LINES : VIM_VISUAL;
        if (!visual(v)) v->origin = p;
        v->mode = v->mode == mode ? VIM_NORMAL : mode;
        select_to(v, e, p);
        return VIM_OK;
    }
    if (visual(v) && strchr("ydcx", key)) {
        int lines = v->mode == VIM_LINES;
        return operate(v, e, key == 'x' ? 'd' : key, lines ? v->origin : e->anchor,
                       lines ? p : e->caret, lines, now);
    }
    if (key == 'p' || key == 'P') return paste(v, e, p, key == 'P', count, now);
    if (visual(v)) return VIM_OK;
    if (strchr("ydc", key)) {
        v->op = (char)key;
        v->repeat = count;
        return VIM_OK;
    }
    if (key == 'D' || key == 'C')
        return operate(v, e, key == 'D' ? 'd' : 'c', p, xie_buf_line_end(&e->text, p), 0, now);
    if (key == 'x' || key == 'X')
        return operate(v, e, 'd', p, motion(v, e, p, key == 'x' ? 'l' : 'h', count), 0, now);
    if (key == 'u' || key == 18) {
        if (edit_history(e, key == 18)) return VIM_ERROR;
        edit_move(e, normal_pos(e, e->caret), 0);
        return VIM_CHANGED;
    }
    if (strchr("iIaAoO", key)) {
        if (key == 'I' || key == 'O') p = xie_buf_line_begin(&e->text, p);
        if (key == 'I') p = first_nonblank(&e->text, p);
        if (key == 'A' || key == 'o') p = xie_buf_line_end(&e->text, p);
        if (key == 'a' && p < e->text.len && e->text.data[p] != '\n') p = edit_step(e, p, 1);
        int open = key == 'o' || key == 'O';
        if (open && replace(e, p, p, "\n", now) == VIM_ERROR) return VIM_ERROR;
        edit_move(e, p + (key == 'o'), 0);
        v->mode = VIM_INSERT;
        return open ? VIM_CHANGED : VIM_OK;
    }
    switch (key) {
    case '/':
        return VIM_SEARCH;
    case 'n':
        return VIM_NEXT;
    case 'N':
        return VIM_PREVIOUS;
    case ':':
        return VIM_COMMAND;
    case '\r':
        return VIM_LINK;
    default:
        return VIM_OK;
    }
}
