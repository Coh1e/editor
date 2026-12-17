#include "core/vim.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "%d: %s (caret %zu, text %s)\n", __LINE__, #expr, doc.caret,           \
                    doc.text.data);                                                                \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static VimResult keys(Vim *v, Edit *doc, const char *input, int readonly)
{
    VimResult result = VIM_OK;
    while (*input) result = vim_key(v, doc, *input++, readonly, 1);
    return result;
}

int main(void)
{
    Edit doc;
    Vim v = {0};
    const char *text = "中文 abc\nx\n123456\nlast";
    CHECK(!edit_init(&doc, text, strlen(text)));
    CHECK(keys(&v, &doc, "l", 0) == VIM_OK && doc.caret == 3);
    CHECK(keys(&v, &doc, "vhy", 0) == VIM_YANKED && v.reg && !strcmp(v.reg, "中文"));
    CHECK(v.mode == VIM_NORMAL && doc.caret == 0 && xie_undo_clean(&doc.history));
    CHECK(keys(&v, &doc, "p", 0) == VIM_CHANGED && !strncmp(doc.text.data, "中中文文", 12));
    CHECK(keys(&v, &doc, "u", 0) == VIM_CHANGED && !strcmp(doc.text.data, text));
    CHECK(keys(&v, &doc, "\022", 0) == VIM_CHANGED && !strncmp(doc.text.data, "中中文文", 12));
    keys(&v, &doc, "uggw", 0);
    CHECK(doc.caret == 7);
    keys(&v, &doc, "jj", 0);
    CHECK(!strncmp(doc.text.data + doc.caret, "456", 3));
    keys(&v, &doc, "gg2dd", 0);
    CHECK(!strcmp(doc.text.data, "123456\nlast") && !strcmp(v.reg, "中文 abc\nx\n"));
    CHECK(keys(&v, &doc, "P", 0) == VIM_CHANGED && !strcmp(doc.text.data, text));
    keys(&v, &doc, "GyyP", 0);
    CHECK(!strcmp(doc.text.data, "中文 abc\nx\n123456\nlast\nlast"));
    keys(&v, &doc, "Gdd", 0);
    CHECK(!strcmp(doc.text.data, text));
    keys(&v, &doc, "Gddp", 0);
    CHECK(!strcmp(doc.text.data, text));
    keys(&v, &doc, "ggVjd", 0);
    CHECK(!strcmp(doc.text.data, "123456\nlast"));
    keys(&v, &doc, "ugglx", 0);
    CHECK(!strcmp(doc.text.data, "中 abc\nx\n123456\nlast"));
    keys(&v, &doc, "uggdw", 0);
    CHECK(!strcmp(doc.text.data, "abc\nx\n123456\nlast"));
    keys(&v, &doc, "uggA", 0);
    CHECK(v.mode == VIM_INSERT && doc.caret == strlen("中文 abc"));
    CHECK(!edit_replace(&doc, "！", 5));
    keys(&v, &doc, "\033", 0);
    CHECK(v.mode == VIM_NORMAL && doc.caret == strlen("中文 abc"));
    keys(&v, &doc, "u", 0);
    CHECK(!strcmp(doc.text.data, text));
    size_t undo = doc.history.cursor;
    for (const char *s = "iIaAoOpPxXdcDCu\022"; *s; s++)
        CHECK(vim_key(&v, &doc, *s, 1, 10) == VIM_READONLY);
    CHECK(keys(&v, &doc, "ggvld", 1) == VIM_READONLY && v.mode == VIM_VISUAL);
    CHECK(keys(&v, &doc, "y", 1) == VIM_YANKED && !strcmp(v.reg, "中文"));
    CHECK(doc.history.cursor == undo && !strcmp(doc.text.data, text));
    CHECK(keys(&v, &doc, "/", 1) == VIM_SEARCH && keys(&v, &doc, "n", 1) == VIM_NEXT);
    CHECK(keys(&v, &doc, "N", 1) == VIM_PREVIOUS && keys(&v, &doc, ":", 1) == VIM_COMMAND);
    CHECK(keys(&v, &doc, "\r", 1) == VIM_LINK);
    edit_free(&doc);
    CHECK(!edit_init(&doc, "", 0));
    keys(&v, &doc, "0$ggGx", 0);
    CHECK(!doc.text.len && !doc.history.count);
    keys(&v, &doc, "o", 0);
    CHECK(doc.caret == 1 && !strcmp(doc.text.data, "\n"));
    keys(&v, &doc, "\033dd", 0);
    CHECK(!doc.text.len);
    CHECK(!edit_replace(&doc, "甲乙  丙丁\n三\n四", 12));
    CHECK(keys(&v, &doc, "ggcw", 0) == VIM_DELETED && v.mode == VIM_INSERT);
    CHECK(!strcmp(doc.text.data, "  丙丁\n三\n四") && !strcmp(v.reg, "甲乙"));
    CHECK(!edit_replace(&doc, "替换", 13));
    keys(&v, &doc, "\0332G", 0);
    CHECK(doc.caret == strlen("替换  丙丁\n"));
    CHECK(keys(&v, &doc, "2dd", 0) == VIM_DELETED && !strcmp(doc.text.data, "替换  丙丁"));
    CHECK(keys(&v, &doc, "p", 0) == VIM_CHANGED && !strcmp(doc.text.data, "替换  丙丁\n三\n四"));
    CHECK(keys(&v, &doc, "gg2y2y", 0) == VIM_YANKED && !strcmp(v.reg, "替换  丙丁\n三\n四\n"));
    CHECK(keys(&v, &doc, "Gdd", 0) == VIM_DELETED && !strcmp(doc.text.data, "替换  丙丁\n三"));
    CHECK(keys(&v, &doc, "u", 0) == VIM_CHANGED && !strcmp(doc.text.data, "替换  丙丁\n三\n四"));
    /* Replay the same pseudo-random actions in native and Emscripten tests.
     * Include empty lines, supplementary characters and reversed selections. */
    const char actions[] = "hjkl0^$wbeGggvidcyVpxuX\022\033AoOIP123";
    unsigned seed = 20261217u;
    for (int step = 0; step < 8000; step++) {
        seed = seed * 1664525u + 1013904223u;
        int command = actions[seed % (sizeof actions - 1)];
        if (v.mode == VIM_INSERT) {
            CHECK(!edit_replace(&doc, seed & 1 ? "文😀" : "\n", 20 + step));
            command = 27;
        }
        if (doc.text.len > 4096 || v.count > 3 || v.repeat > 3) command = 27;
        if (doc.text.len > 4096) {
            vim_reset(&v);
            keys(&v, &doc, "ggdG", 0);
        }
        vim_key(&v, &doc, command, 0, 20 + step);
        size_t pos[] = {doc.caret, doc.anchor, vim_cursor(&v, &doc)};
        CHECK(doc.text.len == strlen(doc.text.data));
        for (size_t j = 0; j < sizeof pos / sizeof pos[0]; j++)
            CHECK(pos[j] <= doc.text.len && ((unsigned char)doc.text.data[pos[j]] & 0xc0) != 0x80);
    }
    vim_free(&v);
    edit_free(&doc);
    puts("vim OK");
    return 0;
}
