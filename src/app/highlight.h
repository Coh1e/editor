#pragma once
#ifdef XIE_TUI
#include <stdbool.h>
#include "platform/worker.h"
#else
#include <SDL3/SDL.h>
#endif
#include "core/syntax.h"
#include "core/view.h"

typedef struct CodeSnapshot CodeSnapshot;
typedef struct {
    CodeSnapshot *snapshot;
    size_t offset;
} CodeLine;

typedef struct {
    CodeSnapshot *head, *active;
#ifdef XIE_TUI
    Worker *thread;
#else
    SDL_Thread *thread;
#endif
    CodeLine *lines;
    size_t capacity;
    bool synchronous;
} Highlight;

bool highlight_build(Highlight *h, const View *view, const char *source);
bool highlight_finish(Highlight *h, bool wait);
const unsigned char *highlight_line(const Highlight *h, size_t index);
void highlight_free(Highlight *h);
