#pragma once

#include "fileio.h"
#include "undo.h"

typedef struct {
    xie_buffer text;
    xie_undo history;
    size_t anchor, caret;
    xie_eol eol;
    int bom;
} Edit;

/* Accept UTF-8 without embedded NULs, including an empty document. */
int edit_valid_text(const char *bytes, size_t length);
int edit_init(Edit *e, const char *bytes, size_t length);
void edit_free(Edit *e);
int edit_encode(const Edit *e, xie_buffer *out);
size_t edit_step(const Edit *e, size_t pos, int right);
typedef enum { EDIT_WORD, EDIT_LINE, EDIT_DOCUMENT } EditUnit;
size_t edit_boundary(const Edit *e, EditUnit unit, int forward);
int edit_erase_unit(Edit *e, EditUnit unit, int forward, unsigned long long now);
void edit_move(Edit *e, size_t pos, int extend);
int edit_replace(Edit *e, const char *utf8, unsigned long long now);
int edit_erase(Edit *e, int forward, unsigned long long now);
int edit_indent(Edit *e, int outdent, unsigned long long now);
int edit_history(Edit *e, int redo);
int edit_find(Edit *e, const char *query, int reverse);
