#include "chart.h"
#include "core/math_text.h"
#include "app/picture.h"
#include "platform/http.h"
#ifdef XIE_RATEX
#include "app/formula.h"
#endif
#include "app/pixels.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef XIE_TUI_MERMAN
#include <merman.h>
#include "platform/fonts.h"
static MermanNativeSlice slice(const void *data, size_t length)
{
    return (MermanNativeSlice){MERMAN_NATIVE_STRUCT_SIZE(MermanNativeSlice), data, length};
}

static void thumbnail(Chart *item, const unsigned char *rgba, int w, int h);

typedef struct DiagramEngine {
    MermanNativeEngineToken token;
    MermanNativeApi api;
} DiagramEngine;

/* Accessed only by the single rendering worker and after join at shutdown.
   Keep the font engine across diagrams, never a pointer into the document. */
static unsigned char *read_font(const char *path, MermanNativeSlice *face)
{
    NoteStamp stamp;
    if (!path || !*path || !note_stamp(path, &stamp) || !stamp.size ||
        stamp.size > 64 * 1024 * 1024)
        return NULL;
    size_t n = (size_t)stamp.size;
    unsigned char *bytes = malloc(n);
    FILE *io = bytes ? note_open(path) : NULL;
    int ok = io && fread(bytes, 1, n, io) == n;
    if (io) fclose(io);
    if (!ok) {
        free(bytes);
        return NULL;
    }
    *face = slice(bytes, n);
    return bytes;
}

static int open_font(DiagramEngine *e, const char *path, const char *symbols)
{
    MermanNativeSlice faces[2];
    unsigned char *primary = read_font(path, &faces[0]);
    if (!primary) return 0;
    unsigned char *extra = symbols && strcmp(path, symbols) ? read_font(symbols, &faces[1]) : NULL;
    MermanNativeFontEngineConfig config = {0};
    config.struct_size = sizeof config;
    config.options_json = slice(NULL, 0);
    config.fonts = faces;
    /* An invalid optional font must not disable a working primary. */
    int ok = 0;
    for (int count = extra ? 2 : 1; count && !ok; count--) {
        config.font_count = count;
        MermanNativeResult result = MERMAN_NATIVE_RESULT_INIT;
        ok = !e->api.engine_new_with_fonts(&config, &e->token, &result);
        e->api.result_free(&result);
    }
    free(extra);
    free(primary);
    return ok;
}

static int render_png(Charts *charts, Chart *item, const MermanNativeApi *api)
{
    if (!api->engine_new_with_fonts) return 0;
    if (!charts->engine) {
        DiagramEngine *e = charts->engine = calloc(1, sizeof *e);
        if (!e) return 0;
        e->api = *api;
        const char *symbols = getenv("XIE_SYMBOL_FONT");
        if (!symbols) {
#ifdef _WIN32
            symbols = "C:/Windows/Fonts/seguisym.ttf";
#elif defined(__APPLE__)
            symbols = darwin_symbols();
#else
            symbols = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
#endif
        }
        if (!open_font(e, getenv("XIE_FONT"), symbols)) {
            SystemFonts fonts = system_fonts();
            for (size_t i = 0; i < sizeof fonts.paths / sizeof *fonts.paths; i++)
                if (open_font(e, fonts.paths[i], symbols)) break;
        }
    }
    if (!charts->engine->token) return 0;
    MermanNativeOperationRequest op = {0};
    op.struct_size = sizeof op;
    op.operation = MERMAN_NATIVE_OPERATION_PNG;
    op.source = slice(item->source, item->length);
    op.uri = op.options_json = slice(NULL, 0);
    MermanNativeResult result = MERMAN_NATIVE_RESULT_INIT;
    if (!api->execute_collect(charts->engine->token, &op, &result) && result.data.len &&
        result.data.len <= 32 * 1024 * 1024) {
        int w, h;
        unsigned char *rgba = picture_decode(result.data.data, (int)result.data.len, &w, &h);
        if (rgba) thumbnail(item, rgba, w, h);
        stbi_image_free(rgba);
        /* Merman's default palette assumes a light canvas. Composite the
           cached thumbnail once, before Sixel quantization or transmission
           to a terminal whose actual background we cannot predict. */
        if (item->pixels) {
            for (int i = 0; i < item->width * item->height; i++) {
                unsigned char *pixel = item->pixels + 4 * i;
                unsigned alpha = pixel[3];
                for (int j = 0; j < 3; j++) pixel[j] = 255 - ((255 - pixel[j]) * alpha + 127) / 255;
                pixel[3] = 255;
            }
        }
    }
    api->result_free(&result);
    return item->pixels != NULL;
}

static void render(void *context)
{
    Charts *charts = context;
    Chart *chart = charts->active;
    MermanNativeApi api = {0};
    MermanNativeApiRequest request = {0};
    api.struct_size = sizeof api;
    request.struct_size = sizeof request;
    request.expected_abi_version = MERMAN_NATIVE_ABI_VERSION;
    const char *digest = MERMAN_NATIVE_ABI_MINIMUM_PREFIX_LAYOUT_DIGEST;
    request.expected_minimum_prefix_layout_digest = slice(digest, strlen(digest));
    if (merman_get_native_api(&request, &api)) return;
    if (chart->mermaid_mode != MERMAID_TEXT && chart->prefer_png && render_png(charts, chart, &api))
        return;
    if (chart->mermaid_mode == MERMAID_IMAGE) return;
    MermanNativeEngineConfig config = {0};
    config.struct_size = sizeof config;
    config.options_json = slice(NULL, 0);
    MermanNativeEngineToken engine = 0;
    MermanNativeResult result = MERMAN_NATIVE_RESULT_INIT;
    int ok = !api.engine_new(&config, &engine, &result);
    api.result_free(&result);
    if (!ok) return;
    MermanNativeOperationRequest op = {0};
    op.struct_size = sizeof op;
    op.operation = MERMAN_NATIVE_OPERATION_ASCII;
    op.source = slice(chart->source, chart->length);
    char options[96] = {0};
    if (chart->mermaid_layout == LAYOUT_COMPACT)
        strcpy(options, "{\"ascii\":{\"layoutProfile\":\"compact\"}}");
    else if (chart->layout_width > 0)
        snprintf(options, sizeof options,
                 "{\"ascii\":{\"layoutProfile\":\"auto\",\"maxWidth\":%d,\"overflow\":\"allow\"}}",
                 chart->layout_width);
    op.uri = slice(NULL, 0);
    op.options_json = slice(options, strlen(options));
    result = (MermanNativeResult)MERMAN_NATIVE_RESULT_INIT;
    MermanNativeStatus status = api.execute_collect(engine, &op, &result);
    /* Automatic width selection is only supported by some diagram families. */
    if (status == MERMAN_NATIVE_STATUS_INVALID_ARGUMENT && options[0]) {
        api.result_free(&result);
        result = (MermanNativeResult)MERMAN_NATIVE_RESULT_INIT;
        op.options_json = slice(NULL, 0);
        status = api.execute_collect(engine, &op, &result);
        chart->fixed_width = 1;
    }
    if (!status && result.data.len <= 1024 * 1024) {
        const uint8_t *data = result.data.data;
        size_t n = result.data.len;
        while (n && data[n - 1] == '\n') n--;
        size_t rows = 1;
        for (size_t i = 0; i < n; i++) rows += data[i] == '\n';
        if (n && rows <= 8192) {
            chart->offset = malloc((rows + 1) * sizeof(size_t));
            chart->text = malloc(n + 1);
            if (chart->offset && chart->text) {
                memcpy(chart->text, data, n);
                chart->text[n] = 0;
                chart->offset[chart->rows++] = 0;
                for (size_t i = 0; i < n; i++)
                    if (data[i] == '\n') chart->offset[chart->rows++] = i + 1;
                chart->offset[rows] = n + 1;
            }
        }
    }
    api.result_free(&result);
    api.engine_try_close(engine);
    if (chart->mermaid_mode == MERMAID_AUTO && !chart->prefer_png &&
        status == MERMAN_NATIVE_STATUS_UNSUPPORTED_OPERATION)
        render_png(charts, chart, &api);
}
#endif

/* Keep at most 1 MiB of RGBA per cached image. Average premultiplied
   samples so fully transparent pixels cannot tint an adjacent edge. */
static void thumbnail(Chart *item, const unsigned char *rgba, int w, int h)
{
    /* A diagram just over the limit should not lose half its resolution. */
    int extent = w > h ? w : h;
    if (extent < 512) extent = 512;
    int width = (w * 512 + extent - 1) / extent, height = (h * 512 + extent - 1) / extent;
    unsigned char *pixels = malloc((size_t)width * height * 4);
    if (!pixels) return;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            unsigned sum[4] = {0}, count = 0;
            int bottom = (y + 1) * h / height, right = (x + 1) * w / width;
            for (int j = y * h / height; j < bottom; j++) {
                for (int i = x * w / width; i < right; i++) {
                    const unsigned char *s = rgba + 4 * (j * w + i);
                    for (int c = 0; c < 3; c++) sum[c] += s[c] * s[3];
                    sum[3] += s[3];
                    count++;
                }
            }
            unsigned char *d = pixels + 4 * (y * width + x);
            for (int c = 0; c < 3; c++) d[c] = sum[3] ? sum[c] / sum[3] : 0;
            d[3] = sum[3] / count;
        }
    }
    item->width = width;
    item->height = height;
    item->pixels = pixels;
    item->rows = (height + 1) / 2;
}

#ifdef XIE_RATEX
static void render_math(void *context)
{
    Chart *item = context;
    int w, h;
    unsigned char *rgba = formula_pixels(item->source, item->formula == 2, &w, &h);
    if (!rgba) return;
    /* RaTeX defaults to black ink. Keep it legible on dark terminals. */
    for (size_t i = 0; i < (size_t)w * h; i++) {
        unsigned char *s = rgba + 4 * i;
        for (int j = 0; j < 3; j++) s[j] = (s[j] * s[3] + 127) / 255 + 255 - s[3];
        s[3] = 255;
    }
    thumbnail(item, rgba, w, h);
    free(rgba);
}
#endif

static void load_image(void *context)
{
    Chart *item = context;
    if (item->image == 2) {
        size_t size;
        unsigned char *data = http_image(item->source, &size);
        if (data) {
            int w, h;
            unsigned char *rgba = picture_decode(data, (int)size, &w, &h);
            if (rgba) thumbnail(item, rgba, w, h);
            stbi_image_free(rgba);
            free(data);
        }
        return;
    }
    NoteStamp stamp;
    if (!note_stamp(item->source, &stamp) || !stamp.size || stamp.size > 32 * 1024 * 1024) return;
    size_t n = (size_t)stamp.size;
    unsigned char *bytes = malloc(n);
    FILE *io = bytes ? note_open(item->source) : NULL;
    if (io && fread(bytes, 1, n, io) == n) {
        int w, h;
        unsigned char *rgba = picture_decode(bytes, (int)n, &w, &h);
        if (rgba) thumbnail(item, rgba, w, h);
        stbi_image_free(rgba);
    }
    if (io) fclose(io);
    free(bytes);
}

static void discard(Chart *item)
{
    if (!item) return;
    free(item->pixels);
    free(item->source);
    free(item->text);
    free(item->offset);
    free(item);
}

void charts_free(Charts *c)
{
    if (c->thread) worker_join(c->thread);
    math_macros_free(c->macros);
#ifdef XIE_TUI_MERMAN
    if (c->engine) {
        if (c->engine->token) c->engine->api.engine_try_close(c->engine->token);
        free(c->engine);
    }
#endif
    for (size_t i = 0; i < sizeof c->cache / sizeof *c->cache; i++) discard(c->cache[i]);
    *c = (Charts){0};
}

static void schedule(Charts *c)
{
    /* A user request runs immediately after the in-flight job. Never
       interrupt the worker or turn a failed download into an auto-retry. */
    if (!c->thread) {
        for (size_t i = 0; i < sizeof c->cache / sizeof *c->cache; i++) {
            Chart *item = c->cache[i];
            if (!item || !item->needed || !item->manual || item->done) continue;
            c->thread = worker_start(load_image, item);
            if (c->thread) {
                c->active = item;
                break;
            }
            item->done = 1;
        }
    }
    for (size_t i = 0; i < sizeof c->cache / sizeof *c->cache; i++) {
        Chart *item = c->cache[i];
        if (!item || item == c->active) continue;
        if (!item->needed) {
            /* Completed diagrams are immutable and content-addressed. File
               images, formula requests and failures keep their old lifetime. */
            if (!item->image && !item->formula && item->done && item->rows) continue;
            discard(item);
            c->cache[i] = NULL;
        } else if (!item->done && !c->thread) {
            c->active = item;
            if (item->image) c->thread = worker_start(load_image, item);
#ifdef XIE_RATEX
            else if (item->formula)
                c->thread = worker_start(render_math, item);
#endif
#ifdef XIE_TUI_MERMAN
            else
                c->thread = worker_start(render, c);
#endif
            if (c->thread) continue;
            c->active = NULL;
            item->done = 1;
        }
    }
}

void charts_finish(Charts *c)
{
    if (!c->thread) return;
    worker_join(c->thread);
    c->thread = NULL;
    c->active->done = 1;
    c->dirty |= c->active->needed || c->waiting_for_slot;
    c->active = NULL;
    schedule(c);
}

static int matches_layout(const Chart *item, const Charts *c)
{
    if (item->mermaid_mode != c->mermaid_mode) return 0;
    /* Worker output is only readable after charts_finish joins the thread. */
    if (item->done && item->pixels) return 1;
    return item->mermaid_layout == c->mermaid_layout &&
           (item->layout_width == c->layout_width || (item->done && item->fixed_width));
}

static Chart *cached(Charts *c, const char *body, size_t n, int image, int formula, int add)
{
    Chart **slot = NULL, **oldest = NULL;
    for (size_t i = 0; i < sizeof c->cache / sizeof *c->cache; i++) {
        Chart *item = c->cache[i];
        if (!item && !slot) slot = &c->cache[i];
        /* The focus window can displace distant hits on overflow. */
        if (add && item && !item->needed && item != c->active &&
            (!oldest || item->last_used < (*oldest)->last_used))
            oldest = &c->cache[i];
        if (item && item->image == image && item->formula == formula &&
            (image || formula || matches_layout(item, c)) &&
            (image ? item->generation == c->generation : item->prefer_png == c->graphics) &&
            item->length == n && !memcmp(body, item->source, n))
            return item;
    }
    if (!add) return NULL;
    if (!slot) slot = oldest;
    if (!slot) {
        /* A worker from the previous view can temporarily occupy slot 32. */
        if (c->active && !c->active->needed)
            c->waiting_for_slot = 1;
        else
            c->overflow = 1;
        return NULL;
    }
    Chart *item = calloc(1, sizeof *item);
    if (!item) return NULL;
    item->source = malloc(n + 1);
    if (!item->source) {
        free(item);
        return NULL;
    }
    memcpy(item->source, body, n);
    item->source[n] = 0;
    item->length = n;
    item->image = image;
    item->formula = formula;
    item->prefer_png = c->graphics;
    item->mermaid_mode = c->mermaid_mode;
    item->mermaid_layout = c->mermaid_layout;
    item->layout_width = c->layout_width;
    if (!image) item->preview_height = formula ? c->math_height : c->mermaid_height;
    item->generation = c->generation;
    discard(*slot);
    return *slot = item;
}

#ifdef XIE_RATEX
static Chart *formula_item(Charts *c, const char *s, size_t n, int dollars, int add)
{
    if (!c->macros || !memchr(s, '\\', n)) return cached(c, s, n, 0, dollars, add);
    xie_buffer text = {0};
    Chart *item = math_expand(c->macros, s, n, &text)
                      ? cached(c, text.data, text.len, 0, dollars, add)
                      : NULL;
    xie_buf_free(&text);
    return item;
}

/* Use the math block range already established by math_blocks. Never
   consume another paragraph or a second inline expression as one formula. */
static Chart *formula_at(Charts *c, const View *v, const char *src, size_t first, size_t *last,
                         int add)
{
    const ViewLine *line = &v->lines[first];
    size_t start = line->start, end = line->end;
    while (start < end && (src[start] == ' ' || src[start] == '\t')) start++;
    if (start == end || src[start] != '$') return NULL;
    int dollars = start + 1 < end && src[start + 1] == '$' ? 2 : 1;
    if (c->math_mode == MATH_IMAGE && dollars != 2) return NULL;
    size_t body = start + dollars, tail = first;
    while (end > body && (src[end - 1] == ' ' || src[end - 1] == '\t')) end--;
    if (dollars == 1 && (end <= body + 1 || src[body] == ' ' || src[body] == '\t' ||
                         src[end - 2] == ' ' || src[end - 2] == '\t'))
        return NULL;
    if (dollars == 2 && (end < body + 2 || memcmp(src + end - 2, "$$", 2)) &&
        line->range_start == line->start && line->range_end > line->end) {
        while (tail + 1 < v->count && v->lines[tail + 1].range_start == line->start) tail++;
        end = v->lines[tail].end;
    }
    while (end > body && (src[end - 1] == ' ' || src[end - 1] == '\t')) end--;
    if (end <= body + dollars || memcmp(src + end - dollars, "$$", dollars)) return NULL;
    end -= dollars;
    if (end - body > 65536) return NULL;
    for (size_t i = body; i < end; i++) {
        if (src[i] == '\\')
            i++;
        else if (src[i] == '$')
            return NULL;
    }
    while (body < end && src[body] == '\n') body++;
    while (end > body && src[end - 1] == '\n') end--;
    if (end <= body || memchr(src + body, 0, end - body)) return NULL;
    *last = tail;
    return formula_item(c, src + body, end - body, dollars, add);
}

static Chart *inline_item(Charts *c, const ViewLine *line, const char *src, size_t i, int add)
{
    InlineMathSource span = line->rich.formulas[i];
    const char *text = src + line->base + span.source;
    int dollars = text[1] == '$' ? 2 : 1;
    if (span.bytes <= (size_t)(2 * dollars) || span.bytes > 65536) return NULL;
    return formula_item(c, text + dollars, span.bytes - 2 * dollars, dollars, add);
}

Chart *chart_inline(Charts *c, const ViewLine *line, const char *src, size_t i)
{
    return c->math_mode == MATH_AUTO ? inline_item(c, line, src, i, 0) : NULL;
}
#endif

/* Rendered text is a pure function of the exact fence body. Only the UI
   thread reads needed/done. Never inspect output before joining. */
static Chart *lookup(Charts *c, const View *v, const char *src, size_t first, size_t *last, int add)
{
    const ViewLine *line = &v->lines[first];
    if (line->hidden || line->marker == MARK_OPEN || line->marker == MARK_CLOSED) return NULL;
#ifdef XIE_RATEX
    if (c->graphics && c->math_mode != MATH_UNICODE && !line->expanded &&
        line->kind == XIE_BLOCK_PARAGRAPH && src[line->start] != '!' && src[line->start] != '<')
        return formula_at(c, v, src, first, last, add);
    const char *expression;
    size_t length;
    if (c->graphics && c->math_mode != MATH_UNICODE &&
        view_math_fence(v, src, first, last, &expression, &length))
        return formula_item(c, expression, length, 2, add);
#endif
    if (!line->expanded && line->kind == XIE_BLOCK_PARAGRAPH &&
        (src[line->start] == '!' || src[line->start] == '<')) {
        char *path = picture_path(c->file, src + line->start, line->end - line->start);
        if (!path) {
            char url[4097];
            if (!picture_remote(line, src, url)) return NULL;
            int manual = !strcmp(c->requested, url);
            Chart *remote = cached(c, url, strlen(url), 2, 0, add && (manual || c->auto_images));
            if (remote && manual) {
                remote->manual = 1;
                if (remote->done && !remote->pixels) remote->done = 0;
            }
            if (remote && !c->auto_images && !remote->manual && !remote->done &&
                remote != c->active)
                return NULL;
            return remote;
        }
        Chart *item = cached(c, path, strlen(path), 1, 0, add);
        free(path);
        return item;
    }
    const char *body;
    size_t n;
    if (c->mermaid_mode == MERMAID_IMAGE && !c->graphics) return NULL;
    if (!view_mermaid_fence(v, src, first, last, &body, &n)) return NULL;
    if (n > 1024 * 1024) return NULL;
    return cached(c, body, n, 0, 0, add);
}

Chart *chart_at(Charts *c, const View *v, const char *src, size_t first, size_t *last)
{
    return lookup(c, v, src, first, last, 0);
}

static size_t mark_line(Charts *c, const View *v, const char *src, size_t i, int add)
{
    size_t last = i;
    if (v->lines[i].hidden) return i;
    Chart *item = lookup(c, v, src, i, &last, add);
    if (item) {
        item->needed = 1;
        item->last_used = c->revision;
    }
#ifdef XIE_RATEX
    else if (c->graphics && c->math_mode == MATH_AUTO && last == i) {
        const ViewLine *l = &v->lines[i];
        size_t n = l->rich.nformulas;
        size_t first = i == c->focus ? c->expression : 0;
        for (size_t j = 0; j < n; j++) {
            Chart *part = inline_item(c, l, src, (first + j) % n, add);
            if (part) {
                part->needed = 1;
                part->last_used = c->revision;
            }
        }
    }
#endif
    return last;
}

static void mark_document(Charts *c, const View *v, const char *src, int prioritize)
{
    c->waiting_for_slot = c->overflow = 0;
    for (size_t i = 0; i < sizeof c->cache / sizeof *c->cache; i++)
        if (c->cache[i]) c->cache[i]->needed = 0;
    /* Enter applies to the current line. Admit it before marking cache
       hits, even if an obsolete worker still occupies the last slot. */
    if (c->requested[0] && v->count) mark_line(c, v, src, c->focus, 1);
    /* On overflow reserve slots from the caret outwards. Include the
       opener even when the caret is deep inside a long fenced block. */
    if (prioritize && v->count) {
        size_t focus = c->focus;
        while (focus && v->lines[focus].start > v->lines[focus].range_start &&
               v->lines[focus - 1].range_start == v->lines[focus].range_start)
            focus--;
        size_t right = mark_line(c, v, src, focus, 1);
        for (size_t d = 1; d <= c->radius; d++) {
            if (right + d < v->count) mark_line(c, v, src, right + d, 1);
            if (focus >= d) mark_line(c, v, src, focus - d, 1);
        }
    }
    /* Protect remaining hits before admitting any distant misses. */
    for (int add = 0; add <= 1; add++)
        for (size_t i = 0; i < v->count; i++) i = mark_line(c, v, src, i, add);
}

int charts_sync(Charts *c, const View *v, const char *src, size_t cursor, size_t height,
                int rebuild)
{
    int prioritize = c->overflow;
    if (!rebuild && !prioritize && !(c->dirty && c->waiting_for_slot)) return 0;
    size_t lo = 0, hi = v->count;
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (v->lines[mid].start <= cursor)
            lo = mid;
        else
            hi = mid;
    }
    size_t expression = 0;
#ifdef XIE_RATEX
    if (v->count && c->graphics && c->math_mode == MATH_AUTO) {
        const ViewLine *l = &v->lines[lo];
        size_t end = l->rich.nformulas;
        while (expression + 1 < end) {
            size_t mid = expression + (end - expression) / 2;
            if (l->base + l->rich.formulas[mid].source <= cursor)
                expression = mid;
            else
                end = mid;
        }
    }
#endif
    if (!rebuild && !(c->dirty && c->waiting_for_slot) && lo == c->focus &&
        expression == c->expression && height == c->radius)
        return 0;
    c->focus = lo;
    c->expression = expression;
    c->radius = height;
    c->revision++;
    mark_document(c, v, src, prioritize);
    if (!prioritize && c->overflow) mark_document(c, v, src, 1);
    schedule(c);
    c->requested[0] = 0;
    return 1;
}
