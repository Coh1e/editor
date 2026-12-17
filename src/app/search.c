#include "catalog.h"

#include <stdlib.h>
#include <string.h>

#include "core/edit.h"
#include "core/grow.h"

void search_free(Search *s)
{
    for (size_t i = 0; i < s->count; i++) SDL_free(s->hits[i].preview);
    free(s->hits);
    free(s->pattern.fallback);
    SDL_free(s->query);
    *s = (Search){0};
}

static bool collect_hits(Catalog *c, const char *path, const char *text)
{
    Search *s = &c->search;
    size_t n = s->pattern.len, matched = 0;
    SearchHit hit = {.path = path, .line = 1};
    const char *limit = text + strlen(text);
    /* Skip whole runs when the first byte has no case alternative. Bound
       each scan so cancellation also works on a long line with no hits. */
    unsigned char first_byte = s->pattern.text[0];
    bool exact_first = s->sensitive || first_byte < 'a' || first_byte > 'z';
    const char *p = text;
    while (p < limit) {
        if (SDL_GetAtomicInt(&c->cancelled)) return false;
        const char *end = limit - p > 4096 ? p + 4096 : limit;
        while (p < end) {
            if (!matched && exact_first && (unsigned char)*p != first_byte) {
                const char *found = memchr(p, first_byte, (size_t)(end - p));
                if (!found) {
                    p = end;
                    break;
                }
                p = found;
            }
            matched = search_advance(&s->pattern, matched, (unsigned char)*p++);
            if (matched != n) continue;
            if (s->count == 500) {
                s->truncated = true;
                return false;
            }
            if (!hit.count++) hit.offset = (size_t)(p - text) - n;
            matched = 0;
        }
    }
    if (!hit.count) return true;
    const char *first = text + hit.offset;
    if (xie_grow((void **)&s->hits, &s->capacity, s->count + 1, sizeof(SearchHit))) {
        s->skipped++;
        return false;
    }

    if (!s->paths) {
        const char *begin = text;
        for (const char *p = text; p < first; p++) {
            if (*p == '\n') {
                begin = p + 1;
                hit.line++;
            }
        }
        const char *end = first + n;
        while (end < limit && *end != '\n') end++;
        /* Bound full-line copies across the result set. Keep a small UTF-8
           window around the entire match even when the budget is exhausted. */
        size_t bytes = (size_t)(end - begin);
        if (bytes <= 16 * 1024 * 1024 - s->preview_bytes) {
            s->preview_bytes += bytes;
        } else {
            const char *left = first, *right = first + n;
            for (int i = 0; i < 32 && left > begin; i++) SDL_StepBackUTF8(begin, &left);
            for (int i = 0; i < 80 && right < end; i++) SDL_StepUTF8(&right, NULL);
            hit.shortened = left != begin || right != end;
            if (hit.shortened) s->shortened = true;
            begin = left;
            end = right;
        }
        hit.begin = (size_t)(begin - text);
        hit.preview = SDL_strndup(begin, (size_t)(end - begin));
        if (!hit.preview) {
            s->skipped++;
            return false;
        }
    }
    s->hits[s->count++] = hit;
    s->matches += hit.count;
    return true;
}

static int SDLCALL search_files(void *context)
{
    Catalog *c = context;
    Search *s = &c->search;
    size_t root = strlen(c->root);
#ifdef __EMSCRIPTEN__
    Uint64 start = SDL_GetTicksNS();
    size_t first = s->next_file;
#endif
    for (size_t i = s->next_file; i < c->count; i++) {
        if (SDL_GetAtomicInt(&c->cancelled)) break;
#ifdef __EMSCRIPTEN__
        /* Keep at least one file per frame. A single large note can still
           exceed the slice, but input can cancel before the next file. */
        if (i > first && (i - first >= 32 || SDL_GetTicksNS() - start >= 4000000)) {
            s->next_file = i;
            c->pending = search_files;
            return 0;
        }
#endif
        const char *path = c->items[i];
        if (s->paths) {
            const char *relative = path + root;
            if (*relative == '/') relative++;
            if (!collect_hits(c, path, relative)) break;
            continue;
        }
        Snapshot *open = catalog_snapshot(c, path);
        Edit doc = {0};
        if (!open) {
            size_t size = 0;
            char *bytes = SDL_LoadFile(path, &size);
            int failed = !bytes || edit_init(&doc, bytes, size);
            SDL_free(bytes);
            if (failed) {
                s->skipped++;
                continue;
            }
        }
        bool more = collect_hits(c, path, open ? open->text : doc.text.data);
        if (!open) edit_free(&doc);
        if (!more) break;
    }
    SDL_SetAtomicInt(&c->done, 1);
    return 0;
}

/* A new query supersedes the previous one. Only the event thread joins workers.
 * While a worker runs, query and paths are immutable and results are private. */
bool search_update(Catalog *c, const char *query, bool paths)
{
    Search *s = &c->search;
    bool same = s->query && s->paths == paths && !strcmp(s->query, query);
    if (catalog_busy(c)) {
        if (s->query && !same) SDL_SetAtomicInt(&c->cancelled, 1);
        return true;
    }
    if (same && !SDL_GetAtomicInt(&c->cancelled)) return true;
    search_free(s);
    if (!*query) return true;
    s->query = SDL_strdup(query);
    if (!s->query) return false;
    s->paths = paths;
    if (!search_pattern_init(&s->pattern, s->query)) {
        search_free(s);
        return false;
    }
    s->sensitive = s->pattern.sensitive;
    SDL_SetAtomicInt(&c->cancelled, 0);
    SDL_SetAtomicInt(&c->done, 0);
    if (catalog_launch(c, search_files, "xie-search")) return true;
    search_free(s);
    return false;
}
