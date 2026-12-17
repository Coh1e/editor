#include "formula.h"
#ifdef XIE_TUI
#include "platform/config.h"
#include "platform/notes.h"
#elif defined(__EMSCRIPTEN__)
#include <stdio.h>
#else
#include <SDL3/SDL.h>
#endif
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_STROKER_H
#include <ratex.h>
#include "cjson/cJSON.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    FT_Library lib;
    FT_Face faces[24];
#ifdef XIE_TUI
    unsigned char *bytes[24];
#endif
    char fonts[24][64];
    unsigned count;
    int width, height, em;
    unsigned char *rgba;
    unsigned color[4];
} Canvas;

static cJSON *field(const cJSON *obj, const char *name)
{
    return cJSON_GetObjectItemCaseSensitive(obj, name);
}

static double number(const cJSON *obj, const char *name)
{
    double v = cJSON_GetNumberValue(field(obj, name));
    return isfinite(v) ? fmin(2000000., fmax(-2000000., v)) : 0;
}

static int px(Canvas *c, const cJSON *item, const char *name)
{
    return (int)lround(c->em * number(item, name));
}

static void put(Canvas *c, int x, int y, unsigned coverage)
{
    if (x < 0 || y < 0 || x >= c->width || y >= c->height || !coverage) return;
    unsigned char *p = c->rgba + 4 * (y * c->width + x);
    unsigned a = c->color[3] * coverage / 255;
    unsigned b = p[3] * (255 - a) / 255;
    if (!a) return;
    for (int i = 0; i < 3; i++) p[i] = (unsigned char)((a * c->color[i] + b * p[i]) / (a + b));
    p[3] = (unsigned char)(a + b);
}

static FT_Face face(Canvas *c, const char *name)
{
    if (!name || strlen(name) >= 64 ||
        strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-") !=
            strlen(name))
        return NULL;
    for (unsigned i = 0; i < c->count; i++)
        if (!strcmp(c->fonts[i], name)) return c->faces[i];
    if (c->count == sizeof c->faces / sizeof *c->faces) return NULL;
#ifdef XIE_TUI
    char *root = tui_math_directory();
    if (!root) return NULL;
    char leaf[80];
    snprintf(leaf, sizeof leaf, "KaTeX_%s.ttf", name);
    char *path = note_join(root, strlen(root), leaf);
    free(root);
    NoteStamp stamp;
    if (!path || !note_stamp(path, &stamp) || !stamp.size || stamp.size > 4 * 1024 * 1024) {
        free(path);
        return NULL;
    }
    size_t n = (size_t)stamp.size;
    unsigned char *bytes = malloc(n);
    FILE *io = bytes ? note_open(path) : NULL;
    free(path);
    int ok = io && fread(bytes, 1, n, io) == n;
    if (io) fclose(io);
    FT_Face font;
    if (!ok || FT_New_Memory_Face(c->lib, bytes, (FT_Long)n, 0, &font)) {
        free(bytes);
        return NULL;
    }
    c->bytes[c->count] = bytes;
#elif defined(__EMSCRIPTEN__)
    char path[96];
    snprintf(path, sizeof path, "/mathfonts/KaTeX_%s.ttf", name);
    FT_Face font;
    if (FT_New_Face(c->lib, path, 0, &font)) return NULL;
#else
    const char *root = SDL_GetBasePath();
    char *path = NULL;
    if (!root || SDL_asprintf(&path, "%smathfonts/KaTeX_%s.ttf", root, name) < 0) return NULL;
    FT_Face font;
    FT_Error error = FT_New_Face(c->lib, path, 0, &font);
    SDL_free(path);
    if (error) return NULL;
#endif
    strcpy(c->fonts[c->count], name);
    c->faces[c->count++] = font;
    return font;
}

static bool glyph(Canvas *c, cJSON *item, int x, int y)
{
    FT_Face f = face(c, cJSON_GetStringValue(field(item, "font")));
    double size = number(item, "scale") * c->em;
    if (!f || size <= 0 || size > 512 ||
        FT_Set_Char_Size(f, 0, (FT_F26Dot6)lround(64 * size), 72, 72))
        return false;
    int code = (int)number(item, "char_code");
    FT_UInt index = FT_Get_Char_Index(f, (FT_ULong)code);
    if (!index || FT_Load_Glyph(f, index, FT_LOAD_RENDER | FT_LOAD_NO_HINTING)) return false;
    FT_GlyphSlot g = f->glyph;
    FT_Bitmap *b = &g->bitmap;
    if (b->pixel_mode != FT_PIXEL_MODE_GRAY) return false;
    for (int row = 0; row < (int)b->rows; row++)
        for (int col = 0; col < (int)b->width; col++)
            put(c, x + g->bitmap_left + col, y - g->bitmap_top + row,
                b->buffer[row * b->pitch + col]);
    return true;
}

static void span(int y, int n, const FT_Span *spans, void *ctx)
{
    Canvas *c = ctx;
    for (int i = 0; i < n; i++)
        for (int k = 0; k < spans[i].len; k++)
            put(c, spans[i].x + k, c->height - 1 - y, spans[i].coverage);
}

static bool point(Canvas *c, FT_Outline *o, int x, int y, double a, double b, char tag)
{
    double u = x + c->em * a, v = c->height - y - c->em * b;
    if (fabs(u) > 32000 || fabs(v) > 32000) return false;
    o->points[o->n_points] = (FT_Vector){lround(64 * u), lround(64 * v)};
    o->tags[o->n_points++] = tag;
    return true;
}

/* RaTeX strokes use a 1.5 px pen at DPR 1. FreeType takes the radius in
   26.6 units. Flush each subpath separately to preserve open ends. */
static bool stroke(Canvas *c, FT_Outline *o, FT_Raster_Params *params, bool closed)
{
    if (o->n_points < 2) return false;
    o->contours[0] = o->n_points - 1;
    o->n_contours = 1;
    FT_Stroker pen;
    if (FT_Outline_Check(o) || FT_Stroker_New(c->lib, &pen)) return false;
    FT_Stroker_Set(pen, 48, FT_STROKER_LINECAP_BUTT, FT_STROKER_LINEJOIN_MITER_FIXED, 4L << 16);
    FT_UInt points, contours;
    FT_Outline border;
    bool ok = false;
    if (!FT_Stroker_ParseOutline(pen, o, !closed) &&
        !FT_Stroker_GetCounts(pen, &points, &contours) && points && contours && points <= 32767 &&
        contours <= 32767 && !FT_Outline_New(c->lib, points, contours, &border)) {
        border.n_points = border.n_contours = 0;
        FT_Stroker_Export(pen, &border);
        ok = !FT_Outline_Check(&border) && !FT_Outline_Render(c->lib, &border, params);
        FT_Outline_Done(c->lib, &border);
    }
    FT_Stroker_Done(pen);
    o->n_points = o->n_contours = 0;
    return ok;
}

static bool path(Canvas *c, cJSON *item, int x, int y)
{
    cJSON *commands = field(item, "commands");
    int n = cJSON_GetArraySize(commands);
    if (!cJSON_IsBool(field(item, "fill")) || n <= 0 || n > 10000) return false;
    bool fill = cJSON_IsTrue(field(item, "fill")), stroked = false;
    FT_Outline o;
    if (FT_Outline_New(c->lib, 3 * n, n, &o)) return false;
    o.n_points = o.n_contours = 0;
    FT_Raster_Params params = {0};
    params.flags = FT_RASTER_FLAG_AA | FT_RASTER_FLAG_DIRECT | FT_RASTER_FLAG_CLIP;
    params.gray_spans = span;
    params.user = c;
    params.clip_box = (FT_BBox){0, 0, c->width, c->height};
    bool ok = false;
    cJSON *cmd;
    cJSON_ArrayForEach(cmd, commands)
    {
        const char *type = cJSON_GetStringValue(field(cmd, "type"));
        if (!type) goto done;
        if (!fill && o.n_points && (!strcmp(type, "MoveTo") || !strcmp(type, "Close"))) {
            if (!stroke(c, &o, &params, !strcmp(type, "Close"))) goto done;
            stroked = true;
        }
        if (!strcmp(type, "Close")) continue;
        if (!strcmp(type, "MoveTo")) {
            if (o.n_points) o.contours[o.n_contours++] = o.n_points - 1;
        } else if (!strcmp(type, "QuadTo") || !strcmp(type, "CubicTo")) {
            bool cubic = type[0] == 'C';
            if (!point(c, &o, x, y, number(cmd, "x1"), number(cmd, "y1"),
                       cubic ? FT_CURVE_TAG_CUBIC : FT_CURVE_TAG_CONIC))
                goto done;
            if (cubic &&
                !point(c, &o, x, y, number(cmd, "x2"), number(cmd, "y2"), FT_CURVE_TAG_CUBIC))
                goto done;
        } else if (strcmp(type, "LineTo"))
            goto done;
        if (!point(c, &o, x, y, number(cmd, "x"), number(cmd, "y"), FT_CURVE_TAG_ON)) goto done;
    }
    if (!fill) {
        ok = o.n_points ? stroke(c, &o, &params, false) : stroked;
    } else if (o.n_points) {
        o.contours[o.n_contours++] = o.n_points - 1;
        ok = !FT_Outline_Check(&o) && !FT_Outline_Render(c->lib, &o, &params);
    }
done:
    FT_Outline_Done(c->lib, &o);
    return ok;
}

static bool draw(Canvas *c, cJSON *item)
{
    const char *type = cJSON_GetStringValue(field(item, "type"));
    if (!type) return false;
    int x = px(c, item, "x") + 5, y = px(c, item, "y") + 5;
    const char *channels[] = {"r", "g", "b", "a"};
    for (int i = 0; i < 4; i++) {
        double v = number(field(item, "color"), channels[i]);
        c->color[i] = (unsigned)lround(255 * fmin(1., fmax(0., v)));
    }
    if (!strcmp(type, "GlyphPath")) return glyph(c, item, x, y);
    if (!strcmp(type, "Path")) return path(c, item, x, y);
    bool line = !strcmp(type, "Line");
    if (!line && strcmp(type, "Rect")) return false;
    int w = px(c, item, "width"), h = px(c, item, line ? "thickness" : "height");
    if (line) {
        if (h < 1) h = 1;
        y -= h / 2;
    }
    bool dashed = cJSON_IsTrue(field(item, "dashed"));
    for (int j = y > 0 ? y : 0; j < y + h && j < c->height; j++)
        for (int i = x > 0 ? x : 0; i < x + w && i < c->width; i++)
            if (!dashed || (i - x) % 8 < 5) put(c, i, j, 255);
    return true;
}

void *formula_pixels(const char *latex, bool display, int *width, int *height)
{
    RatexOptions opts = {sizeof opts, display, NULL};
    RatexResult list = ratex_parse_and_layout(latex, &opts);
    if (list.error_code || !list.data) return NULL;
    cJSON *root = cJSON_Parse(list.data);
    ratex_free_display_list(list.data);
    Canvas c = {.em = display ? 30 : 21};
    c.width = px(&c, root, "width") + 10;
    c.height = px(&c, root, "height") + px(&c, root, "depth") + 10;
    cJSON *items = field(root, "items"), *it;
    if (c.width > 10 && c.height > 10 && c.width <= 8192 && c.height <= 2048 &&
        cJSON_GetArraySize(items) > 0 && !FT_Init_FreeType(&c.lib)) {
        c.rgba = calloc((size_t)c.width * c.height, 4);
        if (c.rgba) {
            cJSON_ArrayForEach(it, items)
            {
                if (!draw(&c, it)) {
                    free(c.rgba);
                    c.rgba = NULL;
                    break;
                }
            }
        }
        for (unsigned i = 0; i < c.count; i++) {
            FT_Done_Face(c.faces[i]);
#ifdef XIE_TUI
            free(c.bytes[i]);
#endif
        }
        FT_Done_FreeType(c.lib);
    }
    cJSON_Delete(root);
    *width = c.width;
    *height = c.height;
    return c.rgba;
}
