#include "export.h"
#include "core/html.h"
#include "core/reader.h"
#include "core/syntax.h"
#include <stdlib.h>
#include <string.h>
#ifdef XIE_MERMAN
#include <merman.h>
#endif
#include "core/math_text.h"
#ifdef XIE_RATEX
#include "formula.h"
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#endif

typedef struct {
    FILE *out;
    int text_render;
    MathMacros *macros;
} HtmlExport;

static int write_html(const char *s, size_t n, void *ctx)
{
    return fwrite(s, 1, n, ((HtmlExport *)ctx)->out) != n;
}

static void escape(FILE *out, const char *s, size_t n)
{
    size_t start = 0;
    for (size_t i = 0; i < n; i++) {
        const char *entity = s[i] == '&'   ? "&amp;"
                             : s[i] == '<' ? "&lt;"
                             : s[i] == '>' ? "&gt;"
                             : s[i] == '"' ? "&quot;"
                                           : NULL;
        if (!entity) continue;
        fwrite(s + start, 1, i - start, out);
        fputs(entity, out);
        start = i + 1;
    }
    fwrite(s + start, 1, n - start, out);
}

#if defined(XIE_MERMAN) || defined(XIE_RATEX)
static int image(FILE *out, const char *mime, const char *alt, size_t len,
                 const unsigned char *bytes, size_t n)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    fprintf(out, "<img class=\"render\" alt=\"");
    escape(out, alt, len);
    fprintf(out, "\" src=\"data:image/%s;base64,", mime);
    char buf[4096];
    size_t used = 0;
    while (n) {
        unsigned x = (unsigned)bytes[0] << 16;
        if (n > 1) x |= (unsigned)bytes[1] << 8;
        if (n > 2) x |= bytes[2];
        buf[used++] = digits[x >> 18];
        buf[used++] = digits[(x >> 12) & 63];
        buf[used++] = n > 1 ? digits[(x >> 6) & 63] : '=';
        buf[used++] = n > 2 ? digits[x & 63] : '=';
        if (used == sizeof buf || n <= 3) {
            if (fwrite(buf, 1, used, out) != used) return -1;
            used = 0;
        }
        if (n <= 3) break;
        n -= 3;
        bytes += 3;
    }
    return fputs("\">", out) < 0 || ferror(out) ? -1 : 1;
}
#endif

#ifdef XIE_MERMAN
static MermanNativeSlice slice(const void *data, size_t n)
{
    return (MermanNativeSlice){MERMAN_NATIVE_STRUCT_SIZE(MermanNativeSlice), data, n};
}

static int diagram(FILE *out, const char *src, size_t len, int text_render)
{
    MermanNativeApi api = {0};
    MermanNativeApiRequest request = {0};
    api.struct_size = sizeof api;
    request.struct_size = sizeof request;
    request.expected_abi_version = MERMAN_NATIVE_ABI_VERSION;
    const char *digest = MERMAN_NATIVE_ABI_MINIMUM_PREFIX_LAYOUT_DIGEST;
    request.expected_minimum_prefix_layout_digest = slice(digest, strlen(digest));
    if (merman_get_native_api(&request, &api)) return 0;
    MermanNativeEngineConfig config = {0};
    config.struct_size = sizeof config;
    config.options_json = slice(NULL, 0);
    MermanNativeEngineToken engine = 0;
    MermanNativeResult result = MERMAN_NATIVE_RESULT_INIT;
    int ok = !api.engine_new(&config, &engine, &result);
    api.result_free(&result);
    if (!ok) return 0;
    MermanNativeOperationRequest op = {0};
    op.struct_size = sizeof op;
    op.operation = text_render ? MERMAN_NATIVE_OPERATION_ASCII : MERMAN_NATIVE_OPERATION_SVG;
    op.source = slice(src, len);
    op.uri = op.options_json = slice(NULL, 0);
    result = (MermanNativeResult)MERMAN_NATIVE_RESULT_INIT;
    int rc = 0;
    if (!api.execute_collect(engine, &op, &result) && result.data.len &&
        result.data.len <= 16777216) {
        if (text_render) {
            escape(out, (const char *)result.data.data, result.data.len);
            rc = ferror(out) ? -1 : 1;
        } else
            rc = image(out, "svg+xml", src, len, result.data.data, result.data.len);
    }
    api.result_free(&result);
    api.engine_try_close(engine);
    return rc;
}
#endif

static int body(const char *lang, int display, const char *src, size_t len, void *ctx)
{
    HtmlExport *page = ctx;
    FILE *out = page->out;
    size_t n = lang ? strlen(lang) : 0;
#ifdef XIE_MERMAN
    if (lang && html_equal(lang, n, "mermaid")) return diagram(out, src, len, page->text_render);
#endif
    if (!lang || html_equal(lang, n, "math") || html_equal(lang, n, "latex") ||
        html_equal(lang, n, "tex")) {
        if (len <= 65536 && (!lang || !math_definitions_only(src, len))) {
            xie_buffer expanded = {0};
            const char *expr = src;
            size_t size = len;
            int rc = 0;
            if (page->macros) {
                if (math_expand(page->macros, src, len, &expanded)) {
                    expr = expanded.data;
                    size = expanded.len;
                } else
                    size = 0;
            }
            int unicode = page->text_render;
#ifndef XIE_RATEX
            unicode = 1;
#endif
            if (size && unicode) {
                InlineView value = {0};
                if (math_convert(expr, 0, size, &value) || math_grid_inline(expr, size, &value)) {
                    escape(out, value.text, value.len);
                    rc = ferror(out) ? -1 : 1;
                }
                inline_free(&value);
            }
#ifdef XIE_RATEX
            else if (size) {
                int w, h, bytes;
                unsigned char *pixels = formula_pixels(expr, display, &w, &h);
                if (pixels) {
                    unsigned char *png = stbi_write_png_to_mem(pixels, w * 4, w, h, 4, &bytes);
                    free(pixels);
                    if (png) {
                        rc = image(out, "png", src, len, png, (size_t)bytes);
                        free(png);
                    }
                }
            }
#endif
            xie_buf_free(&expanded);
            if (rc) return rc;
        }
        if (lang) return 0;
        const char *mark = display ? "$$" : "$";
        fputs(mark, out);
        escape(out, src, len);
        fputs(mark, out);
        return ferror(out) ? -1 : 1;
    }
#ifdef XIE_SYNTAX
    const SyntaxLanguage *language = syntax_language(lang, n);
    unsigned char *roles = language ? syntax_parse(language, src, len) : NULL;
    if (!roles) return 0;
    for (size_t i = 0; i < len;) {
        size_t j = i + 1;
        while (j < len && roles[j] == roles[i]) j++;
        if (roles[i]) fprintf(out, "<span class=\"s%u\">", (unsigned)roles[i]);
        escape(out, src + i, j - i);
        if (roles[i]) fputs("</span>", out);
        i = j;
    }
    free(roles);
    return ferror(out) ? -1 : 1;
#else
    return 0;
#endif
}

int export_html(const char *src, size_t len, FILE *out, const Palette *p, int text_render)
{
    char css[1024];
    int size = snprintf(css, sizeof css,
                        "body{background:#%06x;color:#%06x}a,.s1,.s8{color:#%06x}"
                        ".s2{color:#%06x}.s3{color:#%06x}.s4{color:#%06x}.s5{color:#%06x}"
                        ".s6{color:#%06x}.s7{color:#%06x}.s9{color:#%06x}"
                        ".render{vertical-align:middle;background:white;border-radius:3px}"
                        "x-equation[type=display]{display:block;text-align:center;margin:1em auto}"
                        "pre .render{display:block;margin:auto}",
                        p->paper, p->ink, p->accent, p->keyword, p->type, p->function, p->number,
                        p->string, p->property, p->comment);
    if (size < 0 || (size_t)size >= sizeof css) return -1;
    HtmlExport page = {.out = out, .text_render = text_render};
    /* CLI input is length-delimited, including when piped. Avoid constructing
       an editing view for documents without macro definitions. */
    for (size_t i = 0; len - i >= 11; i++) {
        if (src[i] != '\\' || memcmp(src + i, "\\newcommand", 11)) continue;
        Edit doc;
        View view = {0};
        int ok =
            !edit_init(&doc, src, len) && math_collect(&view, &doc, VIEW_PREVIEW, &page.macros);
        view_free(&view);
        edit_free(&doc);
        if (!ok) {
            math_macros_free(page.macros);
            return -1;
        }
        break;
    }
    int rc = reader_render(src, len, write_html, &page, css, body);
    math_macros_free(page.macros);
    return rc;
}
