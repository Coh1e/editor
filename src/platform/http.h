#pragma once

#include <stddef.h>

enum { HTTP_BATCH = 10, HTTP_IMAGE_LIMIT = 8 * 1024 * 1024 };
#ifndef __EMSCRIPTEN__
/* Blocking worker operation. Caller owns the returned binary data. */
unsigned char *http_image(const char *url, size_t *length);
int http_latest_release(char tag[64]);
#endif
typedef struct {
    const char *url;
    unsigned status;
    unsigned error;
} HeadRequest;

/* Return -1 if the transport itself is unavailable. Each request gets its own result. */
int http_heads(HeadRequest *requests, size_t count, unsigned seconds);
