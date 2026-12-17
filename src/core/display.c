/* Display model: turns source text + block table into preview rows (ADR-0012).
 *
 * The block table already tiles the text; this file only decides what each
 * block looks like once its markers are stripped. Rows are parsed lazily, one
 * block at a time, so a 1 MB document does not pay for rows nobody sees. */
#include "display.h"

#include <stdlib.h>
#include <string.h>

#include "grow.h"
#include "html.h"

/* ------------------------------------------------------------ text builder */

/* A growable UTF-8 string with a trailing NUL. `cap` is bytes, not characters. */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
    InlineView *map;
    const char *source;
} sbuf;

static int sb_put(sbuf *b, const char *s, size_t n)
{
    if (n == 0) return 0;
    if (b->map) {
        InlineView *v = b->map;
        size_t off = (size_t)(s - b->source);
        if (!v->count || v->slices[v->count - 1].replaced ||
            v->slices[v->count - 1].source + (b->len - v->slices[v->count - 1].visible) != off) {
            if (xie_grow((void **)&v->slices, &v->capacity, v->count + 1, sizeof(DisplaySlice)))
                return -1;
            v->slices[v->count++] = (DisplaySlice){b->len, off, 0};
        }
    }
    if (xie_grow((void **)&b->data, &b->cap, b->len + n + 1, 1) != 0) return -1;
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = 0;
    return 0;
}

static int sb_ch(sbuf *b, char c)
{
    return sb_put(b, &c, 1);
}

/* --------------------------------------------------------------- styled text */

/* Display text plus the inline runs that style parts of it. */
typedef struct {
    sbuf text;
    xie_display_run *runs;
    size_t nruns;
    size_t cap;
    InlineMath math;
} styled;

static int styled_run(styled *s, size_t start, size_t len, unsigned int style)
{
    if (len == 0) return 0;
    if (xie_grow((void **)&s->runs, &s->cap, s->nruns + 1, sizeof(xie_display_run)) != 0) {
        return -1;
    }
    s->runs[s->nruns].start = start;
    s->runs[s->nruns].len = len;
    s->runs[s->nruns].style = style;
    s->nruns++;
    return 0;
}

/* Make sure an empty result still owns a NUL-terminated string, so callers do
 * not have to special-case "this heading had no text". */
static void styled_finish(styled *s)
{
    if (!s->text.data) sb_put(&s->text, "", 0);
    if (!s->text.data) {
        s->text.data = (char *)malloc(1);
        if (s->text.data) {
            s->text.data[0] = 0;
            s->text.cap = 1;
        }
    }
}

static void styled_free(styled *s)
{
    free(s->text.data);
    free(s->runs);
    memset(s, 0, sizeof(*s));
}

/* ---------------------------------------------------------------- inline scan */

static int is_blank_byte(char c);

/* Escapable ASCII punctuation, CommonMark's set. */
static int ascii_punct(unsigned char c)
{
    return (c >= 0x21 && c <= 0x2F) || (c >= 0x3A && c <= 0x40) || (c >= 0x5B && c <= 0x60) ||
           (c >= 0x7B && c <= 0x7E);
}

/* Find `needle` in s[from..n). Returns n when absent. */
static size_t find_bytes(const char *s, size_t from, size_t n, const char *needle, size_t m)
{
    if (m == 0 || from >= n || n - from < m) return n;
    for (size_t i = from; i + m <= n; i++) {
        if (memcmp(s + i, needle, m) == 0) return i;
    }
    return n;
}

/* Find a '*' delimiter of exactly `len` stars, skipping runs of other lengths.
 * Searching for a single '*' inside "**" would close an emphasis too early. */
static size_t find_stars(const char *s, size_t from, size_t n, size_t len)
{
    for (size_t i = from; i < n;) {
        if (s[i] != '*') {
            i++;
            continue;
        }
        size_t run = 1;
        while (i + run < n && s[i + run] == '*') run++;
        if (run == len) return i;
        i += run;
    }
    return n;
}

static int append_math(styled *out, const char *src, size_t n, const InlineView *part)
{
    sbuf *b = &out->text;
    size_t start = b->len;
    InlineView *v = b->map;
    if (xie_grow((void **)&v->formulas, &v->formula_capacity, v->nformulas + 1,
                 sizeof(InlineMathSource)))
        return -1;
    v->formulas[v->nformulas++] = (InlineMathSource){out->nruns, (size_t)(src - b->source), n};
    if (!part->len) {
        if (sb_put(b, src, n)) return -1;
        return styled_run(out, start, n, XIE_RUN_MATH_ERROR);
    }
    if (xie_grow((void **)&v->slices, &v->capacity, v->count + part->count + 1,
                 sizeof(DisplaySlice)))
        return -1;
    for (size_t i = 0; i < part->count; i++) {
        DisplaySlice slice = part->slices[i];
        slice.visible += start;
        slice.source += (size_t)(src - b->source);
        v->slices[v->count++] = slice;
    }
    v->slices[v->count++] = (DisplaySlice){start + part->len, (size_t)(src - b->source) + n, 0};
    /* Synthetic text is outside the document. Its mapping was copied above. */
    b->map = NULL;
    int rc = sb_put(b, part->text, part->len);
    b->map = v;
    return rc ? rc : styled_run(out, start, part->len, XIE_RUN_MATH);
}

static int remember_link(styled *out, const char *s, size_t start, size_t end, size_t label,
                         size_t target, size_t len, int wiki)
{
    InlineView *v = out->text.map;
    if (!v) return 0;
    size_t base = (size_t)(s - out->text.source);
    if (xie_grow((void **)&v->links, &v->link_capacity, v->nlinks + 1, sizeof(ViewLink))) return -1;
    v->links[v->nlinks++] = (ViewLink){base + start,  base + end, label, out->text.len - label,
                                       base + target, len,        wiki,  0};
    return 0;
}

static int scan_inline(styled *out, const char *s, size_t n, int depth);

static int generated(sbuf *b, const char *source, size_t bytes, const char *text)
{
    InlineView *v = b->map;
    if (xie_grow((void **)&v->slices, &v->capacity, v->count + 1, sizeof(DisplaySlice))) return -1;
    v->slices[v->count++] = (DisplaySlice){b->len, (size_t)(source - b->source), bytes};
    b->map = NULL;
    int rc = sb_put(b, text, strlen(text));
    b->map = v;
    return rc;
}

typedef struct {
    const char *name;
    unsigned style;
} HtmlStyle;
static const HtmlStyle tags[] = {
    {"strong", XIE_RUN_STRONG}, {"b", XIE_RUN_STRONG},    {"em", XIE_RUN_EMPH},
    {"i", XIE_RUN_EMPH},        {"del", XIE_RUN_STRIKE},  {"s", XIE_RUN_STRIKE},
    {"strike", XIE_RUN_STRIKE}, {"u", XIE_RUN_UNDERLINE}, {"ins", XIE_RUN_UNDERLINE},
    {"code", XIE_RUN_CODE},     {"kbd", XIE_RUN_KBD},     {"mark", XIE_RUN_MARK},
    {"sup", XIE_RUN_SUP},       {"sub", XIE_RUN_SUB}};

static int html_script_text(styled *out, const char *s, size_t n, unsigned style)
{
    static const char *upper[] = {"⁰", "¹", "²", "³", "⁴", "⁵", "⁶", "⁷",
                                  "⁸", "⁹", "⁺", "⁻", "⁼", "⁽", "⁾"};
    static const char *lower[] = {"₀", "₁", "₂", "₃", "₄", "₅", "₆", "₇",
                                  "₈", "₉", "₊", "₋", "₌", "₍", "₎"};
    const char *keys = "0123456789+-=()";
    for (size_t i = 0; i < n; i++) {
        const char *p = s[i] ? strchr(keys, s[i]) : NULL;
        if (!p) {
            if (sb_put(&out->text, s + i, 1)) return -1;
        } else if (generated(&out->text, s + i, 1,
                             (style == XIE_RUN_SUP ? upper : lower)[p - keys]))
            return -1;
    }
    return 0;
}

/* Only the mapped editor projection consumes HTML. Scanning is bounded
   even on a line full of unmatched openers. Code and keycaps stay literal. */
static int html_inline(styled *out, const char *s, size_t n, int depth, size_t *taken)
{
    *taken = 0;
    if (*s == '&') {
        static const struct {
            const char *name, *value;
        } entities[] = {{"&lt;", "<"},   {"&gt;", ">"},  {"&amp;", "&"}, {"&quot;", "\""},
                        {"&apos;", "'"}, {"&#39;", "'"}, {"&nbsp;", " "}};
        for (size_t i = 0; i < sizeof entities / sizeof *entities; i++) {
            size_t len = strlen(entities[i].name);
            if (n >= len && !memcmp(s, entities[i].name, len)) {
                *taken = len;
                return generated(&out->text, s, len, entities[i].value);
            }
        }
        return 0;
    }
    size_t limit = n < 8192 ? n : 8192;
    size_t name = 1;
    while (name < limit && name <= 7 && !html_space(s[name]) && s[name] != '/' && s[name] != '>')
        name++;
    if (name >= limit || name > 7) return 0;
    if (html_equal(s + 1, name - 1, "br")) {
        size_t i = name;
        while (i < limit && html_space(s[i])) i++;
        if (i < limit && s[i] == '/') i++;
        if (i >= limit || s[i] != '>') return 0;
        *taken = i + 1;
        return generated(&out->text, s, *taken, "\n");
    }
    if (s[name] != '>') return 0;
    const HtmlStyle *tag = NULL;
    for (size_t i = 0; i < sizeof tags / sizeof *tags; i++)
        if (html_equal(s + 1, name - 1, tags[i].name)) {
            tag = &tags[i];
            break;
        }
    if (!tag) return 0;
    size_t body = name + 1, close = body;
    unsigned nesting = 1;
    for (; close + name + 2 <= limit; close++) {
        if (s[close] != '<') continue;
        int ending = s[close + 1] == '/';
        if (s[close + name + ending] != '>' ||
            !html_equal(s + close + 1 + ending, name - 1, tag->name))
            continue;
        if (!ending)
            nesting++;
        else if (!--nesting)
            break;
    }
    if (nesting || close == body) return 0;
    size_t start = out->text.len;
    int rc;
    if (tag->style & (XIE_RUN_CODE | XIE_RUN_KBD))
        rc = sb_put(&out->text, s + body, close - body);
    else if (tag->style & (XIE_RUN_SUP | XIE_RUN_SUB))
        rc = html_script_text(out, s + body, close - body, tag->style);
    else
        rc = scan_inline(out, s + body, close - body, depth + 1);
    if (rc) return rc;
    *taken = close + name + 2;
    return styled_run(out, start, out->text.len - start, tag->style);
}

static size_t code_close(const char *s, size_t i, size_t n, size_t *width)
{
    size_t open = 1;
    while (i + open < n && s[i + open] == '`') open++;
    size_t close = n;
    for (size_t j = i + open; j + open <= n;) {
        if (s[j] != '`') {
            j++;
            continue;
        }
        size_t run = 1;
        while (j + run < n && s[j + run] == '`') run++;
        if (run == open) {
            close = j;
            break;
        }
        j += run;
    }
    *width = open;
    return close;
}

/* Only isolated pairs delimit highlights. Skip escaped punctuation and
   complete code spans so their examples cannot close the outer range. */
static size_t highlight_close(const char *s, size_t i, size_t n)
{
    while (i < n) {
        if (s[i] == '\\' && i + 1 < n) {
            i += 2;
        } else if (s[i] == '`') {
            size_t width;
            size_t close = code_close(s, i, n, &width);
            i = (close == n ? i : close) + width;
        } else if (s[i] == '=') {
            size_t start = i++;
            while (i < n && s[i] == '=') i++;
            if (i - start == 2 && !is_blank_byte(s[start - 1])) return start;
        } else
            i++;
    }
    return n;
}

/* Scan s[0..n) into display text + runs. Markers are removed; malformed or
 * unclosed ones stay as literal text. Deliberately not full CommonMark:
 * emphasis does not cross a source line, nested links are not recognised, and
 * images are handled by the host. */
static int scan_inline(styled *out, const char *s, size_t n, int depth)
{
    if (depth > 4) return sb_put(&out->text, s, n);
    int marks = out->text.map != NULL;

    size_t i = 0;
    while (i < n) {
        char c = s[i];

        if ((c == '<' || c == '&') && out->text.map) {
            size_t taken;
            if (html_inline(out, s + i, n - i, depth, &taken)) return -1;
            if (taken) {
                i += taken;
                continue;
            }
        }
        if (c == '$' && out->math && !depth) {
            InlineView part = {0};
            size_t taken = out->math(s + i, n - i, &part);
            int rc = taken ? append_math(out, s + i, taken, &part) : 0;
            inline_free(&part);
            if (rc) return -1;
            if (taken) {
                i += taken;
                continue;
            }
        }
        if (c == '\\' && i + 1 < n && ascii_punct((unsigned char)s[i + 1])) {
            if (sb_put(&out->text, s + i + 1, 1) != 0) return -1;
            i += 2;
            continue;
        }

        if (c == '`') {
            size_t open;
            size_t close = code_close(s, i, n, &open);
            if (close < n) {
                size_t start = out->text.len;
                if (sb_put(&out->text, s + i + open, close - (i + open)) != 0) return -1;
                if (styled_run(out, start, out->text.len - start, XIE_RUN_CODE) != 0) return -1;
                i = close + open;
            } else {
                if (sb_put(&out->text, s + i, open) != 0) return -1;
                i += open;
            }
            continue;
        }

        if (c == '*') {
            size_t open = 1;
            while (i + open < n && s[i + open] == '*') open++;
            size_t use = open >= 3 ? 3 : open;
            unsigned int style = use == 3   ? (XIE_RUN_STRONG | XIE_RUN_EMPH)
                                 : use == 2 ? XIE_RUN_STRONG
                                            : XIE_RUN_EMPH;
            /* Flanking rules, simplified: an opener must be followed by text and
             * a closer preceded by it. Without this "2 * 3 * 4" would italicise
             * the middle. */
            int opener = i + use < n && !is_blank_byte(s[i + use]);
            size_t close = n;
            if (opener) {
                close = find_stars(s, i + use, n, use);
                while (close < n && close > i + use && is_blank_byte(s[close - 1])) {
                    close = find_stars(s, close + use, n, use);
                }
            }
            if (close < n && close > i + use) {
                size_t start = out->text.len;
                if (scan_inline(out, s + i + use, close - (i + use), depth + 1) != 0) return -1;
                if (styled_run(out, start, out->text.len - start, style) != 0) return -1;
                i = close + use;
            } else {
                if (sb_put(&out->text, s + i, use) != 0) return -1;
                i += use;
            }
            continue;
        }

        if (marks && c == '=' && i + 2 < n && s[i + 1] == '=' && s[i + 2] != '=' &&
            (!i || s[i - 1] != '=') && !is_blank_byte(s[i + 2])) {
            size_t close = highlight_close(s, i + 2, n);
            if (close < n) {
                size_t start = out->text.len;
                if (scan_inline(out, s + i + 2, close - i - 2, depth + 1) ||
                    styled_run(out, start, out->text.len - start, XIE_RUN_MARK))
                    return -1;
                i = close + 2;
                continue;
            }
            marks = 0;
        }

        if (c == '~' && i + 1 < n && s[i + 1] == '~') {
            int opener = i + 2 < n && !is_blank_byte(s[i + 2]);
            size_t close = n;
            if (opener) {
                close = find_bytes(s, i + 2, n, "~~", 2);
                while (close < n && close > i + 2 && is_blank_byte(s[close - 1])) {
                    close = find_bytes(s, close + 2, n, "~~", 2);
                }
            }
            if (close < n && close > i + 2) {
                size_t start = out->text.len;
                if (scan_inline(out, s + i + 2, close - (i + 2), depth + 1) != 0) return -1;
                if (styled_run(out, start, out->text.len - start, XIE_RUN_STRIKE) != 0) return -1;
                i = close + 2;
            } else {
                if (sb_put(&out->text, s + i, 2) != 0) return -1;
                i += 2;
            }
            continue;
        }

        if (c == '[') {
            if (out->text.map && i + 2 < n && s[i + 1] == '^') {
                size_t end = i + 2;
                while (end < n && (unsigned char)s[end] > ' ' && s[end] != '[' && s[end] != ']')
                    end++;
                if (end > i + 2 && end < n && s[end] == ']' &&
                    (end + 1 == n || s[end + 1] != '(')) {
                    size_t start = out->text.len;
                    if (sb_put(&out->text, s + i, 1) ||
                        sb_put(&out->text, s + i + 2, end - i - 1) ||
                        remember_link(out, s, i, end + 1, start, i + 2, end - i - 2, 0) ||
                        styled_run(out, start, out->text.len - start, XIE_RUN_LINK))
                        return -1;
                    InlineView *v = out->text.map;
                    v->links[v->nlinks - 1].footnote = 1;
                    i = end + 1;
                    continue;
                }
            }
            if (out->text.map && i + 1 < n && s[i + 1] == '[') {
                size_t close = find_bytes(s, i + 2, n, "]]", 2);
                if (close < n && close > i + 2) {
                    size_t alias = find_bytes(s, i + 2, close, "|", 1);
                    size_t label = alias + 1 < close ? alias + 1 : i + 2;
                    size_t start = out->text.len;
                    if (sb_put(&out->text, s + label, close - label) ||
                        remember_link(out, s, i, close + 2, start, i + 2, alias - i - 2, 1) ||
                        styled_run(out, start, close - label, XIE_RUN_LINK))
                        return -1;
                    i = close + 2;
                    continue;
                }
            }
            /* Stop at this label's closing bracket. A later link must not
               swallow an earlier callout marker or an ordinary [word]. */
            size_t mid = i + 1, nesting = 0;
            for (; mid < n; mid++) {
                if (s[mid] == '\\' && mid + 1 < n)
                    mid++;
                else if (s[mid] == '[')
                    nesting++;
                else if (s[mid] == ']') {
                    if (!nesting) break;
                    nesting--;
                }
            }
            if (mid == n || mid + 1 == n || s[mid + 1] != '(') mid = n;
            if (mid < n) {
                size_t close = find_bytes(s, mid + 2, n, ")", 1);
                if (close < n) {
                    size_t start = out->text.len;
                    if (scan_inline(out, s + i + 1, mid - (i + 1), depth + 1) != 0) return -1;
                    if (remember_link(out, s, i, close + 1, start, mid + 2, close - mid - 2, 0))
                        return -1;
                    if (styled_run(out, start, out->text.len - start, XIE_RUN_LINK) != 0) return -1;
                    i = close + 1;
                    continue;
                }
            }
            if (sb_put(&out->text, s + i, 1) != 0) return -1;
            i++;
            continue;
        }

        size_t plain = i;
        while (plain < n) {
            char d = s[plain];
            if ((d == '<' || d == '&') && out->text.map) break;
            if (d == '$' && out->math && !depth) break;
            if (marks && d == '=' && plain + 1 < n && s[plain + 1] == '=') break;
            if (d == '\\' || d == '`' || d == '*' || d == '~' || d == '[') break;
            plain++;
        }
        if (plain == i) {
            if (sb_put(&out->text, s + i, 1) != 0) return -1;
            i++;
        } else {
            if (sb_put(&out->text, s + i, plain - i) != 0) return -1;
            i = plain;
        }
    }
    return 0;
}

int inline_build(InlineView *v, const char *src, size_t length)
{
    return inline_build_math(v, src, length, NULL);
}

int inline_build_math(InlineView *v, const char *src, size_t length, InlineMath math)
{
    ViewCell cell = {0, length, XIE_ALIGN_LEFT};
    return inline_cells(v, src, &cell, 1, math);
}

static int build_cells(InlineView *v, const char *src, ViewCell *cells, size_t count,
                       InlineMath math, size_t callout)
{
    styled out = {.math = math};
    *v = (InlineView){0};
    out.text.map = v;
    out.text.source = src;
    if (callout && (sb_put(&out.text, src + 2, callout) ||
                    styled_run(&out, 0, callout, XIE_RUN_CALLOUT | XIE_RUN_STRONG)))
        goto fail;
    size_t previous = 0;
    for (size_t i = 0; i < count; i++) {
        ViewCell cell = cells[i];
        /* Leave a distinct caret position between adjacent cells. */
        if (i && generated(&out.text, src + previous, cell.left - previous, " ")) goto fail;
        cells[i].left = out.text.len;
        if (scan_inline(&out, src + cell.left, cell.right - cell.left, 0)) goto fail;
        cells[i].right = out.text.len;
        previous = cell.right;
    }
    v->text = out.text.data;
    v->len = out.text.len;
    v->runs = out.runs;
    v->nruns = out.nruns;
    for (size_t i = 1; i < v->nruns; i++)
        if (v->runs[i].start < v->runs[i - 1].start + v->runs[i - 1].len) v->overlapping = 1;
    return 0;
fail:
    styled_free(&out);
    inline_free(v);
    return -1;
}

int inline_cells(InlineView *v, const char *src, ViewCell *cells, size_t count, InlineMath math)
{
    return build_cells(v, src, cells, count, math, 0);
}

int inline_quote(InlineView *v, const char *src, size_t length, InlineMath math)
{
    if (length >= 4 && src[0] == '[' && src[1] == '!') {
        size_t i = 2;
        while (i < length && ((src[i] >= 'A' && src[i] <= 'Z') ||
                              (src[i] >= 'a' && src[i] <= 'z') || src[i] == '-'))
            i++;
        if (i > 2 && i < length && src[i] == ']' &&
            (i + 1 == length || src[i + 1] == ' ' || src[i + 1] == '\t')) {
            ViewCell cell = {.left = i + 1, .right = length};
            return build_cells(v, src, &cell, 1, math, i - 2);
        }
    }
    return inline_build_math(v, src, length, math);
}

void inline_free(InlineView *v)
{
    free(v->text);
    free(v->slices);
    free(v->links);
    free(v->formulas);
    free(v->runs);
    *v = (InlineView){0};
}

/* Scan a finished string into the output. */
static int styled_scan(styled *out, sbuf *src)
{
    return scan_inline(out, src->data ? src->data : "", src->len, 0);
}

/* --------------------------------------------------------------- row helpers */

static int is_blank_byte(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

static void span_trim(const char *s, size_t *begin, size_t *end)
{
    while (*begin < *end && is_blank_byte(s[*begin])) (*begin)++;
    while (*end > *begin && is_blank_byte(s[*end - 1])) (*end)--;
}

static xie_display_row *rows_push(xie_display_block *b)
{
    if (xie_grow((void **)&b->rows, &b->rows_cap, b->nrows + 1, sizeof(xie_display_row)) != 0) {
        return NULL;
    }
    xie_display_row *r = &b->rows[b->nrows++];
    memset(r, 0, sizeof(*r));
    return r;
}

static void row_free(xie_display_row *r)
{
    free(r->text);
    free(r->runs);
    for (size_t i = 0; i < r->ncells; i++) {
        free(r->cells[i].text);
        free(r->cells[i].runs);
    }
    free(r->cells);
    memset(r, 0, sizeof(*r));
}

static void block_rows_free(xie_display_block *b)
{
    for (size_t i = 0; i < b->nrows; i++) row_free(&b->rows[i]);
    free(b->rows);
    b->rows = NULL;
    b->nrows = 0;
    b->rows_cap = 0;
    b->parsed = 0;
}

/* Move a finished styled string into a row. */
static void styled_into_row(xie_display_row *r, styled *st)
{
    styled_finish(st);
    r->text = st->text.data;
    r->len = st->text.len;
    r->runs = st->runs;
    r->nruns = st->nruns;
    r->runs_cap = st->cap;
    memset(st, 0, sizeof(*st));
}

/* ------------------------------------------------------------ block parsing */

/* One line: [pos, *line_end), and the next line start (end when there is no
 * newline). */
static size_t line_at(const char *text, size_t end, size_t pos, size_t *line_end)
{
    size_t e = pos;
    while (e < end && text[e] != '\n') e++;
    *line_end = e;
    return e < end ? e + 1 : end;
}

static int parse_joined(xie_display_block *b, const char *text, size_t start, size_t end,
                        xie_row_kind kind, int quote)
{
    sbuf joined;
    memset(&joined, 0, sizeof(joined));

    size_t pos = start;
    int any = 0;
    while (pos < end) {
        size_t le = 0;
        size_t next = line_at(text, end, pos, &le);

        size_t a = pos;
        size_t e = le;
        if (quote) {
            size_t marker = xie_quote_marker_len(text + pos, le - pos);
            if (marker > le - pos) marker = le - pos;
            a = pos + marker;
        }
        span_trim(text, &a, &e);
        if (e > a) {
            if (any && sb_ch(&joined, ' ') != 0) goto fail;
            if (sb_put(&joined, text + a, e - a) != 0) goto fail;
            any = 1;
        }
        pos = next;
    }

    styled st;
    memset(&st, 0, sizeof(st));
    if (styled_scan(&st, &joined) != 0) {
        styled_free(&st);
        goto fail;
    }
    free(joined.data);

    xie_display_row *row = rows_push(b);
    if (!row) {
        styled_free(&st);
        return -1;
    }
    row->kind = kind;
    row->src_start = start;
    row->src_end = end;
    styled_into_row(row, &st);
    return 0;

fail:
    free(joined.data);
    return -1;
}

static int parse_heading(xie_display_block *b, const char *text, size_t start, size_t end,
                         unsigned char level)
{
    size_t le = 0;
    (void)line_at(text, end, start, &le);
    size_t a = 0, e = 0;
    if (xie_heading_parse(text + start, le - start, &a, &e) == 0) {
        a = start;
        e = le;
    } else {
        a += start;
        e += start;
    }

    styled st;
    memset(&st, 0, sizeof(st));
    if (scan_inline(&st, text + a, e - a, 0) != 0) {
        styled_free(&st);
        return -1;
    }

    xie_display_row *row = rows_push(b);
    if (!row) {
        styled_free(&st);
        return -1;
    }
    row->kind = XIE_ROW_HEADING;
    row->level = level;
    row->src_start = start;
    row->src_end = le;
    styled_into_row(row, &st);
    return 0;
}

/* Ordered marker value ("12." -> 12). */
static unsigned int ordered_number(const char *s, size_t n)
{
    size_t i = 0;
    while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
    unsigned int v = 0;
    while (i < n && s[i] >= '0' && s[i] <= '9') {
        if (v < 100000u) v = v * 10u + (unsigned int)(s[i] - '0');
        i++;
    }
    return v;
}

/* A GFM task marker: "[ ] " / "[x] " (checked) or with the bracket at the end of
 * the item. Returns the number of bytes to skip, 0 when it is not one; *checked
 * gets the state. */
static size_t task_marker(const char *s, size_t n, int *checked)
{
    if (n < 3 || s[0] != '[' || s[2] != ']') return 0;
    if (s[1] != ' ' && s[1] != 'x' && s[1] != 'X') return 0;
    if (n > 3 && s[3] != ' ' && s[3] != '\t') return 0;

    size_t skip = 3;
    if (skip < n && (s[skip] == ' ' || s[skip] == '\t')) skip++;
    *checked = s[1] != ' ';
    return skip;
}

static int parse_list_block(xie_display_block *b, const char *text, size_t start, size_t end)
{
    size_t pos = start;
    while (pos < end) {
        size_t le = 0;
        size_t next = line_at(text, end, pos, &le);
        size_t linelen = le - pos;

        size_t marker = xie_list_item_len(text + pos, linelen);
        if (marker == 0) {
            /* The scanner merges only item lines; a zero marker here means the
             * two rules disagree. Keep the text visible as a paragraph row
             * instead of silently dropping it. */
            xie_display_row *row = rows_push(b);
            if (!row) return -1;
            styled st;
            memset(&st, 0, sizeof(st));
            size_t a = pos, e = le;
            span_trim(text, &a, &e);
            if (scan_inline(&st, text + a, e - a, 0) != 0) {
                styled_free(&st);
                return -1;
            }
            row->kind = XIE_ROW_PARAGRAPH;
            row->src_start = pos;
            row->src_end = le;
            styled_into_row(row, &st);
            pos = next;
            continue;
        }

        size_t indent = xie_indent_cols(text + pos, linelen, NULL);
        size_t first = 0;
        while (first < linelen && (text[pos + first] == ' ' || text[pos + first] == '\t')) first++;
        char mark = text[pos + first];
        int ordered = mark >= '0' && mark <= '9';
        unsigned int number = ordered ? ordered_number(text + pos, linelen) : 0;

        size_t a = pos + marker;
        size_t e = le;
        while (a < e && (text[a] == ' ' || text[a] == '\t')) a++;

        int checked = 0;
        size_t skip = task_marker(text + a, e - a, &checked);
        if (skip > 0) {
            a += skip;
            while (a < e && (text[a] == ' ' || text[a] == '\t')) a++;
        }
        span_trim(text, &a, &e);

        styled st;
        memset(&st, 0, sizeof(st));
        if (scan_inline(&st, text + a, e - a, 0) != 0) {
            styled_free(&st);
            return -1;
        }

        xie_display_row *row = rows_push(b);
        if (!row) {
            styled_free(&st);
            return -1;
        }
        row->kind = skip > 0 ? XIE_ROW_TASK : XIE_ROW_LIST;
        row->marker = ordered ? XIE_LIST_ORDERED : XIE_LIST_BULLET;
        row->number = number;
        row->checked = checked ? 1 : 0;
        row->indent = indent;
        row->src_start = pos;
        row->src_end = le;
        styled_into_row(row, &st);
        pos = next;
    }
    return 0;
}

static int parse_code_block(xie_display_block *b, const char *text, size_t start, size_t end)
{
    size_t pos = 0;
    size_t first_end = 0;
    (void)line_at(text, end, start, &first_end);
    xie_fence marker = xie_fence_open(text + start, first_end - start);

    pos = start;
    while (pos < end) {
        size_t le = 0;
        size_t next = line_at(text, end, pos, &le);
        int is_first = pos == start;
        int is_last = next >= end;

        if (is_first && marker.marker) {
            pos = next;
            continue;
        }
        if (is_last && xie_fence_close(text + pos, le - pos, marker)) break;

        size_t e = le;
        if (e > pos && text[e - 1] == '\r') e--;

        xie_display_row *row = rows_push(b);
        if (!row) return -1;
        row->kind = XIE_ROW_CODE;
        row->src_start = pos;
        row->src_end = le;
        row->len = e - pos;
        row->text = (char *)malloc(row->len + 1);
        if (!row->text) return -1;
        if (row->len) memcpy(row->text, text + pos, row->len);
        row->text[row->len] = 0;
        pos = next;
    }
    return 0;
}

/* Split a table line into cell spans (positions relative to `line`). Leading and
 * trailing pipes are optional and not cells; spaces around cells are trimmed.
 * Backslash-escaped pipes are not supported (ADR-0012). */
typedef struct {
    size_t *starts;
    size_t *ends;
    size_t count;
} cell_spans;

static void cells_free(cell_spans *c)
{
    free(c->starts);
    free(c->ends);
    memset(c, 0, sizeof(*c));
}

static int split_cells(const char *line, size_t len, cell_spans *out)
{
    memset(out, 0, sizeof(*out));

    size_t a = 0, e = len;
    span_trim(line, &a, &e);
    if (a < e && line[a] == '|') a++;
    if (e > a && line[e - 1] == '|') e--;

    size_t count = 0;
    for (size_t i = a; i <= e; i++) {
        if (i == e || line[i] == '|') count++;
    }
    if (count == 0) return 0;

    out->starts = (size_t *)malloc(count * sizeof(size_t));
    out->ends = (size_t *)malloc(count * sizeof(size_t));
    if (!out->starts || !out->ends) {
        cells_free(out);
        return -1;
    }

    size_t cell = a;
    for (size_t i = a; i <= e; i++) {
        if (i != e && line[i] != '|') continue;
        size_t s = cell, t = i;
        span_trim(line, &s, &t);
        out->starts[out->count] = s;
        out->ends[out->count] = t;
        out->count++;
        cell = i + 1;
    }
    return 0;
}

/* Column alignment from a delimiter cell ("---", ":---:", "---:"). */
static xie_align cell_align(const char *s, size_t n)
{
    size_t a = 0, e = n;
    span_trim(s, &a, &e);
    if (e <= a) return XIE_ALIGN_LEFT;
    int left = s[a] == ':';
    int right = s[e - 1] == ':';
    if (left && right) return XIE_ALIGN_CENTER;
    if (right) return XIE_ALIGN_RIGHT;
    return XIE_ALIGN_LEFT;
}

static int fill_cell(xie_display_cell *cell, const char *s, size_t len, xie_align align, int header)
{
    styled st;
    memset(&st, 0, sizeof(st));
    if (scan_inline(&st, s, len, 0) != 0) {
        styled_free(&st);
        return -1;
    }
    if (header && styled_run(&st, 0, st.text.len, XIE_RUN_STRONG) != 0) {
        styled_free(&st);
        return -1;
    }
    styled_finish(&st);
    cell->text = st.text.data;
    cell->len = st.text.len;
    cell->runs = st.runs;
    cell->nruns = st.nruns;
    cell->runs_cap = st.cap;
    cell->align = align;
    return 0;
}

static int table_row_push(xie_display_block *b, const char *line, size_t line_start,
                          size_t line_end, const cell_spans *spans, size_t ncols,
                          const xie_align *aligns, int header)
{
    xie_display_row *row = rows_push(b);
    if (!row) return -1;
    row->kind = XIE_ROW_TABLE;
    row->header = header ? 1 : 0;
    row->src_start = line_start;
    row->src_end = line_end;
    row->ncells = ncols;
    row->cells = (xie_display_cell *)calloc(ncols, sizeof(xie_display_cell));
    if (!row->cells) return -1;

    for (size_t c = 0; c < ncols; c++) {
        const char *cell = "";
        size_t len = 0;
        if (c < spans->count) {
            cell = line + spans->starts[c];
            len = spans->ends[c] - spans->starts[c];
        }
        if (fill_cell(&row->cells[c], cell, len, aligns[c], header) != 0) return -1;
    }
    return 0;
}

static int parse_table_block(xie_display_block *b, const char *text, size_t start, size_t end)
{
    if (start >= end) return 0;

    size_t le = 0;
    size_t line_start = start;
    size_t next = line_at(text, end, start, &le);

    cell_spans header;
    if (split_cells(text + line_start, le - line_start, &header) != 0) return -1;
    size_t ncols = header.count ? header.count : 1;

    xie_align *aligns = (xie_align *)calloc(ncols, sizeof(xie_align));
    if (!aligns) {
        cells_free(&header);
        return -1;
    }

    /* The delimiter row is the second line; it is not drawn, only read for the
     * column alignments. */
    int rc = 0;
    size_t pos = next;
    if (pos < end) {
        size_t dstart = pos;
        next = line_at(text, end, pos, &le);
        cell_spans delim;
        if (split_cells(text + dstart, le - dstart, &delim) == 0) {
            for (size_t c = 0; c < ncols; c++) {
                if (c < delim.count) {
                    aligns[c] = cell_align(text + dstart + delim.starts[c],
                                           delim.ends[c] - delim.starts[c]);
                }
            }
            cells_free(&delim);
        }
        pos = next;
    }

    if (rc == 0) {
        rc = table_row_push(b, text + line_start, line_start, le, &header, ncols, aligns, 1);
    }
    cells_free(&header);

    while (rc == 0 && pos < end) {
        size_t bstart = pos;
        next = line_at(text, end, pos, &le);
        cell_spans cells;
        if (split_cells(text + bstart, le - bstart, &cells) == 0) {
            rc = table_row_push(b, text + bstart, bstart, le, &cells, ncols, aligns, 0);
            cells_free(&cells);
        }
        pos = next;
    }

    free(aligns);
    return rc;
}

/* --------------------------------------------------------------- dispatching */

static int parse_block_rows(xie_display *d, xie_display_block *b)
{
    const char *text = d->text;
    size_t start = b->src_start;
    size_t end = b->src_end;

    switch (b->kind) {
    case XIE_BLOCK_HEADING:
        return parse_heading(b, text, start, end, b->level);
    case XIE_BLOCK_QUOTE:
        return parse_joined(b, text, start, end, XIE_ROW_QUOTE, 1);
    case XIE_BLOCK_LIST:
        return parse_list_block(b, text, start, end);
    case XIE_BLOCK_CODE:
        return parse_code_block(b, text, start, end);
    case XIE_BLOCK_TABLE:
        return parse_table_block(b, text, start, end);
    case XIE_BLOCK_HR: {
        xie_display_row *row = rows_push(b);
        if (!row) return -1;
        row->kind = XIE_ROW_RULE;
        row->src_start = start;
        row->src_end = end;
        return 0;
    }
    case XIE_BLOCK_BLANK: {
        /* A run of blank lines is spacing: one row, no text. */
        size_t le = 0;
        (void)line_at(text, end, start, &le);
        xie_display_row *row = rows_push(b);
        if (!row) return -1;
        row->kind = XIE_ROW_BLANK;
        row->src_start = start;
        row->src_end = le;
        return 0;
    }
    case XIE_BLOCK_PARAGRAPH:
    default:
        return parse_joined(b, text, start, end, XIE_ROW_PARAGRAPH, 0);
    }
}

/* ------------------------------------------------------------------ model */

static uint32_t block_hash(const char *text, const xie_block *b)
{
    uint32_t h = 2166136261u;
    for (size_t i = b->start; i < b->end; i++) {
        h ^= (unsigned char)text[i];
        h *= 16777619u;
    }
    h ^= (uint32_t)b->kind;
    h *= 16777619u;
    h ^= (uint32_t)b->level;
    h *= 16777619u;
    return h;
}

void xie_display_init(xie_display *d)
{
    memset(d, 0, sizeof(*d));
}

void xie_display_free(xie_display *d)
{
    if (!d) return;
    for (size_t i = 0; i < d->count; i++) block_rows_free(&d->blocks[i]);
    free(d->blocks);
    memset(d, 0, sizeof(*d));
}

int xie_display_build(xie_display *d, const char *text, size_t len, const xie_blocks *b)
{
    if (!d) return -1;

    for (size_t i = 0; i < d->count; i++) block_rows_free(&d->blocks[i]);
    free(d->blocks);
    d->blocks = NULL;
    d->count = 0;
    d->cap = 0;
    d->text = text ? text : "";
    d->len = text ? len : 0;

    if (!b || b->count == 0) return 0;
    if (xie_grow((void **)&d->blocks, &d->cap, b->count, sizeof(xie_display_block)) != 0) {
        return -1;
    }
    memset(d->blocks, 0, b->count * sizeof(xie_display_block));

    for (size_t i = 0; i < b->count; i++) {
        const xie_block *src = &b->items[i];
        xie_display_block *dst = &d->blocks[i];
        dst->kind = src->kind;
        dst->level = src->level;
        dst->src_start = src->start;
        dst->src_end = src->end;
        dst->first_line = src->first_line;
        dst->last_line = src->last_line;
        dst->hash = block_hash(d->text, src);
        dst->parsed = 0;
    }
    d->count = b->count;
    return 0;
}

const xie_display_block *xie_display_ready(xie_display *d, size_t index)
{
    if (!d || index >= d->count) return NULL;
    xie_display_block *b = &d->blocks[index];
    if (!b->parsed) {
        if (parse_block_rows(d, b) != 0) {
            block_rows_free(b);
            return NULL;
        }
        b->parsed = 1;
    }
    return b;
}
