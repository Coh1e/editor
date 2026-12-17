#pragma once
#include "core/view.h"
#include "picker.h"
#include "theme.h"
#include "chart.h"
#include "table.h"
#include "sidebar.h"
#include "app/highlight.h"

typedef struct {
    size_t line, start, end;
    int indent;
    size_t table, part;
    Chart *chart;
    size_t chart_offset; /* UTF-8 bytes from the owning ViewLine start. */
    int fraction;        /* centered text width, negative for the dividing rule */
    int math_frame;      /* Decoration only, never a separate source position. */
} TuiRow;

typedef struct {
    uintptr_t storage;
    size_t bytes, undo_cursor;
    unsigned long long edit_id, folds;
    int compact, graphics, math_mode;
} LayoutStamp;

typedef struct {
    View view;
    TuiRow *rows;
    size_t count, capacity;
    int width, available;
    uint64_t id;
    LayoutStamp stamp;
    TuiTable *tables;
    size_t table_count, table_capacity;
} TabLayout;

typedef struct {
    View view;
    TabLayout previous;
    LayoutStamp stamp;
    uint64_t sequence, active_id;
    int reusable;
    const char *source; /* Borrows the same buffer as view until the next edit. */
    TermTheme theme;
    Highlight highlight;
    Charts charts;
    int chart_error, image_error, fence_math_error;
    const char *graphics_hint; /* Static reason for automatic text fallback. */
    TuiRow *rows;
    TuiTable *tables;
    size_t table_count, table_capacity;
    int available, offset, side, top;
    int tab_width;
    size_t tab_first, tab_count;
    size_t count, capacity, first, cursor, pan;
    int center_match, compact_tables;
    int margin, width, gutter, height, column;
    xie_buffer output;
    unsigned char *matches;
    size_t match_capacity;
    const ViewLine *matched_line; /* Valid only while painting one frame. */
    int failed, math_error;
} Page;

#include "core/cell.h"
int cell_open(TableEdit *t, const Page *p, const Edit *doc);
int cell_draw(TableEdit *t, Page *p, int cols, int rows, const char *notice);

typedef struct {
    size_t table, top, last;
    Chart *chart;
    int pan, max_pan, height, pending_g;
    int cols, left, right, bottom; /* Last drawn table bounds, exclusive end. */
} TableViewer;

void page_clear_images(Page *p);
int page_table_open(const Page *p, TableViewer *v);
int page_table_draw(Page *p, TableViewer *v, int cols, int rows);
void page_table_scroll(TableViewer *v, int dx, int dy);
void page_table_column(const Page *p, TableViewer *v, int forward);
int page_table_outside(const TableViewer *v, int x, int y);

typedef struct {
    size_t origin, cursor;
    int lines, pending;
} Reading;

typedef struct {
    int active, edge, x;
    unsigned long long deadline;
    int anchor_click, press_x, press_y;
    size_t press_pos;
} Drag;

void page_drag(Drag *drag, const Page *p, Edit *doc, int x, int y, unsigned long long now);
void page_drag_tick(Drag *drag, const Page *p, Edit *doc, unsigned long long now);
void reading_position(Reading *r, Edit *doc, size_t at);
void reading_lines(Reading *r, Edit *doc);
void reading_scroll(Reading *r, Edit *doc, const Page *p, int down, size_t rows);

int page_buffer_layout(Page *p, Tabs *tabs, size_t cursor, int cols, int rows, int limit,
                       int numbers, int rebuild);
int page_layout(Page *p, const Edit *doc, ViewMode mode, size_t cursor, int cols, int rows,
                int limit, int numbers, int rebuild);
/* Apply ordinary typing or a single character deletion (text == NULL).
   The caller must pass rebuild to page_layout before using the frame. */
int page_type(Page *p, Edit *doc, const char *text, int forward, unsigned long long now,
              int *rebuild);
size_t page_hit(const Page *p, size_t index, int col);
void page_wheel(Page *p, Edit *doc, int down);
size_t page_click(const Page *p, size_t index, int x);
int page_task_hit(const Page *p, size_t index, int x);
int page_text_hit(const Page *p, size_t index, int x, size_t *pos);
int page_tabs(Page *p, const Tabs *tabs, int cols);
Buffer *page_tab_hit(const Page *p, const Tabs *tabs, int x, int *close);
int page_render(Page *p, const Edit *doc, const char *status, int cols);
int page_render_find(Page *p, const Edit *doc, const char *status, int cols, const char *query);
int page_suggest(Page *p, const Completion *c, int cols);
int page_picker(Page *p, Picker *list, const char *query, const char *notice, int cols, int rows);
int page_tree(Page *p, Sidebar *s, int width, int right, int focused, int cols);
void page_free(Page *p);
