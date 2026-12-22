#include "session.h"
#include "blocks.h"
#include "frontmatter.h"
#include "vim.h"
#include <stdlib.h>

struct MarkdownSession {
    Edit edit;
    xie_buffer output;
    xie_blocks blocks;
    Vim vim;
    size_t entry_anchor, entry_caret;
};

MarkdownSession *md_open(const char *data, size_t length)
{
    MarkdownSession *s = calloc(1, sizeof *s);
    if (!s || edit_init(&s->edit, data, length)) {
        free(s);
        return NULL;
    }
    return s;
}

void md_move_register(MarkdownSession *from, MarkdownSession *to)
{
    if (!from || !to || from == to) return;
    free(to->vim.reg);
    to->vim.reg = from->vim.reg;
    to->vim.linewise = from->vim.linewise;
    from->vim.reg = NULL;
    from->vim.linewise = 0;
}

void md_close(MarkdownSession *s)
{
    if (!s) return;
    edit_free(&s->edit);
    xie_blocks_free(&s->blocks);
    vim_free(&s->vim);
    xie_buf_free(&s->output);
    free(s);
}

const char *md_text(MarkdownSession *s)
{
    return s->edit.text.data;
}
size_t md_length(MarkdownSession *s)
{
    return s->edit.text.len;
}
size_t md_caret(MarkdownSession *s)
{
    return s->edit.caret;
}
size_t md_anchor(MarkdownSession *s)
{
    return s->edit.anchor;
}

static int boundary(const xie_buffer *text, size_t at)
{
    return at == text->len || (at < text->len && (text->data[at] & 0xc0) != 0x80);
}

int md_select(MarkdownSession *s, size_t anchor, size_t caret)
{
    if (!boundary(&s->edit.text, anchor) || !boundary(&s->edit.text, caret)) return -1;
    s->edit.anchor = anchor;
    s->edit.caret = caret;
    return 0;
}

int md_insert(MarkdownSession *s, const char *input, unsigned time_ms)
{
    return edit_replace(&s->edit, input, time_ms);
}

int md_indent(MarkdownSession *s, int outdent, unsigned time_ms)
{
    return edit_indent(&s->edit, outdent, time_ms);
}

int md_history(MarkdownSession *s, int redo)
{
    return edit_history(&s->edit, redo);
}

const char *md_encode(MarkdownSession *s)
{
    if (edit_encode(&s->edit, &s->output)) return NULL;
    return s->output.data ? s->output.data : "";
}

size_t md_size(MarkdownSession *s)
{
    return s->output.len;
}

int md_vim_key(MarkdownSession *s, int key, unsigned time_ms)
{
    return vim_key(&s->vim, &s->edit, key, 0, time_ms);
}

int md_vim_mode(MarkdownSession *s)
{
    return s->vim.mode;
}

void md_checkpoint(MarkdownSession *s)
{
    xie_undo_checkpoint(&s->edit.history);
    s->entry_anchor = s->edit.anchor;
    s->entry_caret = s->edit.caret;
}

int md_return(MarkdownSession *s, int discard)
{
    Edit *edit = &s->edit;
    if (discard) {
        if (xie_undo_restore(&edit->history, &edit->text)) return -1;
        edit_move(edit, s->entry_anchor, 0);
        edit_move(edit, s->entry_caret, 1);
    } else {
        xie_undo_forget(&edit->history);
    }
    vim_reset(&s->vim);
    xie_undo_break(&edit->history);
    return 0;
}

size_t md_scan(MarkdownSession *s)
{
    const size_t skip = md_metadata_end(s);
    if (xie_blocks_build_view(&s->blocks, md_text(s) + skip, md_length(s) - skip)) return 0;
    for (size_t i = 0; i < s->blocks.count; i++) {
        s->blocks.items[i].start += skip;
        s->blocks.items[i].end += skip;
    }
    return s->blocks.count;
}

size_t md_metadata_end(MarkdownSession *s)
{
    return metadata(md_text(s), md_length(s));
}

size_t md_block_end(MarkdownSession *s, size_t index)
{
    return index < s->blocks.count ? s->blocks.items[index].end : 0;
}
