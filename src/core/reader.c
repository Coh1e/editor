#include "reader.h"
#include "frontmatter.h"
#include "html.h"
#include "grow.h"
#include <stdio.h>

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "md4c-html.h"
#include "entity.h"

#define READER_DIALECT (MD_DIALECT_GITHUB | MD_FLAG_KEEPFOOTNOTES)

typedef struct {
    const char *token;
    size_t len, target;
    int definition;
} Note;

typedef struct {
    Note *items;
    size_t count, capacity, cursor;
    const char *src;
} Notes;

static int compare_position(const void *a, const void *b)
{
    const Note *x = a, *y = b;
    return (x->token > y->token) - (x->token < y->token);
}

static int compare_note(const void *a, const void *b)
{
    const Note *x = a, *y = b;
    if (x->len != y->len) return x->len < y->len ? -1 : 1;
    int order = memcmp(x->token, y->token, x->len);
    return order ? order : compare_position(a, b);
}

static void pair_notes(Notes *notes)
{
    if (notes->count < 2) return;
    Note *items = notes->items;
    qsort(items, notes->count, sizeof *items, compare_note);
    for (size_t i = 0, end; i < notes->count; i = end) {
        size_t first[2] = {0};
        for (end = i; end < notes->count && items[end].len == items[i].len &&
                      !memcmp(items[i].token, items[end].token, items[i].len);
             end++) {
            size_t *slot = &first[items[end].definition];
            if (!*slot) *slot = (size_t)(items[end].token - notes->src) + 1;
        }
        for (size_t j = i; j < end; j++) items[j].target = first[!items[j].definition];
    }
    qsort(items, notes->count, sizeof *items, compare_position);
}

typedef struct {
    const char *src;
    char *query;
    char *text;
    size_t used, capacity, line, start, end;
    unsigned level, selected;
    ReaderVisit visit;
    ReaderWrite image;
    Notes *notes;
    unsigned nested;
    void *context;
    size_t base;
} Section;

static int enter(MD_BLOCKTYPE type, void *detail, void *user)
{
    if (type != MD_BLOCK_H) return 0;
    Section *s = user;
    MD_BLOCK_H_DETAIL *h = detail;
    s->line = h->content_offset;
    while (s->line && s->src[s->line - 1] != '\n' && s->src[s->line - 1] != '\r') s->line--;
    if (s->selected && h->level <= s->selected) {
        s->end = s->line;
        /* MD4C's MD_CHECK propagates only negative callback results. */
        return -1;
    }
    s->used = 0;
    s->level = h->level;
    return 0;
}

static int hex(char c);

static unsigned scalar(char *out, unsigned cp)
{
    if (!cp || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) cp = 0xfffd;
    unsigned n = cp < 128 ? 1 : cp < 2048 ? 2 : cp < 65536 ? 3 : 4;
    for (unsigned i = n - 1; i; i--) {
        out[i] = (char)(0x80 | (cp & 63));
        cp >>= 6;
    }
    out[0] = (char)(cp | (n == 1 ? 0 : n == 2 ? 0xc0 : n == 3 ? 0xe0 : 0xf0));
    return n;
}

/* Preserve unknown names verbatim. */
static unsigned decode_entity(const char *data, MD_SIZE len, char out[8])
{
    if (len < 3) return 0;
    if (data[1] == '#') {
        unsigned base = data[2] == 'x' || data[2] == 'X' ? 16 : 10;
        if (len > 10 || len < (base == 16 ? 5u : 4u)) return 0;
        unsigned cp = 0;
        for (MD_SIZE i = base == 16 ? 3 : 2; i < len - 1; i++) {
            unsigned digit = (unsigned)hex(data[i]);
            if (digit >= base) return 0;
            cp = cp * base + digit;
        }
        return scalar(out, cp);
    }
    const ENTITY *entity = entity_lookup(data, len);
    if (!entity) return 0;
    unsigned n = scalar(out, entity->codepoints[0]);
    if (entity->codepoints[1]) n += scalar(out + n, entity->codepoints[1]);
    return n;
}

char *reader_target(const char *src, size_t len)
{
    if (len > SIZE_MAX - 5) return NULL;
    char *out = malloc(len + 5);
    if (!out) return NULL;
    size_t used = 0;
    for (size_t i = 0; i < len; i++) {
        if (src[i] == '\\' && i + 1 < len) {
            unsigned char c = (unsigned char)src[i + 1];
            if ((c >= '!' && c <= '/') || (c >= ':' && c <= '@') || (c >= '[' && c <= '`') ||
                (c >= '{' && c <= '~'))
                i++;
        } else if (src[i] == '&') {
            /* MD4C permits 48 name bytes plus '&' and ';'. */
            size_t span = len - i < 50 ? len - i : 50;
            const char *end = memchr(src + i, ';', span);
            if (end) {
                MD_SIZE n = (MD_SIZE)(end - (src + i)) + 1;
                char bytes[8];
                unsigned count = decode_entity(src + i, n, bytes);
                if (count && count <= n) {
                    memcpy(out + used, bytes, count);
                    used += count;
                    i += n - 1;
                    continue;
                }
            }
        }
        out[used++] = src[i];
    }
    out[used] = 0;
    return out;
}

static int collect(MD_TEXTTYPE type, const char *data, MD_SIZE len, void *user)
{
    Section *s = user;
    if (type == MD_TEXT_NOTE && s->notes && !s->nested) {
        Notes *n = s->notes;
        if (xie_grow((void **)&n->items, &n->capacity, n->count + 1, sizeof *n->items)) return -1;
        size_t pos = (size_t)(data - s->src), start = pos;
        while (start && pos - start < 3 && s->src[start - 1] == ' ') start--;
        int def = pos + len < s->end && data[len] == ':' &&
                  (!start || s->src[start - 1] == '\n' || s->src[start - 1] == '\r');
        n->items[n->count++] = (Note){data, len, 0, def};
    }
    if (s->image) {
        size_t begin, end;
        if (type == MD_TEXT_HTML && html_image(data, len, &begin, &end))
            return s->image(data + begin, end - begin, s->context) ? -1 : 0;
        /* MD4C treats ![ as a potential ordinary image opener, so ![[...]]
           arrives as text. Use its source range even if inline markup splits
           the filename across callbacks. Code spans and fences never enter. */
        if (type == MD_TEXT_NORMAL) {
            size_t pos = (uintptr_t)data - (uintptr_t)s->src;
            if (pos >= s->end || len > s->end - pos) return 0;
            for (size_t i = pos; i < pos + len && s->end - i >= 6; i++) {
                if (memcmp(s->src + i, "![[", 3)) continue;
                size_t start = i;
                while (start && s->src[start - 1] == '\\') start--;
                if ((i - start) % 2) continue;
                size_t j = i + 3, pipe = 0;
                while (j + 1 < s->end && j - i < 4096 && s->src[j] != '\n' && s->src[j] != '\r') {
                    if (s->src[j] == '|' && !pipe) pipe = j;
                    if (s->src[j] == ']' && s->src[j + 1] == ']') {
                        size_t stop = pipe ? pipe : j;
                        if (stop > i + 3 && s->image(s->src + i + 3, stop - i - 3, s->context))
                            return -1;
                        i = j + 1;
                        break;
                    }
                    j++;
                }
            }
        }
        return 0;
    }
    if (!s->level || s->selected || type == MD_TEXT_HTML) return 0;
    char decoded[8];
    if (type == MD_TEXT_ENTITY || type == MD_TEXT_NULLCHAR) {
        unsigned n =
            type == MD_TEXT_NULLCHAR ? scalar(decoded, 0) : decode_entity(data, len, decoded);
        if (n) {
            data = decoded;
            len = n;
        }
    }
    if (type == MD_TEXT_SOFTBR || type == MD_TEXT_BR) {
        data = " ";
        len = 1;
    }
    if (len > SIZE_MAX - s->used - 1) return -1;
    size_t need = s->used + len + 1;
    if (need > s->capacity) {
        size_t cap = need > SIZE_MAX / 2 ? need : need * 2;
        char *p = realloc(s->text, cap);
        if (!p) return -1;
        s->text = p;
        s->capacity = cap;
    }
    memcpy(s->text + s->used, data, len);
    s->used += len;
    s->text[s->used] = 0;
    return 0;
}

/* Fold only comparison keys. Section boundaries remain original byte offsets. */
static char *section_key(const char *text, size_t len)
{
    char *key = NULL;
    size_t used = 0, capacity = 0;
    if (!len || len >= UINT_MAX) return NULL;
    while (len) {
        /* One input scalar can fold to three UTF-8 scalars plus the terminator. */
        if (used > SIZE_MAX - 13 || xie_grow((void **)&key, &capacity, used + 13, 1)) {
            free(key);
            return NULL;
        }
        unsigned char c = (unsigned char)*text;
        if (c < 128) {
            key[used++] = c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
            text++;
            len--;
        } else {
            unsigned points[3];
            MD_SIZE consumed;
            unsigned count = md_fold_next(text, (MD_SIZE)len, &consumed, points);
            for (unsigned i = 0; i < count; i++) used += scalar(key + used, points[i]);
            text += consumed;
            len -= consumed;
        }
    }
    key[used] = 0;
    return key;
}

static int leave(MD_BLOCKTYPE type, void *detail, void *user)
{
    (void)detail;
    Section *s = user;
    if (type != MD_BLOCK_H) return 0;
    if (s->visit) {
        unsigned level = s->level;
        s->level = 0;
        return s->visit(READER_HEADING, s->base + s->line, level, s->used ? s->text : "", s->used,
                        s->context)
                   ? -1
                   : 0;
    }
    if (s->query && !s->selected && s->used) {
        char *heading = section_key(s->text, s->used);
        if (!heading) return -1;
        if (strstr(heading, s->query)) {
            s->start = s->line;
            s->selected = s->level;
        }
        free(heading);
    }
    s->level = 0;
    return 0;
}

static int span(MD_SPANTYPE type, void *detail, void *user)
{
    Section *s = user;
    (void)detail;
    if (s->notes && (type == MD_SPAN_A || type == MD_SPAN_IMG)) s->nested--;
    return 0;
}

/* MD4C already unescaped backslashes. Only decode marked references, so
   a literal escaped ampersand cannot become a second round of markup. */
static int destination(Section *s, const MD_ATTRIBUTE *attr, size_t offset, ReaderKind kind)
{
    char *buf = NULL;
    size_t used = 0, capacity = 0;
    if (attr->size &&
        (attr->substr_types[0] != MD_TEXT_NORMAL || attr->substr_offsets[1] != attr->size)) {
        for (size_t i = 0; attr->substr_offsets[i] < attr->size; i++) {
            MD_OFFSET start = attr->substr_offsets[i];
            MD_SIZE n = attr->substr_offsets[i + 1] - start;
            const char *part = attr->text + start;
            char bytes[8];
            unsigned count = 0;
            if (attr->substr_types[i] == MD_TEXT_ENTITY)
                count = decode_entity(part, n, bytes);
            else if (attr->substr_types[i] == MD_TEXT_NULLCHAR)
                count = scalar(bytes, 0);
            if (count) {
                part = bytes;
                n = count;
            }
            if (n > SIZE_MAX - used || xie_grow((void **)&buf, &capacity, used + n, 1)) {
                free(buf);
                return -1;
            }
            memcpy(buf + used, part, n);
            used += n;
        }
    }
    const char *text = buf ? buf : attr->text;
    size_t length = buf ? used : attr->size;
    /* Browser draft retention compares local paths to imported filenames.
       Wiki embeds and raw HTML are collected separately as literal names. */
    if (s->image && length && memchr(text, '%', length) && !memchr(text, ':', length)) {
        if (length == SIZE_MAX) {
            free(buf);
            return -1;
        }
        char *name = malloc(length + 1);
        if (!name) {
            free(buf);
            return -1;
        }
        memcpy(name, text, length);
        name[length] = 0;
        free(buf);
        if (reader_image_decode(name)) {
            free(name);
            return 0;
        }
        buf = name;
        text = name;
        length = strlen(name);
    }
    int rc = s->image ? s->image(text, length, s->context)
                      : s->visit(kind, s->base + offset, 0, text, length, s->context);
    free(buf);
    return rc ? -1 : 0;
}

static int link_span(MD_SPANTYPE type, void *detail, void *user)
{
    Section *s = user;
    if (s->notes && (type == MD_SPAN_A || type == MD_SPAN_IMG)) s->nested++;
    if (s->image) {
        if (type == MD_SPAN_IMG) {
            MD_SPAN_IMG_DETAIL *img = detail;
            return destination(s, &img->src, 0, READER_LINK);
        }
        return 0;
    }
    if (type == MD_SPAN_A) {
        MD_SPAN_A_DETAIL *a = detail;
        return destination(s, &a->href, a->source_offset, READER_LINK);
    }
    if (type == MD_SPAN_WIKILINK) {
        MD_SPAN_WIKILINK_DETAIL *a = detail;
        return destination(s, &a->target, a->source_offset, READER_WIKI);
    }
    return 0;
}

static size_t bom(const char *src, size_t len)
{
    return len >= 3 && !memcmp(src, "\xef\xbb\xbf", 3) ? 3 : 0;
}

static int visit_markdown(const char *src, size_t len, ReaderVisit visit, void *context,
                          unsigned flags, ReaderWrite image, Notes *notes)
{
    if (len >= UINT_MAX || (!visit && !image)) return -1;
    size_t skip = bom(src, len);
    skip += metadata(src + skip, len - skip);
    Section s = {.src = src + skip,
                 .visit = visit,
                 .context = context,
                 .base = skip,
                 .image = image,
                 .notes = notes,
                 .end = len - skip};
    MD_PARSER parser = {.flags = flags,
                        .enter_block = enter,
                        .leave_block = leave,
                        .enter_span = link_span,
                        .leave_span = span,
                        .text = collect};
    int rc = md_parse(s.src, (MD_SIZE)(len - skip), &parser, &s);
    free(s.text);
    return rc;
}

int reader_visit(const char *src, size_t len, ReaderVisit visit, void *context)
{
    return visit_markdown(src, len, visit, context, READER_DIALECT | MD_FLAG_WIKILINKS, NULL, NULL);
}

int reader_images(const char *src, size_t len, ReaderWrite visit, void *context)
{
    return visit_markdown(src, len, NULL, context, READER_DIALECT | MD_FLAG_WIKILINKS, visit, NULL);
}

int reader_section(const char *src, size_t len, const char *query, size_t *start, size_t *end)
{
    /* MD4C uses unsigned byte offsets, including the end sentinel. */
    if (len >= UINT_MAX || !*query) return -1;
    size_t skip = bom(src, len);
    skip += metadata(src + skip, len - skip);
    Section s = {.src = src + skip, .query = section_key(query, strlen(query)), .end = len - skip};
    if (!s.query) return -1;
    MD_PARSER parser = {.flags = READER_DIALECT,
                        .enter_block = enter,
                        .leave_block = leave,
                        .enter_span = span,
                        .leave_span = span,
                        .text = collect};
    int rc = md_parse(s.src, (MD_SIZE)s.end, &parser, &s);
    free(s.text);
    free(s.query);
    /* Only the intentional stop at a following heading shortens end. */
    if (rc < 0 && s.end == len - skip) return -1;
    if (!s.selected) return 1;
    *start = skip + s.start;
    *end = skip + s.end;
    return 0;
}

typedef struct {
    ReaderWrite write;
    void *context;
    int failed;
    ReaderBody body;
    ReaderOutline outline;
    size_t heading;
    char *fragment;
    Notes notes;
} Output;

static int build_outline(ReaderOutline *out, const char *src, size_t len, ReaderVisit links,
                         void *context, unsigned flags, Notes *notes);

static int render_note(const char *token, void *context)
{
    Output *out = context;
    Notes *n = &out->notes;
    if (n->cursor >= n->count || n->items[n->cursor].token != token) return 0;
    size_t target = n->items[n->cursor++].target;
    if (!target || out->failed) return 0;
    /* Colons cannot occur in generated heading IDs. */
    char tag[96];
    int len = snprintf(tag, sizeof tag, "<a id=\"note:%zu\" href=\"#note:%zu\">",
                       (size_t)(token - n->src) + 1, target);
    if (len < 0 || (size_t)len >= sizeof tag || out->write(tag, (size_t)len, out->context))
        out->failed = 1;
    return 1;
}

static const char *render_anchor(const char *fragment, MD_SIZE size, void *context)
{
    Output *out = context;
    if (!fragment) {
        if (out->heading >= out->outline.count) {
            out->failed = 1;
            return NULL;
        }
        return out->outline.items[out->heading++].id;
    }
    char *next = realloc(out->fragment, (size_t)size + 1);
    if (!next) {
        out->failed = 1;
        return NULL;
    }
    out->fragment = next;
    memcpy(next, fragment, size);
    next[size] = 0;
    if (reader_decode(next)) return NULL;
    reader_slug(next);
    return *next ? next : NULL;
}

static int render_body(const char *lang, int display, const char *src, MD_SIZE len, void *context)
{
    Output *out = context;
    if (out->failed) return -1;
    return out->body(lang, display, src, len, out->context);
}

static void emit(const char *data, MD_SIZE len, void *user)
{
    Output *out = user;
    if (!out->failed && out->write(data, len, out->context)) out->failed = 1;
}

static void emit_metadata(Output *out, const char *src, size_t len)
{
    const char *label = *src == '-' ? "YAML" : "TOML";
    static const char open[] = "<section class=\"frontmatter\"><strong>";
    static const char close[] = "</code></pre></section>\n";
    emit(open, sizeof(open) - 1, out);
    emit(label, 4, out);
    static const char code[] = "</strong><pre><code>";
    emit(code, sizeof(code) - 1, out);
    if (out->body && !out->failed) {
        int rc = render_body(label, 1, src, (MD_SIZE)len, out);
        if (rc < 0) out->failed = 1;
        if (rc) {
            emit(close, sizeof(close) - 1, out);
            return;
        }
    }
    size_t start = 0;
    for (size_t i = 0; i < len; i++) {
        const char *entity = src[i] == '<'   ? "&lt;"
                             : src[i] == '>' ? "&gt;"
                             : src[i] == '&' ? "&amp;"
                                             : NULL;
        if (!entity) continue;
        emit(src + start, (MD_SIZE)(i - start), out);
        emit(entity, (MD_SIZE)strlen(entity), out);
        start = i + 1;
    }
    emit(src + start, (MD_SIZE)(len - start), out);
    emit(close, sizeof(close) - 1, out);
}

int reader_html(const char *src, size_t len, ReaderWrite write, void *context)
{
    return reader_render(src, len, write, context, NULL, NULL);
}

int reader_render(const char *src, size_t len, ReaderWrite write, void *context, const char *css,
                  ReaderBody body)
{
    static const char head[] =
        "<!doctype html>\n<html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>Markdown</title><style>"
        "html{color-scheme:light dark}body{max-width:76ch;margin:3em auto;padding:0 5%;"
        "font:18px/1.75 system-ui,sans-serif;overflow-wrap:anywhere}"
        "pre,table{display:block;overflow:auto}pre,code{background:#8882;border-radius:4px}"
        "pre{padding:1em}pre code{background:none}table{border-collapse:collapse}"
        "th,td{border:1px solid #8886;padding:.3em .75em}img{max-width:100%}"
        "blockquote{margin-left:0;border-left:4px solid #8887;padding-left:1em}";
    static const char start[] = "</style></head><body>\n";
    static const char tail[] = "</body></html>\n";
    if (len >= UINT_MAX || write(head, sizeof(head) - 1, context)) return -1;
    if ((css && write(css, strlen(css), context)) || write(start, sizeof(start) - 1, context))
        return -1;
    Output out = {.write = write, .context = context, .body = body};
    size_t skip = bom(src, len);
    size_t meta = metadata(src + skip, len - skip);
    if (meta) emit_metadata(&out, src + skip, meta);
    skip += meta;
    unsigned flags = READER_DIALECT | MD_FLAG_NOHTML | MD_FLAG_NOTETOKENS;
    if (body) flags |= MD_FLAG_LATEXMATHSPANS | MD_FLAG_HIGHLIGHT;
    /* Use identical block rules in both passes. In particular, raw HTML
       samples must not shift the IDs of subsequent headings. */
    out.notes.src = src + skip;
    if (build_outline(&out.outline, src, len, NULL, NULL, flags, &out.notes)) {
        free(out.notes.items);
        return -1;
    }
    pair_notes(&out.notes);
    int failed = md_html_body(src + skip, (MD_SIZE)(len - skip), emit, &out, flags, 0,
                              body ? render_body : NULL, render_anchor, render_note);
    free(out.notes.items);
    free(out.fragment);
    failed |= out.failed || out.heading != out.outline.count;
    reader_outline_free(&out.outline);
    if (failed) return -1;
    return write(tail, sizeof(tail) - 1, context) ? -1 : 0;
}

void reader_slug(char *text)
{
    char *out = text;
    for (unsigned char *p = (unsigned char *)text; *p; p++) {
        unsigned char c = *p;
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c == ' ' || c == '\t') c = '-';
        if (c >= 128 || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')
            *out++ = (char)c;
    }
    *out = 0;
}

static int hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

char *reader_split_target(char *url, int wiki)
{
    char *fragment = strchr(url, '#');
    if (fragment) *fragment++ = 0;
    if (!wiki) {
        char *query = strchr(url, '?');
        if (query) *query = 0;
    }
    return fragment;
}

int reader_image_decode(char *text)
{
    char *out = text, *part = text;
    int encoded = 0;
    for (const char *p = text;; p++) {
        if (!*p || *p == '/' || *p == '\\') {
            if (encoded && out - part == 2 && !memcmp(part, "..", 2)) return -1;
            *out++ = *p;
            if (!*p) break;
            part = out;
            encoded = 0;
        } else if (*p == '%' && hex(p[1]) >= 0 && hex(p[2]) >= 0) {
            int byte = hex(p[1]) * 16 + hex(p[2]);
            if (byte < 32 || byte == 127 || byte == '/' || byte == '\\' || byte == ':') return -1;
            *out++ = (char)byte;
            encoded = 1;
            p += 2;
        } else
            *out++ = *p;
    }
    return 0;
}

int reader_decode(char *s)
{
    char *out = s;
    while (*s) {
        if (*s == '%' && hex(s[1]) >= 0 && hex(s[2]) >= 0) {
            int byte = hex(s[1]) * 16 + hex(s[2]);
            if (!byte) return -1;
            *out++ = (char)byte;
            s += 3;
        } else {
            *out++ = *s++;
        }
    }
    *out = 0;
    return 0;
}

typedef struct {
    const char *id;
    size_t suffix;
} HeadingSlot;

typedef struct {
    ReaderOutline result;
    HeadingSlot *slots;
    size_t size;
    const char *src;
    size_t pos, line;
    ReaderVisit links;
    void *context;
} OutlineBuilder;

static HeadingSlot *heading_slot(OutlineBuilder *b, const char *id)
{
    uint32_t hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)id; *p; p++)
        hash = (hash ^ *p) * 16777619u;
    size_t i = hash & (b->size - 1);
    while (b->slots[i].id && strcmp(b->slots[i].id, id)) i = (i + 1) & (b->size - 1);
    return &b->slots[i];
}

/* Reserve generated IDs as well, so a later literal "title-1" cannot alias
 * the second occurrence of "title". Keep the next suffix across resizes. */
static int reserve_heading(OutlineBuilder *b, char *id)
{
    if (b->result.count >= b->size / 2) {
        size_t size = b->size ? b->size * 2 : 32;
        if (size <= b->size || size > SIZE_MAX / sizeof(HeadingSlot)) return -1;
        HeadingSlot *next = calloc(size, sizeof(HeadingSlot));
        if (!next) return -1;
        HeadingSlot *old = b->slots;
        size_t previous = b->size;
        b->size = size;
        b->slots = next;
        for (size_t i = 0; i < previous; i++)
            if (old[i].id) *heading_slot(b, old[i].id) = old[i];
        free(old);
    }
    HeadingSlot *slot = heading_slot(b, id);
    if (slot->id) {
        HeadingSlot *base = slot;
        size_t n = strlen(id);
        do {
            snprintf(id + n, 25, "-%zu", base->suffix++);
            slot = heading_slot(b, id);
        } while (slot->id);
    }
    *slot = (HeadingSlot){id, 1};
    return 0;
}

static int collect_heading(ReaderKind kind, size_t offset, unsigned level, const char *text,
                           size_t len, void *context)
{
    OutlineBuilder *b = context;
    if (kind != READER_HEADING)
        return b->links ? b->links(kind, offset, level, text, len, b->context) : 0;
    ReaderOutline *o = &b->result;
    if (len > SIZE_MAX - 25 ||
        xie_grow((void **)&o->items, &o->capacity, o->count + 1, sizeof(ReaderHeading)))
        return -1;
    char *title = malloc(len + 1), *id = malloc(len + 25);
    if (!title || !id) {
        free(title);
        free(id);
        return -1;
    }
    memcpy(title, text, len);
    title[len] = 0;
    memcpy(id, title, len + 1);
    reader_slug(id);
    if (reserve_heading(b, id)) {
        free(id);
        free(title);
        return -1;
    }
    while (b->pos < offset) {
        char ch = b->src[b->pos++];
        if (ch == '\n' || (ch == '\r' && b->src[b->pos] != '\n')) b->line++;
    }
    o->items[o->count++] = (ReaderHeading){title, id, offset, b->line, level};
    return 0;
}

void reader_outline_free(ReaderOutline *o)
{
    for (size_t i = 0; i < o->count; i++) {
        free(o->items[i].title);
        free(o->items[i].id);
    }
    free(o->items);
    *o = (ReaderOutline){0};
}

int reader_outline(ReaderOutline *out, const char *src, size_t len)
{
    return reader_index(out, src, len, NULL, NULL);
}

static int build_outline(ReaderOutline *out, const char *src, size_t len, ReaderVisit links,
                         void *context, unsigned flags, Notes *notes)
{
    OutlineBuilder b = {.src = src, .line = 1, .links = links, .context = context};
    int failed = visit_markdown(src, len, collect_heading, &b, flags, NULL, notes);
    free(b.slots);
    if (failed) {
        reader_outline_free(&b.result);
        return -1;
    }
    reader_outline_free(out);
    *out = b.result;
    return 0;
}

int reader_index(ReaderOutline *out, const char *src, size_t len, ReaderVisit links, void *context)
{
    return build_outline(out, src, len, links, context, READER_DIALECT | MD_FLAG_WIKILINKS, NULL);
}

typedef struct {
    ReaderOutline outline;
    ReaderResolve resolve;
    ReaderVisit broken;
    void *context;
} LinkCheck;

static int check_target(ReaderKind kind, size_t offset, unsigned level, const char *text,
                        size_t len, void *context)
{
    LinkCheck *check = context;
    if (kind == READER_HEADING || !len) return 0;
    char *target = reader_target(text, len);
    if (!target) return -1;
    int bad = 0;
    if (target[0] == '#' && target[1]) {
        char *id = target + 1;
        bad = 1;
        if (!reader_decode(id)) {
            reader_slug(id);
            for (size_t i = 0; i < check->outline.count; i++) {
                if (!strcmp(check->outline.items[i].id, id)) {
                    bad = 0;
                    break;
                }
            }
        }
    } else if (*target && strcmp(target, "#") && check->resolve) {
        bad = check->resolve(target, kind == READER_WIKI, check->context);
    }
    free(target);
    if (bad < 0) return -1;
    return bad ? check->broken(kind, offset, level, text, len, check->context) : 0;
}

int reader_check_links(const char *src, size_t len, ReaderResolve resolve, ReaderVisit broken,
                       void *context)
{
    LinkCheck check = {.resolve = resolve, .broken = broken, .context = context};
    if (!broken) return -1;
    int rc = reader_index(&check.outline, src, len, NULL, NULL);
    if (!rc) rc = reader_visit(src, len, check_target, &check);
    reader_outline_free(&check.outline);
    return rc;
}
