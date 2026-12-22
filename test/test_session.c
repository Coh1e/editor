#include "core/session.h"
#include "core/vim.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>

int main(void)
{
    const char input[] = "\xef\xbb\xbf中😀\r\nok";
    assert(!md_open("a\0b", 3));
    MarkdownSession *s = md_open(input, sizeof input - 1);
    MarkdownSession *empty = md_open("", 0);
    assert(s && empty && md_length(s) == 10);
    assert(md_scan(s) == 1 && md_block_end(s, 0) == 10 && !md_block_end(s, 1));
    assert(md_select(s, 1, 3) && md_select(s, 3, 5) && md_select(s, 0, 11));
    assert(!md_select(s, 7, 3) && !md_insert(s, "文", 100));
    assert(md_length(s) == 9 && !memcmp(md_text(s), "中文\nok", 9));
    assert(!md_history(s, 0));
    for (int i = 0; i < 2; i++) {
        const char *out = md_encode(s);
        assert(out && md_size(s) == sizeof input - 1 && !memcmp(out, input, sizeof input - 1));
    }
    assert(!md_history(s, 1) && md_caret(s) == 6);
    assert(!md_select(s, 0, 9) && !md_indent(s, 0, 200));
    assert(md_length(s) == 17 && !md_history(s, 0) && md_length(s) == 9);
    assert(md_encode(empty) && !md_size(empty) && md_history(empty, 0));
    assert(!md_select(s, 0, 0));
    assert(md_vim_key(s, 'x', 800) == VIM_DELETED && md_length(s) == 6);
    assert(md_vim_key(s, 'u', 900) == VIM_CHANGED && md_length(s) == 9);
    assert(!md_select(s, 3, 0));
    md_checkpoint(s);
    assert(!md_insert(s, "abc", 950));
    assert(!md_return(s, 1) && md_anchor(s) == 3 && md_caret(s) == 0);
    assert(!memcmp(md_text(s), "中文\nok", 9));
    assert(!md_history(s, 1) && md_length(s) == 6);
    md_vim_key(s, 'i', 1000);
    assert(md_vim_mode(s) == VIM_INSERT && md_vim_mode(empty) == VIM_NORMAL);
    md_move_register(s, empty);
    assert(md_vim_key(empty, 'p', 1100) == VIM_CHANGED);
    assert(md_length(empty) == 3 && !memcmp(md_text(empty), "中", 3));
    md_close(empty);
    md_close(s);
    const char header[] = "---\ntitle: 中文\ntags:\n  - notes\n---\n";
    const char body[] = "---\ntitle: 中文\ntags:\n  - notes\n---\n# 标题\n正文";
    s = md_open(body, strlen(body));
    assert(s && md_metadata_end(s) == strlen(header));
    assert(md_scan(s) == 2 && md_block_end(s, 0) == strlen(header) + strlen("# 标题\n"));
    assert(md_block_end(s, 1) == strlen(body));
    assert(!md_select(s, 0, 1) && !md_insert(s, "", 10));
    assert(!md_metadata_end(s));
    md_close(s);
}
