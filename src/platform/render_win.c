/* Both sides use the same pinned C headers. Increment the entry point suffix
   when the loader contract or the ABI of a dependency changes. */
#include <merman.h>
#include "app/formula.h"
#include <stdlib.h>

typedef struct {
    MermanNativeStatus (*discover)(const MermanNativeApiRequest *, MermanNativeApi *);
    void *(*pixels)(const char *, bool, int *, int *);
    void (*release)(void *);
} RenderApi;

#ifdef XIE_RENDER_MODULE
__declspec(dllexport) const void *xie_render_api_v1(void)
{
    static const RenderApi api = {merman_get_native_api, formula_pixels, free};
    return &api;
}
#else
#include "module_win.h"

static const RenderApi *preview(void)
{
    static AppModule module = {INIT_ONCE_STATIC_INIT, L"xie-render-1.dll", "xie_render_api_v1",
                               NULL};
    return module_api(&module);
}

MermanNativeStatus merman_get_native_api(const MermanNativeApiRequest *request,
                                         MermanNativeApi *out)
{
    const RenderApi *r = preview();
    return r ? r->discover(request, out) : MERMAN_NATIVE_STATUS_INTERNAL_ERROR;
}

void *formula_pixels(const char *latex, bool display, int *width, int *height)
{
    const RenderApi *r = preview();
    void *pixels = r ? r->pixels(latex, display, width, height) : NULL;
    if (!pixels) return NULL;
    size_t bytes = (size_t)*width * *height * 4;
    void *copy = malloc(bytes);
    if (copy) memcpy(copy, pixels, bytes);
    r->release(pixels);
    return copy;
}
#endif
