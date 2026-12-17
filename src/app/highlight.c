#include "highlight.h"
#include "core/grow.h"
#include <stdlib.h>
#include <string.h>

struct CodeSnapshot {
    CodeSnapshot *next;
    const SyntaxLanguage *language;
    size_t length;
    bool used, ready;
#ifndef XIE_TUI
    SDL_AtomicInt done;
#endif
    unsigned char *roles;
    char text[];
};

#ifdef XIE_TUI
static void parse(void *data)
#else
static int SDLCALL parse(void *data)
#endif
{
    CodeSnapshot *s = data;
    s->roles = syntax_parse(s->language, s->text, s->length);
#ifndef XIE_TUI
    SDL_SetAtomicInt(&s->done, 1);
    return 0;
#endif
}

static void launch(Highlight *h)
{
    if (h->active) return;
    for (CodeSnapshot *s = h->head; s; s = s->next) {
        if (!s->used || s->ready) continue;
        if (h->synchronous) {
            parse(s);
            s->ready = true;
            continue;
        }
        h->active = s;
#ifdef XIE_TUI
        h->thread = worker_start(parse, s);
        if (!h->thread) {
            /* Degrade to plain code instead of parsing on the input thread. */
            s->ready = true;
            h->active = NULL;
            continue;
        }
#elif !defined(__EMSCRIPTEN__)
        h->thread = SDL_CreateThread(parse, "xie-syntax", s);
#endif
        return;
    }
}

static void discard(CodeSnapshot *s)
{
    free(s->roles);
    free(s);
}

static void prune(Highlight *h)
{
    CodeSnapshot **at = &h->head;
    while (*at) {
        CodeSnapshot *s = *at;
        if (!s->used && s != h->active) {
            *at = s->next;
            discard(s);
        } else
            at = &s->next;
    }
}

bool highlight_finish(Highlight *h, bool wait)
{
    CodeSnapshot *s = h->active;
    if (!s) return false;
    if (h->thread) {
#ifdef XIE_TUI
        /* The terminal waits for worker_event() alongside keyboard input. */
        if (!wait) return false;
        worker_join(h->thread);
#else
        if (!wait && !SDL_GetAtomicInt(&s->done)) return false;
        SDL_WaitThread(h->thread, NULL);
#endif
        h->thread = NULL;
    } else if (s->used)
        parse(s);
    s->ready = true;
    h->active = NULL;
    bool repaint = s->used;
    prune(h);
    launch(h);
    return repaint;
}

static CodeSnapshot *snapshot(Highlight *h, const SyntaxLanguage *lang, const char *text, size_t n)
{
    if (!lang || !n || n > 1024 * 1024) return NULL;
    /* Identical snippets can share output across tabs. Never let a stale
     * result attach by line number or by document address alone. */
    for (CodeSnapshot *s = h->head; s; s = s->next) {
        if (s->language == lang && s->length == n && !memcmp(s->text, text, n)) return s;
    }
    CodeSnapshot *s = calloc(1, sizeof *s + n);
    if (!s) return NULL;
    s->language = lang;
    s->length = n;
    memcpy(s->text, text, n);
    s->next = h->head;
    h->head = s;
    return s;
}

bool highlight_build(Highlight *h, const View *view, const char *src)
{
    if (xie_grow((void **)&h->lines, &h->capacity, view->count, sizeof(CodeLine))) return false;
    memset(h->lines, 0, view->count * sizeof(CodeLine));
    for (CodeSnapshot *s = h->head; s; s = s->next) s->used = false;
    for (size_t i = 0; i < view->count; i++) {
        const ViewLine *first = view->lines + i;
        if (first->hidden) continue;
        if (first->kind != XIE_BLOCK_CODE || first->range_start != first->start) continue;
        size_t after = i + 1;
        while (after < view->count && view->lines[after].range_start == first->start) after++;
        if (after == i + 1) continue;
        const ViewLine *last = view->lines + after - 1;
        const SyntaxLanguage *lang;
        bool closed = first->frontmatter;
        if (first->frontmatter) {
            lang = syntax_language(*src == '-' ? "yaml" : "toml", 4);
        } else {
            const char *start = src + first->start;
            size_t len = first->end - first->start;
            xie_fence fence = xie_fence_open(start, len);
            if (!fence.marker) continue;
            size_t j = 0;
            while (j < len && (start[j] == ' ' || start[j] == '\t')) j++;
            while (j < len && start[j] == fence.marker) j++;
            lang = syntax_language(start + j, len - j);
            closed = xie_fence_close(src + last->start, last->end - last->start, fence);
        }
        size_t begin = first->end + 1;
        size_t end = closed ? last->start : last->end;
        if (!lang || end <= begin) continue;
        CodeSnapshot *s = snapshot(h, lang, src + begin, end - begin);
        if (!s) continue;
        s->used = true;
        for (size_t j = i + 1; j < after - closed; j++)
            h->lines[j] = (CodeLine){s, view->lines[j].start - begin};
        i = after - 1;
    }
    prune(h);
    launch(h);
    return true;
}

const unsigned char *highlight_line(const Highlight *h, size_t index)
{
    CodeLine line = h->lines[index];
    CodeSnapshot *s = line.snapshot;
    return s && s->ready && s->roles && line.offset < s->length ? s->roles + line.offset : NULL;
}

void highlight_free(Highlight *h)
{
#ifdef XIE_TUI
    worker_join(h->thread);
#else
    if (h->thread) SDL_WaitThread(h->thread, NULL);
#endif
    while (h->head) {
        CodeSnapshot *s = h->head;
        h->head = s->next;
        discard(s);
    }
    free(h->lines);
    *h = (Highlight){0};
}
