#pragma once
#include "edit.h"

/* Offsets are UTF-8 bytes. Returned buffers belong to the session and
   must be copied before the next mutation or close. */
typedef struct MarkdownSession MarkdownSession;
MarkdownSession *md_open(const char *data, size_t length);
void md_close(MarkdownSession *s);
void md_move_register(MarkdownSession *from, MarkdownSession *to);
const char *md_text(MarkdownSession *s);
size_t md_length(MarkdownSession *s);
size_t md_caret(MarkdownSession *s);
size_t md_anchor(MarkdownSession *s);
int md_select(MarkdownSession *s, size_t anchor, size_t caret);
int md_insert(MarkdownSession *s, const char *input, unsigned time_ms);
int md_indent(MarkdownSession *s, int outdent, unsigned time_ms);
int md_history(MarkdownSession *s, int redo);
const char *md_encode(MarkdownSession *s);
size_t md_size(MarkdownSession *s);
/* The body starts after a closed YAML/TOML header. All offsets remain
   relative to the full document, including the trailing line break. */
size_t md_metadata_end(MarkdownSession *s);
size_t md_scan(MarkdownSession *s);
size_t md_block_end(MarkdownSession *s, size_t index);
int md_vim_key(MarkdownSession *s, int key, unsigned time_ms);
int md_vim_mode(MarkdownSession *s);
void md_checkpoint(MarkdownSession *s);
int md_return(MarkdownSession *s, int discard);
