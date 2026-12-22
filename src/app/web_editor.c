#include "md4c-html.h"
#include <emscripten.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *p;
    size_t len, cap;
    int failed;
} Output;

static void emit(const char *text, MD_SIZE n, void *ctx)
{
    Output *out = ctx;
    if (out->failed || !n) return;
    if (n > SIZE_MAX - 1 - out->len) {
        out->failed = 1;
        return;
    }
    size_t needed = out->len + n + 1;
    if (needed > out->cap) {
        size_t cap = needed > SIZE_MAX / 2 ? needed : needed * 2;
        char *next = realloc(out->p, cap);
        if (!next) {
            out->failed = 1;
            return;
        }
        out->p = next;
        out->cap = cap;
    }
    memcpy(out->p + out->len, text, n);
    out->len += n;
    out->p[out->len] = 0;
}

EMSCRIPTEN_KEEPALIVE char *render(const char *data, unsigned size)
{
    Output out = {0};
    emit("", 1, &out);
    out.len = 0;
    if (md_html(data, size, emit, &out,
                MD_DIALECT_GITHUB | MD_FLAG_NOHTML | MD_FLAG_HIGHLIGHT | MD_FLAG_WIKILINKS |
                    MD_FLAG_LATEXMATHSPANS,
                0) ||
        out.failed) {
        free(out.p);
        return NULL;
    }
    return out.p;
}
