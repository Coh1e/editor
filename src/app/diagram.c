#include "diagram.h"
#include "core/blocks.h"
#include "core/math_text.h"
#include "platform/notes.h"
#include "platform/fonts.h"
#include "formula.h"
#include <stdlib.h>
#include <limits.h>
#include <string.h>

#include "picture.h"
#include "platform/http.h"
#ifdef __EMSCRIPTEN__
#include <emscripten/fetch.h>
#endif
#include "pixels.h"

static void decode(Diagram *item, const unsigned char *data, int n)
{
    item->pixels = picture_decode(data, n, &item->w, &item->h);
}

#ifdef XIE_MERMAN
#include <merman.h>
static MermanNativeApi api;
static MermanNativeEngineToken engine;

static MermanNativeSlice slice(const void *p, size_t n)
{
    return (MermanNativeSlice){MERMAN_NATIVE_STRUCT_SIZE(MermanNativeSlice), p, n};
}

static bool init_engine(const char *font)
{
    const char *digest = MERMAN_NATIVE_ABI_MINIMUM_PREFIX_LAYOUT_DIGEST;
    MermanNativeApiRequest discovery = {0};
    discovery.struct_size = sizeof discovery;
    discovery.expected_abi_version = MERMAN_NATIVE_ABI_VERSION;
    discovery.expected_minimum_prefix_layout_digest = slice(digest, strlen(digest));
    api.struct_size = sizeof api;
    if (merman_get_native_api(&discovery, &api) || !api.engine_new_with_fonts) return false;
    size_t len;
    void *bytes = SDL_LoadFile(font, &len);
    if (!bytes) return false;
    const char *symbols = SDL_getenv("XIE_SYMBOL_FONT");
    if (!symbols) {
#if defined(__EMSCRIPTEN__)
        symbols = "/symbols.ttf";
#elif defined(_WIN32)
        symbols = "C:/Windows/Fonts/seguisym.ttf";
#elif defined(__APPLE__)
        symbols = darwin_symbols();
#else
        symbols = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
#endif
    }
    size_t extra_len = 0;
    void *extra = *symbols && strcmp(symbols, font) ? SDL_LoadFile(symbols, &extra_len) : NULL;
    MermanNativeSlice faces[] = {slice(bytes, len), slice(extra, extra_len)};
    MermanNativeFontEngineConfig config = {0};
    config.struct_size = sizeof config;
    config.options_json = slice(NULL, 0);
    config.fonts = faces;
    bool ok = false;
    /* A damaged optional font must not disable ordinary diagrams. */
    for (size_t count = extra ? 2 : 1; count && !ok; count--) {
        config.font_count = count;
        MermanNativeResult result = MERMAN_NATIVE_RESULT_INIT;
        ok = api.engine_new_with_fonts(&config, &engine, &result) == MERMAN_NATIVE_STATUS_OK;
        if (!ok) SDL_Log("Merman font initialization failed (%d)", result.status);
        api.result_free(&result);
    }
    SDL_free(extra);
    SDL_free(bytes);
    return ok;
}

static void render(Diagram *item)
{
    if (!engine && !init_engine(item->font)) return;
    MermanNativeOperationRequest req = {0};
    req.struct_size = sizeof req;
    req.operation = MERMAN_NATIVE_OPERATION_PNG;
    req.source = slice(item->source, item->length);
    req.uri = req.options_json = slice(NULL, 0);
    MermanNativeResult result = MERMAN_NATIVE_RESULT_INIT;
    if (!api.execute_collect(engine, &req, &result) && result.data.len <= INT_MAX) {
        decode(item, result.data.data, (int)result.data.len);
    }
    api.result_free(&result);
}
#endif

static int SDLCALL load_picture(void *context)
{
    Diagram *item = context;
#ifndef __EMSCRIPTEN__
    if (item->kind == IMAGE_REMOTE) {
        size_t n;
        unsigned char *data = http_image(item->source, &n);
        if (data) decode(item, data, (int)n);
        free(data);
    } else
#endif
        if (item->kind == IMAGE_FILE) {
        SDL_PathInfo info;
        if (SDL_GetPathInfo(item->source, &info) && info.type == SDL_PATHTYPE_FILE &&
            info.size > 0 && info.size <= 32 * 1024 * 1024) {
            size_t n = (size_t)info.size;
            unsigned char *data = SDL_malloc(n);
            FILE *in = data ? note_open(item->source) : NULL;
            if (in && fread(data, 1, n, in) == n) decode(item, data, (int)n);
            if (in) fclose(in);
            SDL_free(data);
        }
    }
#ifdef XIE_RATEX
    else if (item->kind == MATH_BLOCK || item->kind == MATH_INLINE)
        item->pixels = formula_pixels(item->source, item->kind == MATH_BLOCK, &item->w, &item->h);
#endif
#ifdef XIE_MERMAN
    else if (item->kind == MERMAID)
        render(item);
#endif
    SDL_SetAtomicInt(&item->done, 1);
    return 0;
}

static void upload(Pictures *cache, Diagram *item, SDL_Renderer *renderer)
{
    item->loaded = true;
    if (!item->pixels) return;
    /* Keep at most 128 MiB of RGBA textures for a single document. */
    size_t pixels = (size_t)item->w * item->h;
    if (item->kind == MATH_INLINE || item->kind == MATH_BLOCK) {
        unsigned char *rgba = item->pixels;
        item->monochrome = true;
        for (size_t i = 0; i < pixels * 4; i += 4) {
            if (rgba[i + 3] && (rgba[i] || rgba[i + 1] || rgba[i + 2])) {
                item->monochrome = false;
                break;
            }
        }
        if (item->monochrome)
            for (size_t i = 0; i < pixels * 4; i += 4) rgba[i] = rgba[i + 1] = rgba[i + 2] = 255;
    }
    SDL_Surface *s = NULL;
    if (cache->pixels + pixels <= 32 * 1024 * 1024)
        s = SDL_CreateSurfaceFrom(item->w, item->h, SDL_PIXELFORMAT_RGBA32, item->pixels,
                                  item->w * 4);
    if (s) {
        item->texture = SDL_CreateTextureFromSurface(renderer, s);
        if (item->texture) cache->pixels += pixels;
        SDL_DestroySurface(s);
    }
    stbi_image_free(item->pixels);
    item->pixels = NULL;
}

#ifdef __EMSCRIPTEN__
/* Close only in the frame loop. Closing an in-flight request can call onerror
   synchronously, so keep its owner alive until close returns. */
static void fetched(emscripten_fetch_t *fetch)
{
    Diagram *p = fetch->userData;
    SDL_SetAtomicInt(&p->done, 1);
}

static void progress(emscripten_fetch_t *fetch)
{
    if (fetch->totalBytes > HTTP_IMAGE_LIMIT || fetch->dataOffset > HTTP_IMAGE_LIMIT ||
        fetch->numBytes > HTTP_IMAGE_LIMIT)
        fetched(fetch);
}

static void fetch_image(Pictures *cache, Diagram *p)
{
    emscripten_fetch_attr_t attr;
    emscripten_fetch_attr_init(&attr);
    strcpy(attr.requestMethod, "GET");
    attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY | EMSCRIPTEN_FETCH_REPLACE;
    attr.timeoutMSecs = 10000;
    attr.userData = p;
    attr.onsuccess = attr.onerror = fetched;
    attr.onprogress = progress;
    cache->fetch = emscripten_fetch(&attr, p->source);
    if (!cache->fetch) SDL_SetAtomicInt(&p->done, 1);
}
#endif

static void launch(Pictures *cache)
{
    if (cache->active) return;
    for (Diagram *p = cache->head; p; p = p->next) {
        if (p->loaded) continue;
        cache->active = p;
#ifndef __EMSCRIPTEN__
        cache->worker = SDL_CreateThread(load_picture, "xie-image", p);
#else
        if (p->kind == IMAGE_REMOTE) fetch_image(cache, p);
#endif
        break;
    }
}

bool diagram_finish(Pictures *cache, SDL_Renderer *renderer, bool wait)
{
    Diagram *p = cache->active;
    if (!p) return false;
    if (cache->worker) {
        if (!wait && !SDL_GetAtomicInt(&p->done)) return false;
        SDL_WaitThread(cache->worker, NULL);
        cache->worker = NULL;
    } else if (p->kind == IMAGE_REMOTE) {
#ifdef __EMSCRIPTEN__
        if (!SDL_GetAtomicInt(&p->done)) return false;
        emscripten_fetch_t *fetch = cache->fetch;
        if (fetch) {
            if (fetch->readyState == 4 && fetch->status == 200 && fetch->data && fetch->numBytes &&
                fetch->numBytes <= HTTP_IMAGE_LIMIT)
                decode(p, (const unsigned char *)fetch->data, (int)fetch->numBytes);
            emscripten_fetch_close(fetch);
            cache->fetch = NULL;
        }
#endif
    } else
        load_picture(p);
    upload(cache, p, renderer);
    cache->active = NULL;
    return true;
}

static Diagram *request(Pictures *cache, SDL_Renderer *renderer, const char *font, const char *key,
                        size_t n, PictureKind kind)
{
    Diagram *item = cache->head;
    while (item && (item->kind != kind || n != item->length || memcmp(key, item->source, n)))
        item = item->next;
    if (kind == IMAGE_REMOTE) {
        bool manual = !strcmp(cache->requested, key);
        if (!manual && !cache->auto_images &&
            (!item || (!item->manual && !item->loaded && item != cache->active)))
            return NULL;
        if (manual && item && item->loaded && !item->texture) {
            item->loaded = false;
            SDL_SetAtomicInt(&item->done, 0);
        }
    }
    if (!item) {
        item = SDL_calloc(1, sizeof *item + n + 1);
        if (!item) return NULL;
        memcpy(item->source, key, n);
        item->length = n;
        item->kind = kind;
        item->font = font;
        item->next = cache->head;
        cache->head = item;
        if (cache->synchronous && kind != IMAGE_REMOTE) {
            load_picture(item);
            upload(cache, item, renderer);
        }
    }
    if (kind == IMAGE_REMOTE && !strcmp(cache->requested, key)) item->manual = true;
    item->used = true;
    return item;
}

static Diagram *request_formula(Pictures *cache, SDL_Renderer *renderer, const char *font,
                                const char *src, size_t n, PictureKind kind)
{
    if (!cache->macros) return request(cache, renderer, font, src, n, kind);
    xie_buffer expanded = {0};
    Diagram *item = NULL;
    if (math_expand(cache->macros, src, n, &expanded) && expanded.len)
        item = request(cache, renderer, font, expanded.data, expanded.len, kind);
    xie_buf_free(&expanded);
    return item;
}

Diagram *inline_formula(Pictures *cache, SDL_Renderer *renderer, const char *src, size_t n)
{
    return request_formula(cache, renderer, NULL, src, n, MATH_INLINE);
}

bool picture_name(const char *name)
{
    return picture_supported(name);
}

Diagram *diagram_get(Pictures *cache, SDL_Renderer *renderer, const char *font, const char *file,
                     const View *view, const char *source, size_t first, size_t *last)
{
    ViewLine *line = &view->lines[first];
    if (line->expanded) return NULL;
    if (line->kind != XIE_BLOCK_CODE) {
#ifdef XIE_RATEX
        const char *s = source + line->start;
        size_t n = line->end - line->start;
        if (cache->formula_mode != FORMULA_TEXT && line->kind == XIE_BLOCK_PARAGRAPH && n >= 2 &&
            s[0] == '$' && (cache->formula_mode == FORMULA_AUTO || s[1] == '$')) {
            size_t dollars = s[1] == '$' ? 2 : 1;
            if (n == 2 && dollars == 2) {
                for (size_t j = first + 1; j < view->count; j++) {
                    ViewLine *end = &view->lines[j];
                    if (end->hidden || end->marker == MARK_OPEN || end->marker == MARK_CLOSED ||
                        end->expanded || end->kind != XIE_BLOCK_PARAGRAPH ||
                        end->start - line->start > 65536)
                        break;
                    if (end->end - end->start == 2 && !memcmp(source + end->start, "$$", 2)) {
                        if (j == first + 1) break;
                        *last = j;
                        return request_formula(cache, renderer, font, s + 3,
                                               end->start - line->start - 4, MATH_BLOCK);
                    }
                }
            } else if (n > 2 * dollars && n <= 65536 && !memcmp(s, s + n - dollars, dollars) &&
                       !memchr(s + dollars, '$', n - 2 * dollars)) {
                return request_formula(cache, renderer, font, s + dollars, n - 2 * dollars,
                                       dollars == 2 ? MATH_BLOCK : MATH_INLINE);
            }
        }
#endif
        char *path = picture_path(file, source + line->start, line->end - line->start);
        if (!path) {
            char url[4097];
            if (!picture_remote(line, source, url)) return NULL;
            return request(cache, renderer, font, url, strlen(url), IMAGE_REMOTE);
        }
        Diagram *item = request(cache, renderer, font, path, strlen(path), IMAGE_FILE);
        free(path);
        *last = first;
        return item;
    }
#ifdef XIE_RATEX
    const char *expression;
    size_t length;
    if (cache->formula_mode != FORMULA_TEXT &&
        view_math_fence(view, source, first, last, &expression, &length))
        return request_formula(cache, renderer, font, expression, length, MATH_BLOCK);
#endif
#ifdef XIE_MERMAN
    const char *body;
    size_t n;
    if (!view_mermaid_fence(view, source, first, last, &body, &n)) return NULL;
    if (n > 1024 * 1024) return NULL;
    return request(cache, renderer, font, body, n, MERMAID);
#else
    return NULL;
#endif
}

void diagram_sweep(Pictures *cache, bool all)
{
    math_macros_free(cache->macros);
    cache->macros = NULL;
    cache->requested[0] = 0;
#ifdef __EMSCRIPTEN__
    if (all && cache->fetch) {
        emscripten_fetch_close(cache->fetch);
        cache->fetch = NULL;
    }
#endif
    if (all && cache->worker) SDL_WaitThread(cache->worker, NULL);
    Diagram **head = &cache->head;
    while (*head) {
        Diagram *item = *head;
        if (all || (!item->used && item != cache->active)) {
            *head = item->next;
            if (item->texture) {
                cache->pixels -= (size_t)item->w * item->h;
                SDL_DestroyTexture(item->texture);
            }
            if (item->pixels) stbi_image_free(item->pixels);
            SDL_free(item);
        } else {
            item->used = false;
            head = &item->next;
        }
    }
    if (!all) launch(cache);
#ifdef XIE_MERMAN
    if (all && engine) {
        api.engine_try_close(engine);
        engine = 0;
    }
#endif
}

void diagram_draw(Diagram *item, SDL_Renderer *renderer, int x, int y, int step, size_t part)
{
    int start = (int)part * step;
    int h = SDL_min(step, item->height - start);
    float scale = item->texture->h / (float)item->height;
    SDL_FRect src = {0, start * scale, (float)item->texture->w, h * scale};
    SDL_FRect dst = {(float)x, (float)y, (float)item->width, (float)h};
    SDL_RenderTexture(renderer, item->texture, &src, &dst);
}
