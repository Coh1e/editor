#include "edit.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "grow.h"

static int continuation(char c)
{
    return ((unsigned char)c & 0xc0) == 0x80;
}

int edit_valid_text(const char *bytes, size_t length)
{
    const unsigned char *p = (const unsigned char *)bytes;
    for (size_t i = 0; i < length;) {
        /* A high bit marks UTF-8, and subtracting one sets a high bit
         * for a zero byte. Only skip a complete word of nonzero ASCII. */
        if (length - i >= sizeof(uint64_t)) {
            uint64_t word;
            memcpy(&word, p + i, sizeof word);
            if (!((word | (word - UINT64_C(0x0101010101010101))) & UINT64_C(0x8080808080808080))) {
                i += sizeof word;
                continue;
            }
        }
        unsigned c = p[i++];
        if (!c) return 0;
        if (c < 128) continue;
        if (c < 0xc2 || c > 0xf4) return 0;
        size_t n = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
        if (n > length - i || (c == 0xe0 && p[i] < 0xa0) || (c == 0xed && p[i] > 0x9f) ||
            (c == 0xf0 && p[i] < 0x90) || (c == 0xf4 && p[i] > 0x8f))
            return 0;
        while (n--)
            if (!continuation(bytes[i++])) return 0;
    }
    return 1;
}

int edit_init(Edit *e, const char *bytes, size_t length)
{
    memset(e, 0, sizeof(*e));
    xie_undo_init(&e->history);
    if (!edit_valid_text(bytes, length)) return -1;
    xie_file_image img;
    /* A full buffer doubles on the very first insertion. Reserve at most
       one page up front, and keep any room freed by CRLF normalization. */
    size_t spare = length < 4096 ? length / 8 + 32 : 4096;
    if (xie_file_decode_reserved(bytes, length, spare, &img)) return -1;
    e->text.data = img.text;
    e->text.len = img.len;
    e->text.cap = img.capacity;
    e->bom = img.bom;
    /* Decoding removes the BOM and exactly one byte per CRLF pair.
     * Only mixed candidates need a second pass to decide the majority. */
    size_t crlf = length - (img.bom ? 3 : 0) - img.len;
    e->eol = img.eol;
    if (crlf) {
        size_t total = 0;
        const char *end = img.text + img.len;
        for (const char *p = img.text; (p = memchr(p, '\n', (size_t)(end - p))); p++) total++;
        size_t lf = total - crlf;
        if (lf != crlf) e->eol = crlf > lf ? XIE_EOL_CRLF : XIE_EOL_LF;
    }
    return 0;
}

void edit_free(Edit *e)
{
    xie_buf_free(&e->text);
    xie_undo_free(&e->history);
}

int edit_encode(const Edit *e, xie_buffer *out)
{
    if (xie_file_encode(out, e->text.data, e->text.len, e->eol)) return -1;
    return e->bom ? xie_buf_insert(out, 0, "\xef\xbb\xbf", 3) : 0;
}

size_t edit_step(const Edit *e, size_t pos, int right)
{
    const xie_buffer *b = &e->text;
    if (right && pos < b->len) {
        do {
            pos++;
        } while (pos < b->len && continuation(b->data[pos]));
    } else if (!right && pos) {
        do {
            pos--;
        } while (pos && continuation(b->data[pos]));
    }
    return pos;
}

enum { SPACE, IDENTIFIER, PUNCTUATION, SINGLE, BREAK };

/* Text has been validated by edit_init/edit_replace. Use code point boundaries
   for Han and pictographs so a single delete cannot consume an entire sentence. */
static int word_class(const char *text)
{
    const unsigned char *p = (const unsigned char *)text;
    unsigned c = *p++;
    if (c >= 128) {
        c &= c < 0xe0 ? 31 : c < 0xf0 ? 15 : 7;
        while ((*p & 0xc0) == 0x80) c = (c << 6) | (*p++ & 63);
    }
    if (c == '\n') return BREAK;
    if (c <= ' ' || c == 0xa0 || (c >= 0x2000 && c <= 0x200a) || c == 0x3000) return SPACE;
    if (c < 128)
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                       c == '_'
                   ? IDENTIFIER
                   : PUNCTUATION;
    if ((c >= 0x3400 && c <= 0x9fff) || (c >= 0xf900 && c <= 0xfaff) ||
        (c >= 0x1f000 && c <= 0x1faff) || (c >= 0x20000 && c <= 0x323af))
        return SINGLE;
    if ((c >= 0x200b && c <= 0x206f) || (c >= 0x3001 && c <= 0x303f) ||
        (c >= 0xff01 && c <= 0xff0f) || (c >= 0xff1a && c <= 0xff20) ||
        (c >= 0xff3b && c <= 0xff40) || (c >= 0xff5b && c <= 0xff65))
        return PUNCTUATION;
    return IDENTIFIER;
}

static size_t word_edge(const Edit *e, int forward, int deleting)
{
    size_t p = e->caret;
    int group = -1;
    while (forward ? p < e->text.len : p > 0) {
        size_t next = edit_step(e, p, forward);
        int kind = word_class(e->text.data + (forward ? p : next));
        if (kind == BREAK) return p == e->caret ? next : p;
        if (group < 0 && kind == SPACE && (!forward || deleting)) {
            p = next;
            continue;
        }
        if (group < 0)
            group = kind;
        else if (kind != group || kind == SINGLE)
            break;
        p = next;
    }
    if (forward && !deleting)
        while (p < e->text.len && word_class(e->text.data + p) == SPACE) p = edit_step(e, p, 1);
    return p;
}

size_t edit_boundary(const Edit *e, EditUnit unit, int forward)
{
    if (unit == EDIT_DOCUMENT) return forward ? e->text.len : 0;
    if (unit == EDIT_WORD) return word_edge(e, forward, 0);
    if (!forward) return xie_buf_line_begin(&e->text, e->caret);
    const char *end = strchr(e->text.data + e->caret, '\n');
    return end ? (size_t)(end - e->text.data) : e->text.len;
}

void edit_move(Edit *e, size_t pos, int extend)
{
    if (pos > e->text.len) pos = e->text.len;
    while (pos && continuation(e->text.data[pos])) pos--;
    e->caret = pos;
    if (!extend) e->anchor = pos;
    xie_undo_break(&e->history);
}

static int splice(Edit *e, size_t a, size_t b, const char *src, size_t len, unsigned long long now)
{
    xie_buffer *text = &e->text;
    if (len >= SIZE_MAX - text->len) return -1;
    size_t next = text->len - (b - a) + len;
    if (xie_grow((void **)&text->data, &text->cap, next + 1, 1)) return -1;
    if (xie_undo_record(&e->history, a, text->data + a, b - a, src, len, now)) return -1;
    memmove(text->data + a + len, text->data + b, text->len - b + 1);
    if (len) memcpy(text->data + a, src, len);
    text->len = next;
    e->caret = e->anchor = a + len;
    return 0;
}

int edit_replace(Edit *e, const char *utf8, unsigned long long now)
{
    size_t n = strlen(utf8);
    if (!edit_valid_text(utf8, n)) return -1;
    char *copy = malloc(n + 1);
    if (!copy) return -1;
    n = xie_eol_to_lf(utf8, n, 0, copy);
    size_t a = e->anchor, b = e->caret;
    int rc = splice(e, a < b ? a : b, a < b ? b : a, copy, n, now);
    free(copy);
    return rc;
}

int edit_erase(Edit *e, int forward, unsigned long long now)
{
    size_t a = e->anchor, b = e->caret;
    if (a == b) b = edit_step(e, b, forward);
    return splice(e, a < b ? a : b, a < b ? b : a, "", 0, now);
}

int edit_erase_unit(Edit *e, EditUnit unit, int forward, unsigned long long now)
{
    size_t a = e->caret, b = e->anchor;
    if (a == b) b = unit == EDIT_WORD ? word_edge(e, forward, 1) : edit_boundary(e, unit, forward);
    if (a == b) return 0;
    xie_undo_break(&e->history);
    int rc = splice(e, a < b ? a : b, a < b ? b : a, "", 0, now);
    xie_undo_break(&e->history);
    return rc;
}

int edit_indent(Edit *e, int outdent, unsigned long long now)
{
    if (!outdent && e->anchor == e->caret) return edit_replace(e, "    ", now);
    int reverse = e->anchor > e->caret;
    size_t a = reverse ? e->caret : e->anchor, b = reverse ? e->anchor : e->caret;
    size_t start = xie_buf_line_begin(&e->text, a);
    /* The selection is half open. A trailing newline belongs to the previous line. */
    const char *s = e->text.data;
    const char *lf = strchr(s + (b > a ? b - 1 : b), '\n');
    size_t end = lf ? (size_t)(lf - s) : e->text.len;
    size_t left = a, right = b;
    xie_buffer result = {0};
    int rc = -1;
    for (size_t pos = start;;) {
        lf = memchr(s + pos, '\n', end - pos);
        size_t stop = lf ? (size_t)(lf - s) : end;
        size_t removed = 0;
        if (outdent) {
            if (s[pos] == '\t')
                removed = 1;
            else
                while (removed < 4 && s[pos + removed] == ' ') removed++;
            if (pos == start) left -= removed < a - pos ? removed : a - pos;
            right -= removed < b - pos ? removed : b - pos;
        } else {
            if (xie_buf_insert(&result, result.len, "    ", 4)) goto done;
            if (pos == start && a != start) left += 4;
            right += 4;
        }
        size_t next = stop + (stop < end);
        if (next > pos + removed &&
            xie_buf_insert(&result, result.len, s + pos + removed, next - pos - removed))
            goto done;
        if (stop == end) break;
        pos = next;
    }
    if (outdent && result.len == end - start) {
        rc = 0;
        goto done;
    }
    xie_undo_break(&e->history);
    rc = splice(e, start, end, result.data ? result.data : "", result.len, now);
    if (!rc) {
        edit_move(e, reverse ? right : left, 0);
        edit_move(e, reverse ? left : right, 1);
    }
done:
    xie_buf_free(&result);
    return rc;
}

int edit_history(Edit *e, int redo)
{
    if (xie_undo_apply(&e->history, &e->text, redo, &e->caret)) return -1;
    e->anchor = e->caret;
    return 0;
}

int edit_find(Edit *e, const char *query, int reverse)
{
    size_t n = strlen(query);
    if (!n || !edit_valid_text(query, n)) return 0;
    size_t start = e->caret < e->anchor ? e->caret : e->anchor;
    size_t end = e->caret > e->anchor ? e->caret : e->anchor;
    const char *s = e->text.data, *match = NULL;
    if (!reverse) {
        match = strstr(s + end, query);
        if (!match) match = strstr(s, query);
    } else {
        const char *last = NULL;
        for (const char *p = s; (p = strstr(p, query)); p++) {
            last = p;
            if ((size_t)(p - s) < start) match = p;
        }
        if (!match) match = last;
    }
    if (!match) return 0;
    edit_move(e, (size_t)(match - s), 0);
    edit_move(e, e->anchor + n, 1);
    return 1;
}
