#pragma once

#include "display.h"
#include "edit.h"

typedef enum { VIEW_HYBRID, VIEW_SOURCE, VIEW_PREVIEW } ViewMode;
typedef enum { MARK_NONE, MARK_BULLET, MARK_TASK, MARK_DONE, MARK_OPEN, MARK_CLOSED } ViewMarker;

typedef struct {
    size_t *positions, count, capacity;
    unsigned long long revision;
} Folds;

void folds_free(Folds *f);

typedef struct {
    /* Local edits shift these offsets and refresh borrowed data pointers.
       Keep them together with rich.text at the start of the record. */
    size_t start, end; /* source interval, excluding the final newline */
    size_t base, range_start, range_end;
    const char *data;
    InlineView rich;
    size_t number; /* one-based physical source line */
    size_t length;
    ViewCell *cells;
    size_t columns;
    size_t hard_rows, table_offset; /* full-width table, excluding header and separator */
    size_t close_line;
    xie_block_kind kind;
    unsigned level;
    ViewMarker marker;
    unsigned char separator, hidden;
    unsigned char remote; /* unresolved image URL, 2 while loading */
    unsigned char expanded, frontmatter;
    unsigned char code_fence; /* projected opening or closing marker, never literal code */
    unsigned char list_depth; /* zero-based, independent of heading level */
    unsigned char ordinal;    /* visible ASCII digits and punctuation, before one separator */
    unsigned char plain_edit; /* checked for structural bytes since the last view build */
} ViewLine;

int view_anchor_hit(const ViewLine *line, const Edit *doc, size_t pos);

/* First body byte after the visible ordinal, optional checkbox and spaces. */
size_t view_list_body(const ViewLine *line);

typedef struct {
    ViewLine *lines;
    size_t count, capacity, source_count;
    size_t anchor, caret;
    ViewMode mode;
    InlineMath math;
    Folds *folds; /* borrowed from the current tab */
} View;

/* Borrows the edit buffer until its next mutation. */
int view_build(View *v, const Edit *e, ViewMode mode);
void view_free(View *v);
/* Apply one replacement or deletion. Pass a nonzero rebuild for a stale view.
   If rebuild returns zero, only the indicated line needs rewrapping, starting
   at or before offset (a byte position within the line). */
int view_edit_line(View *v, Edit *doc, size_t index, const char *text, int forward,
                   unsigned long long now, int *rebuild, size_t *offset);
/* Keep the original diagram bytes, including the final line break. */
int view_mermaid_fence(const View *v, const char *src, size_t first, size_t *last,
                       const char **body, size_t *length);
/* A closed math fence containing a bare TeX expression. */
int view_math_fence(const View *v, const char *src, size_t first, size_t *last, const char **body,
                    size_t *length);
/* Resolve a [^label] opening bracket against the current document. */
int view_footnote(const Edit *e, size_t source, size_t *destination);
size_t view_line_start(const View *v, const Edit *e, size_t number);
/* Decimal source line, clamped to the document. SIZE_MAX means invalid input. */
size_t view_line_target(const View *v, const Edit *e, const char *text);
size_t view_center_first(size_t count, size_t height, size_t row);
unsigned view_progress(size_t count, size_t row);
int view_toggle(View *v, const ViewLine *line);
/* 1 changed, 0 read-only or not a projected task, -1 edit failed.
   Rebuild the view after a successful edit. */
int view_toggle_task(const View *view, const ViewLine *line, Edit *doc, unsigned long long now);
size_t view_source(const ViewLine *line, size_t visible);
size_t view_visible(const ViewLine *line, size_t source);
int view_moved(const View *v, const Edit *e);
ViewCell view_cell_part(const ViewLine *line, size_t column, size_t part);
size_t view_table_rows(const View *v, size_t first, size_t last);
/* rows counts scrollable hard lines. A tall header scrolls with the body. */
typedef struct {
    size_t pinned, rows, page;
} TableWindow;
TableWindow view_table_window(const View *v, size_t first, size_t last, size_t height);
size_t view_table_line(const View *v, size_t first, size_t last, TableWindow window, size_t *row);
void view_selection(const ViewLine *line, size_t a, size_t b, size_t *left, size_t *right);
/* The reusable byte mask is valid only on a nonzero return. */
int view_matches(const Edit *doc, const ViewLine *l, const char *query, size_t n,
                 unsigned char **mask, size_t *capacity);
