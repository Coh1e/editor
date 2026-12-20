#pragma once
#include "core/view.h"
#include "platform/worker.h"

enum { GRAPHICS_TEXT, GRAPHICS_KITTY, GRAPHICS_ITERM, GRAPHICS_SIXEL };
enum { MATH_AUTO, MATH_UNICODE, MATH_IMAGE, MATH_MODES };
enum { MERMAID_AUTO, MERMAID_TEXT, MERMAID_IMAGE, MERMAID_MODES };

enum { LAYOUT_AUTO, LAYOUT_CANONICAL, LAYOUT_COMPACT, LAYOUT_COUNT };

typedef struct Chart {
    int mermaid_layout, layout_width;
    char *source, *text;
    size_t length, *offset, rows;
    int needed, done, manual, fixed_width;
    uint64_t last_used;
    int image, formula, width, height, uploaded, prefer_png, preview_height, mermaid_mode;
    unsigned generation;
    unsigned char *pixels;
} Chart;

typedef struct {
    Chart *cache[32], *active;
    uint64_t revision;
    int waiting_for_slot, overflow;
    size_t focus, expression, radius;
    struct MathMacros *macros;
    struct DiagramEngine *engine;
    Worker *thread;
    int dirty, graphics, overlay, auto_images, math_mode;
    int cell_width, cell_height, mermaid_height, math_height, mermaid_mode;
    int mermaid_layout, layout_width;
    char requested[4097];
    uint32_t sent;
    unsigned generation;
    const char *file; /* borrowed during layout only */
} Charts;

void charts_free(Charts *c);
void charts_finish(Charts *c);
#ifdef XIE_RATEX
Chart *chart_inline(Charts *c, const ViewLine *line, const char *src, size_t index);
#endif
int charts_sync(Charts *c, const View *v, const char *src, size_t cursor, size_t height,
                int rebuild);
Chart *chart_at(Charts *c, const View *view, const char *source, size_t first, size_t *last);
