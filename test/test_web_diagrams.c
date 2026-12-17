#include "app/diagram.h"
#include "chart_samples.h"
#include <stdio.h>
#include <string.h>

static bool check_chart(Pictures *cache, SDL_Renderer *renderer, const char *body)
{
    char input[1024];
    int n = snprintf(input, sizeof input, "~~~mermaid\n%s\n~~~", body);
    Edit doc;
    if (n < 0 || (size_t)n >= sizeof input || edit_init(&doc, input, n)) return false;
    View view = {0};
    size_t last = 0;
    bool ok = false;
    if (!view_build(&view, &doc, VIEW_PREVIEW) && view.count >= 3) {
        Diagram *pic =
            diagram_get(cache, renderer, "/font.otf", "test.md", &view, doc.text.data, 0, &last);
        if (pic && pic->kind == MERMAID && pic->texture && last == view.count - 1 &&
            pic->texture->w > 0 && pic->texture->h > 0) {
            pic->width = 320;
            pic->height = 240;
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            SDL_RenderClear(renderer);
            for (int i = 0; i < 10; i++) diagram_draw(pic, renderer, 0, 0, 24, i);
            SDL_Surface *s = SDL_RenderReadPixels(renderer, NULL);
            if (s) {
                int bytes = SDL_BYTESPERPIXEL(s->format);
                for (int y = 0; y < s->h && !ok; y++) {
                    const unsigned char *p = (const unsigned char *)s->pixels + y * s->pitch;
                    for (int x = 1; x < s->w; x++)
                        if (memcmp(p, p + x * bytes, bytes)) {
                            ok = true;
                            break;
                        }
                }
                SDL_DestroySurface(s);
            }
        }
    }
    diagram_sweep(cache, false);
    view_free(&view);
    edit_free(&doc);
    return ok;
}

int main(void)
{
    Pictures cache = {.synchronous = true};
    SDL_Surface *frame = SDL_CreateSurface(320, 240, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer *renderer = frame ? SDL_CreateSoftwareRenderer(frame) : NULL;
    size_t ascii = SDL_arraysize(chart_ascii), count = ascii + SDL_arraysize(chart_raster);
    int failures = !renderer || count != 34;
    for (size_t i = 0; renderer && i < count; i++) {
        const char *body = i < ascii ? chart_ascii[i] : chart_raster[i - ascii];
        if (!check_chart(&cache, renderer, body)) {
            fprintf(stderr, "Failed diagram %zu: %s\n", i + 1, body);
            failures++;
        }
    }
    if (failures) fprintf(stderr, "SDL: %s\n", SDL_GetError());
    diagram_sweep(&cache, true);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(frame);
    return failures != 0;
}
