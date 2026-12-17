#include "session.h"

#include <stdlib.h>
#include <string.h>
#include "platform/notes.h"
#include "platform/atomic_file.h"

/* Little-endian integers, length-prefixed UTF-8 strings, no document content.
 * Limit allocations for damaged state files before reading variable fields. */
enum { MAX_TABS = 4096, MAX_PATH_BYTES = 131072, MAX_STATE_BYTES = 16777216 };
#ifdef XIE_TUI
static const char magic[] = "XIE-TUI-SESSION-1";
static bool valid_width(uint64_t width)
{
    return width <= 10000;
}
enum { MAX_TREE_WIDTH = 120 };
#else
static const char magic[] = "XIE-SESSION-1";
static bool valid_width(uint64_t width)
{
    return width >= 132 && width <= 600;
}
#endif

static bool write_number(FILE *io, uint64_t value)
{
    unsigned char bytes[8];
    for (int i = 0; i < 8; i++) bytes[i] = (unsigned char)(value >> (8 * i));
    return fwrite(bytes, 1, sizeof bytes, io) == sizeof bytes;
}

static bool read_number(FILE *io, uint64_t *value)
{
    unsigned char bytes[8];
    if (fread(bytes, 1, sizeof bytes, io) != sizeof bytes) return false;
    *value = 0;
    for (int i = 0; i < 8; i++) *value |= (uint64_t)bytes[i] << (8 * i);
    return true;
}

void session_free(Session *s)
{
    for (size_t i = 0; i < s->count; i++) free(s->tabs[i].path);
    free(s->tabs);
    *s = (Session){0};
}

char *session_file(const char *directory, const char *root)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    for (const unsigned char *p = (const unsigned char *)root; *p; p++)
        hash = (hash ^ *p) * UINT64_C(1099511628211);
    char name[64];
    snprintf(name, sizeof name, "session-%016llx.bin", (unsigned long long)hash);
    return note_join(directory, strlen(directory), name);
}

static bool write_string(FILE *io, const char *text)
{
    size_t n = strlen(text);
    return n && n <= MAX_PATH_BYTES && write_number(io, n) && fwrite(text, 1, n, io) == n;
}

static char *read_string(FILE *io)
{
    uint64_t n;
    if (!read_number(io, &n) || !n || n > MAX_PATH_BYTES) return NULL;
    char *out = malloc((size_t)n + 1);
    if (!out) return NULL;
    if (fread(out, 1, (size_t)n, io) != n || memchr(out, 0, (size_t)n)) {
        free(out);
        return NULL;
    }
    out[n] = 0;
    return out;
}

static bool valid_path(const char *name)
{
    if (!*name || strpbrk(name, ":\\") || !note_markdown(name)) return false;
    while (*name) {
        size_t n = strcspn(name, "/");
        if (!n || (n == 1 && *name == '.') || (n == 2 && !strncmp(name, "..", 2))) return false;
        name += n;
        if (*name) name++;
    }
    return true;
}

bool session_save(const char *file, const char *root, const Session *s)
{
    if (s->count > MAX_TABS || (s->count && s->current >= s->count) ||
        !valid_width((uint64_t)s->width))
        return false;
    unsigned flags = s->tree | (s->full_line << 1) | (s->right << 2) | (s->numbers << 3);
#ifdef XIE_TUI
    if ((unsigned)s->tree_width > MAX_TREE_WIDTH) return false;
    flags |= (unsigned)s->tree_width << 4;
#else
    if (s->blank && s->count) return false;
    flags |= (unsigned)s->blank << 4;
    /* Zero in older SDL sessions means the original 88-column layout. */
    if ((unsigned)s->text_width > 10000) return false;
    if (s->text_width != 88) flags |= (unsigned)(s->text_width + 1) << 5;
    if ((unsigned)s->formula_mode > 2) return false;
    flags |= (unsigned)s->formula_mode << 19;
    flags |= (unsigned)s->compact << 21;
#endif
    size_t capacity = strlen(file) + 32;
    char *tmp = malloc(capacity);
    if (!tmp) return false;
    FILE *io = NULL;
    for (unsigned i = 0; i < 32 && !io; i++) {
        snprintf(tmp, capacity, "%s.%u.tmp", file, i);
        io = note_create(tmp);
    }
    bool ok = io && write_string(io, magic) && write_string(io, root) &&
              write_number(io, s->count) && write_number(io, s->current) &&
              write_number(io, (uint64_t)s->width) && write_number(io, flags);
    for (size_t i = 0; ok && i < s->count; i++) {
        const SessionTab *t = &s->tabs[i];
        ok = ftell(io) <= MAX_STATE_BYTES && valid_path(t->path) && write_string(io, t->path) &&
             write_number(io, t->anchor) && write_number(io, t->caret) &&
             write_number(io, t->first) && write_number(io, t->mode);
    }
    if (io) {
        long size = ftell(io);
        ok = !fclose(io) && ok && size > 0 && size <= MAX_STATE_BYTES;
#ifdef __EMSCRIPTEN__
        /* This file only stages metadata in MEMFS. Its first write cannot
           use POSIX hard links. IndexedDB commits the durable copy. */
        if (ok) ok = !rename(tmp, file);
#else
        if (ok) ok = atomic_replace_file(tmp, file, note_exists(file));
#endif
        if (!ok) atomic_discard_temp(tmp);
    }
    free(tmp);
    return ok;
}

bool session_load(const char *file, const char *root, Session *s)
{
    FILE *io = note_open(file);
    if (!io) return false;
    long size = fseek(io, 0, SEEK_END) ? -1 : ftell(io);
    if (size <= 0 || size > MAX_STATE_BYTES || fseek(io, 0, SEEK_SET)) {
        fclose(io);
        return false;
    }
    Session next = {0};
    uint64_t count, current, width, flags;
    char *version = read_string(io), *saved_root = read_string(io);
    bool ok = version && !strcmp(version, magic) && saved_root && !strcmp(root, saved_root) &&
              read_number(io, &count) && count <= MAX_TABS && read_number(io, &current) &&
              (!count || current < count) && read_number(io, &width) && valid_width(width) &&
              read_number(io, &flags);
#ifdef XIE_TUI
    ok = ok && (flags >> 4) <= MAX_TREE_WIDTH;
    if (ok) next.tree_width = (int)(flags >> 4);
#else
    if (ok) {
        unsigned columns = (unsigned)((flags >> 5) & 0x3fff);
        ok = columns <= 10001 && !(flags >> 22) && ((flags >> 19) & 3) <= 2 &&
             (!count || !(flags & 16));
        next.text_width = columns ? (int)columns - 1 : 88;
        next.formula_mode = (int)((flags >> 19) & 3);
        next.compact = (flags & (1u << 21)) != 0;
    }
    if (ok) next.blank = (flags & 16) != 0;
#endif
    free(version);
    free(saved_root);
    if (!ok) goto done;
    next.width = (int)width;
    next.tree = (flags & 1) != 0;
    next.full_line = (flags & 2) != 0;
    next.right = (flags & 4) != 0;
    next.numbers = (flags & 8) != 0;
    next.current = (size_t)current;
    next.tabs = calloc(count ? (size_t)count : 1, sizeof(SessionTab));
    if (!next.tabs) {
        ok = false;
        goto done;
    }
    while (next.count < count) {
        SessionTab *t = &next.tabs[next.count++];
        uint64_t a, b, first, mode;
        t->path = read_string(io);
        if (!t->path || !valid_path(t->path) || !read_number(io, &a) || a > SIZE_MAX ||
            !read_number(io, &b) || b > SIZE_MAX || !read_number(io, &first) || first > SIZE_MAX ||
            !read_number(io, &mode) || mode > VIEW_PREVIEW) {
            ok = false;
            break;
        }
        t->anchor = (size_t)a;
        t->caret = (size_t)b;
        t->first = (size_t)first;
        t->mode = (ViewMode)mode;
    }
    ok = ok && ftell(io) == size;
done:
    fclose(io);
    if (!ok)
        session_free(&next);
    else
        *s = next;
    return ok;
}
