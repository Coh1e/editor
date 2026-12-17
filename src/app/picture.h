#pragma once
#include "platform/notes.h"
#include "core/html.h"
#include "core/reader.h"
#include "core/view.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static inline bool picture_extension(const char *s, const char *lower)
{
    while (*s && *lower) {
        char c = *s++;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != *lower++) return false;
    }
    return !*s && !*lower;
}

static inline bool picture_supported(const char *name)
{
    const char *ext = strrchr(name, '.');
    return ext && (picture_extension(ext, ".png") || picture_extension(ext, ".jpg") ||
                   picture_extension(ext, ".jpeg") || picture_extension(ext, ".bmp"));
}

static inline bool picture_reference(const char *s, size_t n, char name[4097])
{
    if (n < 6 || n > 4096) return false;
    size_t start;
    bool markdown = false;
    if (*s == '<') {
        size_t end;
        if (html_image(s, n, &start, &end) != n) return false;
        n = end;
    } else if (*s != '!')
        return false;
    else if (!memcmp(s, "![[", 3) && !memcmp(s + n - 2, "]]", 2)) {
        start = 3;
        n -= 2;
        const char *pipe = memchr(s + start, '|', n - start);
        if (pipe) n = (size_t)(pipe - s);
    } else if (s[1] == '[' && s[n - 1] == ')') {
        markdown = true;
        const char *end = memchr(s + 2, ']', n - 2);
        if (!end || end[1] != '(') return false;
        start = (size_t)(end - s) + 2;
        n--;
        if (start < n && s[start] == '<' && s[n - 1] == '>') {
            start++;
            n--;
        }
    } else
        return false;
    if (start >= n || s[start] == '/' || s[start] == '\\') return false;
    if (memchr(s + start, 0, n - start)) return false;
    if (markdown && (memchr(s + start, '&', n - start) || memchr(s + start, '\\', n - start))) {
        char *target = reader_target(s + start, n - start);
        if (!target) return false;
        memcpy(name, target, strlen(target) + 1);
        free(target);
        if (!*name || *name == '/' || *name == '\\') return false;
    } else {
        memcpy(name, s + start, n - start);
        name[n - start] = 0;
    }
    return true;
}

static inline bool picture_remote(const ViewLine *line, const char *src, char url[4097])
{
    if (line->expanded || line->hidden || line->kind != XIE_BLOCK_PARAGRAPH ||
        !picture_reference(src + line->start, line->end - line->start, url))
        return false;
    size_t prefix = !strncmp(url, "https://", 8) ? 8 : !strncmp(url, "http://", 7) ? 7 : 0;
    if (!prefix || strpbrk(url, "\"\\")) return false;
    const char *host = url + prefix;
    size_t n = strcspn(host, "/?#");
    if (!n || memchr(host, '@', n)) return false;
    for (const unsigned char *p = (const unsigned char *)url; *p; p++)
        if (*p <= 32 || *p == 127) return false;
    return true;
}

static inline char *picture_path(const char *file, const char *s, size_t n)
{
    char name[4097];
    if (!picture_reference(s, n, name)) return NULL;
    if (strpbrk(name, ":?#")) return NULL;
    if (*s == '!' && s[n - 1] == ')' && strchr(name, '%') && reader_image_decode(name)) return NULL;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++)
        if (*p < 32 || *p == 127) return NULL;
    if (!picture_supported(name)) return NULL;
    size_t len = file ? strlen(file) : 0;
    while (len && file[len - 1] != '/' && file[len - 1] != '\\') len--;
    return note_join(file ? file : "", len, name);
}

#ifndef __EMSCRIPTEN__
/* Do not hand arbitrary document targets to a shell association. Recheck
   the resolved extension, regular file status and signature on activation. */
static inline int picture_launch(const char *target, int network, int (*launch)(const char *))
{
    if (network) return launch(target);
    char *path = note_absolute(target);
    if (!path) return 0;
#ifdef _WIN32
    char root[] = "C:/";
    root[0] = path[0];
    int local = strlen(path) >= 3 && path[1] == ':' && path[2] == '/';
#else
    const char *root = "/";
    int local = path[0] == '/';
#endif
    int ok = 0;
    if (local && picture_supported(path) && note_plain_file(root, path)) {
        FILE *in = note_open(path);
        if (in) {
            unsigned char sig[8];
            size_t n = fread(sig, 1, sizeof sig, in);
            fclose(in);
            const char *ext = strrchr(path, '.');
            if (n == sizeof sig &&
                (picture_extension(ext, ".png")   ? !memcmp(sig, "\x89PNG\r\n\x1a\n", 8)
                 : picture_extension(ext, ".bmp") ? !memcmp(sig, "BM", 2)
                                                  : !memcmp(sig, "\xff\xd8\xff", 3)))
                ok = launch(path);
        }
    }
    free(path);
    return ok;
}

static inline int picture_original(const ViewLine *line, const char *src, const char *file,
                                   int (*launch)(const char *))
{
    if (line->kind == XIE_BLOCK_CODE || line->hidden) return 0;
    char url[4097];
    ViewLine ref = *line;
    ref.expanded = 0;
    ref.kind = XIE_BLOCK_PARAGRAPH;
    if (picture_remote(&ref, src, url)) return picture_launch(url, 1, launch) ? 1 : -1;
    char *path = picture_path(file, src + line->start, line->end - line->start);
    if (!path) return 0;
    int ok = picture_launch(path, 0, launch);
    free(path);
    return ok ? 1 : -1;
}
#endif
