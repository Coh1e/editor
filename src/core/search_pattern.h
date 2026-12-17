#pragma once
#include <stdlib.h>
#include <string.h>

/* ASCII smart case keeps match lengths identical to UTF-8 query byte counts.
   The query is borrowed. Free fallback when the search ends. */
static inline unsigned search_lower(unsigned c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

typedef struct {
    const unsigned char *text;
    size_t *fallback, len;
    int sensitive;
} SearchPattern;

static inline size_t search_advance(const SearchPattern *q, size_t matched, unsigned char byte)
{
    unsigned c = q->sensitive ? byte : search_lower(byte);
    for (;;) {
        unsigned next = q->text[matched];
        if (c == (q->sensitive ? next : search_lower(next))) return matched + 1;
        if (!matched) return 0;
        matched = q->fallback[matched - 1];
    }
}

static inline int search_pattern_init(SearchPattern *q, const char *query)
{
    q->text = (const unsigned char *)query;
    q->len = strlen(query);
    q->sensitive = strpbrk(query, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") != NULL;
    q->fallback = calloc(q->len, sizeof *q->fallback);
    if (!q->fallback) return 0;
    for (size_t i = 1; i < q->len; i++)
        q->fallback[i] = search_advance(q, q->fallback[i - 1], q->text[i]);
    return 1;
}
