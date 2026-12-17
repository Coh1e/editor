#pragma once
#include <stddef.h>
#include <stdint.h>
#include "core/buffer.h"

enum {
    KEY_TEXT = 256,
    KEY_SIZE,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_UP,
    KEY_DOWN,
    KEY_HOME,
    KEY_END,
    KEY_PAGE_UP,
    KEY_PAGE_DOWN,
    KEY_DELETE,
    KEY_MODE,
    KEY_NUMBERS,
    KEY_VIM,
    KEY_NEXT,
    KEY_SAVE_AS,
    KEY_LINK,
    KEY_TAB_PREV,
    KEY_TAB_NEXT,
    KEY_BACK,
    KEY_FORWARD,
    KEY_READY,
    KEY_DISK,
    KEY_REFRESH,
    KEY_TREE,
    KEY_TREE_READY,
    KEY_MOUSE,
    KEY_HIGHLIGHT,
    KEY_CHART,
    KEY_DRAG,
    KEY_RELEASE,
    KEY_SCROLL,
    KEY_GRAPHICS,
    KEY_COMMAND,
    KEY_LINE_START,
    KEY_LINE_END
};
typedef struct {
    int code, shift, ctrl, x, y, wheel;
    char text[5];
    char *paste;
} Key;

#ifdef _WIN32
/* CF_UNICODETEXT in movable global memory. The encoder transfers ownership
   to its caller. The decoder borrows the handle. */
void *term_clip_encode(const char *text, size_t len);
char *term_clip_decode(void *memory);
#endif
int term_copy(const char *text, size_t len);
char *term_paste(void);
/* 1 redirected document, 0 normal keyboard, -1 input failure. */
int term_document(xie_buffer *bytes);
int term_start(void);
const char *term_multiplexer(void);
int term_probe_graphics(void);
void term_end(void);
int term_size(int *width, int *height, int *cw, int *ch);
int term_write(const char *data, size_t len);
/* Absolute term_ticks deadline, or zero to wait indefinitely. */
int term_read(Key *key, intptr_t event, intptr_t disk, intptr_t tree, intptr_t syntax,
              intptr_t chart, unsigned long long deadline);
unsigned long long term_ticks(void);
