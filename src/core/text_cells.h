#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static inline int text_cells(const char *s, size_t *length, int col)
{
    const unsigned char *b = (const unsigned char *)s;
    unsigned c = *b;
    size_t n = c < 128 ? 1 : c < 224 ? 2 : c < 240 ? 3 : 4;
    for (size_t i = 1; i < n; i++) {
        if ((b[i] & 0xc0) != 0x80) {
            *length = 1;
            return -1;
        }
    }
    *length = n;
    if ((n > 1 && c < 0xc2) || c > 0xf4 || (c == 0xe0 && b[1] < 0xa0) ||
        (c == 0xed && b[1] >= 0xa0) || (c == 0xf0 && b[1] < 0x90) || (c == 0xf4 && b[1] >= 0x90))
        return -1;
    if (n > 1) {
        c &= n == 2 ? 31 : n == 3 ? 15 : 7;
        for (size_t i = 1; i < n; i++) c = (c << 6) | (b[i] & 63);
    }
    if (c == 9) return 4 - col % 4;
    if (c < 32 || (c >= 127 && c < 160)) return -1;
    if ((c >= 0x300 && c <= 0x36f) || (c >= 0x20d0 && c <= 0x20ff) || c == 0x200d ||
        (c >= 0xfe00 && c <= 0xfe0f))
        return 0;
    return (c >= 0x1100 && c <= 0x115f) || (c >= 0x2e80 && c <= 0xa4cf) ||
                   (c >= 0xac00 && c <= 0xd7a3) || (c >= 0xf900 && c <= 0xfaff) ||
                   (c >= 0xfe30 && c <= 0xfe6f) || (c >= 0xff01 && c <= 0xff60) ||
                   (c >= 0xffe0 && c <= 0xffe6) || (c >= 0x1f300 && c <= 0x1faff) ||
                   (c >= 0x20000 && c <= 0x3fffd)
               ? 2
               : 1;
}

static inline size_t text_fit(const char *s, size_t start, size_t end, int max, int *width)
{
    int col = 0;
    size_t n;
    while (start < end) {
        /* Bytes 0x20..0x7f each consume one cell (including escaped DEL).
           A high bit before or after subtracting 0x20 rejects the batch.
           memcpy permits unaligned source offsets. Keep scanning at the
           right margin for zero-width combining characters. */
        if (end - start >= 8 && max - col >= 8) {
            uint64_t word;
            memcpy(&word, s + start, sizeof word);
            if (!((word | (word - UINT64_C(0x2020202020202020))) & UINT64_C(0x8080808080808080))) {
                start += 8;
                col += 8;
                continue;
            }
        }
        if (s[start] == '\n') break;
        int w = abs(text_cells(s + start, &n, col));
        if (w > max - col) break;
        col += w;
        start += n;
    }
    *width = col;
    return start;
}
