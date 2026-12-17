#pragma once
#include <stddef.h>
#include <string.h>

/* An unclosed delimiter is ordinary Markdown. Keep the original byte range
 * so the two readers agree on where headings can begin. */
static inline size_t metadata(const char *src, size_t len)
{
    if (len < 7 || (memcmp(src, "---", 3) && memcmp(src, "+++", 3))) return 0;
    size_t pos = 0;
    while (pos < len) {
        size_t begin = pos;
        while (pos < len && src[pos] != '\n' && src[pos] != '\r') pos++;
        size_t end = pos;
        while (end > begin && (src[end - 1] == ' ' || src[end - 1] == '\t')) end--;
        if (pos < len && src[pos] == '\r') pos++;
        if (pos < len && src[pos] == '\n') pos++;
        if (end - begin == 3 && !memcmp(src + begin, src, 3)) {
            if (begin) return pos;
        } else if (!begin) {
            return 0;
        }
    }
    return 0;
}
