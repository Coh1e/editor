#pragma once
#include <stddef.h>
#include <string.h>

/* Only literal, quoted attribute values. Never resolve a URI, run an
   event handler or interpret CSS. Unknown attributes keep the tag visible. */
static inline int html_equal(const char *s, size_t n, const char *lower)
{
    if (strlen(lower) != n) return 0;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != lower[i]) return 0;
    }
    return 1;
}

static inline int html_space(char c)
{
    return c == ' ' || c == '\t';
}

static inline size_t html_image(const char *s, size_t n, size_t *start, size_t *end)
{
    if (n < 6 || *s != '<' || !html_equal(s + 1, 3, "img") || !html_space(s[4])) return 0;
    size_t i = 4;
    int found = 0;
    while (i < n) {
        while (i < n && html_space(s[i])) i++;
        if (i < n && s[i] == '/') {
            i++;
            if (i >= n || s[i] != '>') return 0;
        }
        if (i >= n) break;
        if (s[i] == '>') return found ? i + 1 : 0;
        size_t attr = i;
        while (i < n && !html_space(s[i]) && s[i] != '=') i++;
        int src = html_equal(s + attr, i - attr, "src");
        if (!src && !html_equal(s + attr, i - attr, "alt") &&
            !html_equal(s + attr, i - attr, "title"))
            return 0;
        while (i < n && html_space(s[i])) i++;
        if (i >= n || s[i++] != '=') return 0;
        while (i < n && html_space(s[i])) i++;
        if (i >= n || (s[i] != '"' && s[i] != '\'')) return 0;
        char quote = s[i++];
        size_t value = i;
        while (i < n && s[i] != quote) i++;
        if (i >= n) return 0;
        if (src) {
            if (found || value == i) return 0;
            *start = value;
            *end = i;
            found = 1;
        }
        i++;
        if (i < n && !html_space(s[i]) && s[i] != '/' && s[i] != '>') return 0;
    }
    return 0;
}
