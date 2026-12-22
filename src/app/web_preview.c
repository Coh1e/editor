#include "formula.h"
#include <emscripten.h>
#include <merman.h>
#include <stdlib.h>
#include <string.h>

static MermanNativeSlice slice(const void *data, size_t n)
{
    return (MermanNativeSlice){MERMAN_NATIVE_STRUCT_SIZE(MermanNativeSlice), data, n};
}

EMSCRIPTEN_KEEPALIVE char *diagram_svg(const char *src, unsigned len)
{
    MermanNativeApi api = {.struct_size = sizeof api};
    MermanNativeApiRequest request = {.struct_size = sizeof request};
    request.expected_abi_version = MERMAN_NATIVE_ABI_VERSION;
    const char *digest = MERMAN_NATIVE_ABI_MINIMUM_PREFIX_LAYOUT_DIGEST;
    request.expected_minimum_prefix_layout_digest = slice(digest, strlen(digest));
    if (merman_get_native_api(&request, &api)) return NULL;
    MermanNativeEngineConfig config = {.struct_size = sizeof config};
    config.options_json = slice(NULL, 0);
    MermanNativeEngineToken engine = 0;
    MermanNativeResult result = MERMAN_NATIVE_RESULT_INIT;
    int ok = !api.engine_new(&config, &engine, &result);
    api.result_free(&result);
    if (!ok) return NULL;
    MermanNativeOperationRequest op = {.struct_size = sizeof op};
    op.operation = MERMAN_NATIVE_OPERATION_SVG;
    op.source = slice(src, len);
    op.uri = op.options_json = slice(NULL, 0);
    result = (MermanNativeResult)MERMAN_NATIVE_RESULT_INIT;
    char *copy = NULL;
    if (!api.execute_collect(engine, &op, &result) && result.data.len &&
        result.data.len <= 16777216) {
        copy = malloc(result.data.len + 1);
        if (copy) {
            memcpy(copy, result.data.data, result.data.len);
            copy[result.data.len] = 0;
        }
    }
    api.result_free(&result);
    api.engine_try_close(engine);
    return copy;
}

EMSCRIPTEN_KEEPALIVE void *math_rgba(const char *src, int display, int *size)
{
    return formula_pixels(src, display, size, size + 1);
}
