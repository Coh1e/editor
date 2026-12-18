#include "core/reader.h"
#include "reader_cli.h"
#include "check_links.h"
#include "export.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#define ARG wchar_t
#define STR(s) L##s
#define equal(a, b) (wcscmp(a, STR(b)) == 0)
#define open_file(path, mode) _wfopen(path, STR(mode))
#else
#define ARG char
#define STR(s) s
#define equal(a, b) (strcmp(a, b) == 0)
#define open_file(path, mode) fopen(path, mode)
#endif

static int write_bytes(const char *data, size_t len, void *stream)
{
    return fwrite(data, 1, len, stream) != len;
}

static int run(FILE *in, FILE *out, const char *query, const Palette *theme, int text_render)
{
    size_t len = 0, cap = 8192;
    char *src = malloc(cap);
    int rc = 2;
    if (!src) return rc;
    for (;;) {
        len += fread(src + len, 1, cap - len, in);
        if (ferror(in)) goto done;
        if (feof(in)) break;
        if (cap == UINT_MAX) goto done;
        cap = cap > UINT_MAX / 2 ? UINT_MAX : cap * 2;
        char *next = realloc(src, cap);
        if (!next) goto done;
        src = next;
    }
    if (query) {
        size_t start, end;
        int found = reader_section(src, len, query, &start, &end);
        if (found == 1) rc = 1;
        if (!found && !write_bytes(src + start, end - start, out)) rc = 0;
    } else if (!export_html(src, len, out, theme, text_render)) {
        rc = 0;
    }
done:
    free(src);
    return rc;
}

void reader_help(FILE *stream, const char *program)
{
    fprintf(stream,
            "%s --check-links [DIR] [--check-external [--external-timeout-secs N]]\n"
            "%s --section NAME [FILE]\n"
            "%s --export-html [FILE] [--theme NAME] [--text-render] [--output NEW.html]\n",
            program, program, program);
}

int reader_cli(int argc, NotePath **argv, const char *program)
{
    const ARG *path = NULL, *dest = NULL;
    char *query = NULL;
    if (argc >= 2 && equal(argv[1], "--check-links")) {
        unsigned timeout = 10;
        int external = 0, custom = 0;
        for (int i = 2; i < argc; i++) {
            if (equal(argv[i], "--check-external")) {
                external = 1;
            } else if (equal(argv[i], "--external-timeout-secs") && i + 1 < argc) {
                custom = 1;
                timeout = 0;
                for (const ARG *p = argv[++i]; *p; p++) {
                    if (*p < '0' || *p > '9' || timeout > (UINT_MAX - 9) / 10) goto usage;
                    timeout = timeout * 10 + (unsigned)(*p - '0');
                }
                if (!timeout) goto usage;
            } else if (!path && argv[i][0] != '-') {
                path = argv[i];
            } else {
                goto usage;
            }
        }
        if (custom && !external) goto usage;
        return check_links(path ? path : STR("."), external ? timeout : 0);
    }
    int section = argc >= 2 && equal(argv[1], "--section");
    if (!section && (argc < 2 || !equal(argv[1], "--export-html"))) return -1;
    if (section && (argc < 3 || !argv[2][0])) goto usage;
    const Palette *theme = NULL;
    int text_render = 0;
    for (int i = section ? 3 : 2; i < argc; i++) {
        if (!section && equal(argv[i], "--theme") && !theme && i + 1 < argc) {
            const ARG *name = argv[++i];
            for (size_t k = 0; k < sizeof palettes / sizeof *palettes; k++) {
                const char *s = palettes[k].name;
                size_t j = 0;
                while (s[j] && s[j] == name[j]) j++;
                if (!s[j] && !name[j]) theme = &palettes[k];
            }
            if (!theme) goto usage;
            continue;
        }
        if (!section && equal(argv[i], "--text-render") && !text_render)
            text_render = 1;
        else if (!section && equal(argv[i], "--output") && !dest && i + 1 < argc)
            dest = argv[++i];
        else if (!path && !(argv[i][0] == '-' && argv[i][1]))
            path = argv[i];
        else
            goto usage;
    }
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    if (section) {
        int n = WideCharToMultiByte(CP_UTF8, 0, argv[2], -1, NULL, 0, NULL, NULL);
        if (n <= 1) goto usage;
        query = malloc((size_t)n);
        if (!query || !WideCharToMultiByte(CP_UTF8, 0, argv[2], -1, query, n, NULL, NULL)) {
            free(query);
            return 2;
        }
    }
#else
    if (section) query = argv[2];
#endif
    FILE *in = path && !equal(path, "-") ? open_file(path, "rb") : stdin;
    FILE *out = in && dest ? open_file(dest, "wbx") : stdout;
    int rc = in && out ? run(in, out, query, theme ? theme : palettes, text_render) : 2;
    if (in && in != stdin) fclose(in);
    if (out && (out == stdout ? fflush(out) : fclose(out))) rc = 2;
#ifdef _WIN32
    free(query);
#endif
    if (rc == 2) fputs("Cannot read or export document. Use a new output path.\n", stderr);
    return rc;
usage:
    reader_help(stderr, program);
    return 2;
}
