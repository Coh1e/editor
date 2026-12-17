#pragma once
#include <SDL3/SDL.h>
#include "core/view.h"

typedef enum { MERMAID, IMAGE_FILE, MATH_BLOCK, MATH_INLINE, IMAGE_REMOTE } PictureKind;

typedef struct Diagram {
    struct Diagram *next;
    SDL_Texture *texture;
    int width, height;
    size_t length;
    bool used, loaded, monochrome, manual;
    PictureKind kind;
    const char *font;
    void *pixels;
    int w, h;
    SDL_AtomicInt done;
    char source[];
} Diagram;

typedef struct {
    Diagram *head, *active;
    struct MathMacros *macros;
    SDL_Thread *worker;
    size_t pixels;
    bool synchronous, auto_images;
    enum { FORMULA_AUTO, FORMULA_BLOCKS, FORMULA_TEXT, FORMULA_MODES } formula_mode;
    char requested[4097];
#ifdef __EMSCRIPTEN__
    struct emscripten_fetch_t *fetch;
#endif
} Pictures;

Diagram *diagram_get(Pictures *cache, SDL_Renderer *renderer, const char *font, const char *file,
                     const View *view, const char *source, size_t first, size_t *last);
void diagram_sweep(Pictures *cache, bool all);
bool diagram_finish(Pictures *cache, SDL_Renderer *renderer, bool wait);
bool picture_name(const char *name);
Diagram *inline_formula(Pictures *cache, SDL_Renderer *renderer, const char *src, size_t n);
void diagram_draw(Diagram *item, SDL_Renderer *renderer, int x, int y, int step, size_t part);
