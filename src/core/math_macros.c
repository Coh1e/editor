#include "math_text.h"
#include <stdlib.h>
#include <string.h>

/* Definitions own their bytes. An ordinary edit can relocate the document
   without rebuilding the view, and workers receive only expanded copies. */
typedef struct {
    char name[65];
    size_t length;
    unsigned args;
    size_t default_size; /* includes a terminator so [] differs from no default */
    char body[];
} Definition;

struct MathMacros {
    Definition *items[64];
    size_t count;
    size_t remaining;
};

typedef struct {
    const char *data;
    size_t len;
} Span;

void math_macros_free(MathMacros *m)
{
    if (!m) return;
    for (size_t i = 0; i < m->count; i++) free(m->items[i]);
    free(m);
}

static int alpha(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static void spaces(Span s, size_t *pos)
{
    while (*pos < s.len && (s.data[*pos] == ' ' || s.data[*pos] == '\t')) (*pos)++;
}

static int group(Span s, size_t *pos, Span *value)
{
    spaces(s, pos);
    if (*pos == s.len || s.data[*pos] != '{') return 0;
    size_t start = ++*pos;
    unsigned depth = 1;
    while (*pos < s.len) {
        char c = s.data[(*pos)++];
        if (c == '\\' && *pos < s.len)
            (*pos)++;
        else if (c == '{')
            depth++;
        else if (c == '}' && !--depth) {
            *value = (Span){s.data + start, *pos - start - 1};
            return 1;
        }
    }
    return 0;
}

/* A closing bracket inside a brace group or escaped by TeX is literal. */
static int optional(Span s, size_t *pos, Span *value)
{
    size_t start = ++*pos;
    while (*pos < s.len) {
        char c = s.data[*pos];
        if (c == '{') {
            Span nested;
            if (!group(s, pos, &nested)) return 0;
        } else if (c == ']') {
            *value = (Span){s.data + start, *pos - start};
            (*pos)++;
            return 1;
        } else if (c == '}')
            return 0;
        else
            *pos += c == '\\' && *pos + 1 < s.len ? 2 : 1;
    }
    return 0;
}

static const Definition *find(const MathMacros *m, const char *name, size_t n)
{
    if (!m || !n || n > 64) return NULL;
    for (size_t i = 0; i < m->count; i++)
        if (!strncmp(name, m->items[i]->name, n) && !m->items[i]->name[n]) return m->items[i];
    return NULL;
}

typedef struct {
    Span name, body, fallback;
    unsigned args;
} MacroParts;

static int parse_definition(Span line, MacroParts *parts)
{
    size_t at = 0;
    spaces(line, &at);
    if (line.len - at < 11 || memcmp(line.data + at, "\\newcommand", 11)) return 0;
    at += 11;
    Span name, body;
    if (!group(line, &at, &name) || name.len < 2 || name.len > 65 || name.data[0] != '\\') return 0;
    for (size_t i = 1; i < name.len; i++)
        if (!alpha(name.data[i])) return 0;
    spaces(line, &at);
    unsigned args = 0;
    if (line.len - at >= 3 && line.data[at] == '[' && line.data[at + 2] == ']') {
        args = (unsigned)(line.data[at + 1] - '0');
        if (args > 9) return 0;
        at += 3;
    }
    Span fallback = {0};
    spaces(line, &at);
    if (args && at < line.len && line.data[at] == '[' && !optional(line, &at, &fallback)) return 0;
    if (!group(line, &at, &body) || !body.len || body.len > 4096 || fallback.len > 4096 - body.len)
        return 0;
    spaces(line, &at);
    if (at != line.len) return 0;
    *parts = (MacroParts){name, body, fallback, args};
    return 1;
}

int math_definitions_only(const char *s, size_t n)
{
    int found = 0;
    while (n) {
        const char *lf = memchr(s, '\n', n);
        size_t len = lf ? (size_t)(lf - s) : n;
        Span line = {s, len - (len && s[len - 1] == '\r')};
        size_t at = 0;
        spaces(line, &at);
        if (at != line.len) {
            MacroParts parts;
            if (!parse_definition(line, &parts)) return 0;
            found = 1;
        }
        if (!lf) break;
        s += len + 1;
        n -= len + 1;
    }
    return found;
}

static int define(MathMacros *m, Span line)
{
    MacroParts parts;
    if (!parse_definition(line, &parts)) return 1;
    Span name = parts.name, body = parts.body, fallback = parts.fallback;
    unsigned args = parts.args;
    if (find(m, name.data + 1, name.len - 1)) return 1;
    size_t extra = fallback.data ? fallback.len + 1 : 0;
    Definition *d = calloc(1, sizeof *d + body.len + extra);
    if (!d) return 0;
    memcpy(d->name, name.data + 1, name.len - 1);
    memcpy(d->body, body.data, body.len);
    d->default_size = extra;
    if (extra) memcpy(d->body + body.len, fallback.data, fallback.len);
    d->length = body.len;
    d->args = args;
    m->items[m->count++] = d;
    return 1;
}

static int append(xie_buffer *out, const char *s, size_t n, size_t *budget)
{
    if (n > *budget || n > 65536 - out->len) return 0;
    *budget -= n;
    return !xie_buf_insert(out, out->len, s, n);
}

static int expand(const MathMacros *m, Span s, xie_buffer *out, int depth, size_t *budget);

static int invoke(const MathMacros *m, const Definition *d, Span s, size_t *at, xie_buffer *out,
                  int depth, size_t *budget)
{
    if (depth >= 16) return 0;
    Span args[9];
    if (d->default_size) {
        spaces(s, at);
        if (*at < s.len && s.data[*at] == '[') {
            if (!optional(s, at, &args[0])) return 0;
        } else
            args[0] = (Span){d->body + d->length, d->default_size - 1};
    }
    for (unsigned i = d->default_size != 0; i < d->args; i++)
        if (!group(s, at, &args[i])) return 0;
    xie_buffer text = {0};
    int ok = 0;
    for (size_t i = 0; i < d->length;) {
        char c = d->body[i++];
        if (c == '#' && i < d->length) {
            unsigned index = (unsigned)(d->body[i++] - '1');
            if (index >= d->args || !append(&text, args[index].data, args[index].len, budget))
                goto done;
        } else {
            size_t n = c == '\\' && i < d->length ? 2 : 1;
            if (!append(&text, d->body + i - 1, n, budget)) goto done;
            i += n - 1;
        }
    }
    ok = text.len && append(out, "{", 1, budget) &&
         expand(m, (Span){text.data, text.len}, out, depth + 1, budget) &&
         append(out, "}", 1, budget);
done:
    xie_buf_free(&text);
    return ok;
}

static int expand(const MathMacros *m, Span s, xie_buffer *out, int depth, size_t *budget)
{
    for (size_t i = 0; i < s.len;) {
        size_t start = i;
        if (s.data[i++] == '\\' && i < s.len) {
            if (!alpha(s.data[i]))
                i++;
            else {
                while (i < s.len && alpha(s.data[i])) i++;
                const Definition *d = find(m, s.data + start + 1, i - start - 1);
                if (d) {
                    if (!invoke(m, d, s, &i, out, depth, budget)) return 0;
                    continue;
                }
            }
        }
        if (!append(out, s.data + start, i - start, budget)) return 0;
    }
    return 1;
}

int math_expand(const MathMacros *m, const char *s, size_t n, xie_buffer *out)
{
    size_t budget = 262144;
    return expand(m, (Span){s, n}, out, 0, &budget);
}

/* InlineMath is a synchronous callback with no context parameter. Install
   the dictionary only while projecting this view on the calling thread. */
static _Thread_local MathMacros *current;

int math_macro_call(const char *s, size_t end, size_t from, size_t *at, InlineView *result)
{
    const Definition *d = find(current, s + from + 1, *at - from - 1);
    if (!d) return 0;
    xie_buffer text = {0};
    /* Bound cumulative transient work and retained projection size even
       when one short call is repeated throughout an untrusted document. */
    size_t initial = current->remaining < 262144 ? current->remaining : 262144;
    size_t budget = initial;
    int ok = invoke(current, d, (Span){s, end}, at, &text, 0, &budget);
    current->remaining -= initial - budget;
    MathMacros *saved = current;
    current = NULL;
    if (ok) ok = math_convert(text.data, 0, text.len, result);
    current = saved;
    xie_buf_free(&text);
    return ok ? 1 : -1;
}

int math_collect(View *v, const Edit *doc, ViewMode mode, MathMacros **macros)
{
    const char *src = doc->text.data;
    math_macros_free(*macros);
    *macros = NULL;
    if (mode != VIEW_SOURCE && src && strstr(src, "\\newcommand")) {
        if (view_build(v, doc, VIEW_SOURCE)) return 0;
        MathMacros *m = *macros = calloc(1, sizeof *m);
        if (!m) return 0;
        m->remaining = 4 * 1024 * 1024;
        for (size_t i = 0; i < v->count && m->count < 64; i++) {
            const ViewLine *l = &v->lines[i];
            if (l->kind != XIE_BLOCK_CODE && !define(m, (Span){src + l->start, l->end - l->start}))
                return 0;
        }
    }
    return 1;
}

int math_build(View *v, const Edit *doc, ViewMode mode, MathMacros **macros)
{
    if (!math_collect(v, doc, mode, macros)) return 0;
    const char *src = doc->text.data;
    MathMacros *saved = current;
    current = *macros;
    v->math = math_text;
    int ok = !view_build(v, doc, mode) && math_blocks(v, src);
    current = saved;
    return ok;
}
