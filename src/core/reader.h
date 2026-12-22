#pragma once

#include <stddef.h>

typedef int (*ReaderWrite)(const char *data, size_t length, void *context);

typedef enum { READER_HEADING, READER_LINK, READER_WIKI } ReaderKind;
/* Text and targets are borrowed for the duration of the callback.
   Any nonzero visitor result stops reader_visit or reader_images with an error. */
typedef int (*ReaderVisit)(ReaderKind kind, size_t offset, unsigned level, const char *text,
                           size_t len, void *context);
int reader_visit(const char *src, size_t len, ReaderVisit visit, void *context);
/* Visit Markdown, embedded Wiki and supported HTML image destinations. */
int reader_images(const char *src, size_t len, ReaderWrite visit, void *context);

/* Return 0 on success, 1 for no match and -1 on failure. Offsets refer to the original input. */
int reader_section(const char *src, size_t len, const char *query, size_t *start, size_t *end);
int reader_html(const char *src, size_t len, ReaderWrite write, void *context);
/* Only trusted application code supplies CSS and rendered HTML. Language is
   NULL for math. Return 1 if handled, 0 for escaped source, -1 on failure. */
typedef int (*ReaderBody)(const char *language, int display, const char *src, size_t len,
                          void *context);
int reader_render(const char *src, size_t len, ReaderWrite write, void *context, const char *css,
                  ReaderBody body);
void reader_slug(char *text);
/* Decode a raw inline destination once, before fragment and percent handling.
   The caller owns the result, with room to append ".md". */
char *reader_target(const char *src, size_t len);
/* Split a local target in place before percent-decoding. Returns the raw
   fragment or NULL. A literal '?' belongs to the name in Wiki links. */
char *reader_split_target(char *url, int wiki);
int reader_decode(char *text);
/* Decode a local Markdown image path, rejecting encoded separators and NUL. */
int reader_image_decode(char *text);

typedef struct {
    char *title, *id;
    size_t offset, line;
    unsigned level;
} ReaderHeading;

typedef struct {
    ReaderHeading *items;
    size_t count, capacity;
} ReaderOutline;

int reader_outline(ReaderOutline *out, const char *src, size_t len);
/* Build the same IDs while visiting non-heading links in source order. */
int reader_index(ReaderOutline *out, const char *src, size_t len, ReaderVisit links, void *context);
void reader_outline_free(ReaderOutline *out);

/* Local anchors are checked in memory. The host may resolve other targets
   within its own permissions. Return 0 for valid, 1 for broken, -1 on error.
   A NULL resolver skips non-local targets. No I/O is performed by the core. */
typedef int (*ReaderResolve)(const char *target, int wiki, void *context);
int reader_check_links(const char *src, size_t len, ReaderResolve resolve, ReaderVisit broken,
                       void *context);
