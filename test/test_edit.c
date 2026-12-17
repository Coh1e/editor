#include "core/edit.h"
#include "core/navigation.h"

#include <stdio.h>
#include <string.h>

#define REQUIRE(expr)                                                                              \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                     \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static int scan_boundaries(void)
{
    char bytes[520];
    static const char *const invalid[] = {"\x80",         "\xc0\x80",         "\xe0\x9f\xbf",
                                          "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xf5"};
    for (size_t i = 0; i < 32; i++) {
        memset(bytes, 'a', sizeof bytes);
        bytes[i] = 0;
        REQUIRE(!edit_valid_text(bytes, 64));
        for (size_t j = 0; j < sizeof invalid / sizeof *invalid; j++) {
            memcpy(bytes + i, invalid[j], strlen(invalid[j]));
            REQUIRE(!edit_valid_text(bytes, 64));
        }
        memcpy(bytes + i, "中😀", 7);
        REQUIRE(edit_valid_text(bytes, 64));
        REQUIRE(!edit_valid_text(bytes, i + 2) && !edit_valid_text(bytes, i + 6));
        REQUIRE(edit_valid_text(bytes, i + 3) && edit_valid_text(bytes, i + 7));
    }
    xie_buffer b = {.data = bytes, .len = sizeof bytes};
    for (size_t i = 0; i < b.len; i++) {
        memset(bytes, 'a', sizeof bytes);
        bytes[i] = '\r';
        if (i + 1 < b.len) bytes[i + 1] = '\n';
        REQUIRE(xie_buf_line_end(&b, 0) == i);
        REQUIRE(xie_buf_line_end(&b, i + 1) == i + 1);
        bytes[i] = '\n';
        REQUIRE(xie_buf_line_end(&b, 0) == i);
        REQUIRE(xie_buf_line_end(&b, i + 2) == b.len);
    }
    return 0;
}

static int checkpoint_test(void)
{
    Edit doc;
    REQUIRE(!edit_init(&doc, "", 0));
    xie_undo *u = &doc.history;
    REQUIRE(xie_undo_restore(u, &doc.text) == -1);
    REQUIRE(!edit_replace(&doc, "a", 1));
    xie_undo_mark_saved(u);
    REQUIRE(!edit_replace(&doc, "中", 2));
    xie_undo_break(u);
    REQUIRE(!edit_replace(&doc, "文", 3));
    xie_undo_break(u);
    REQUIRE(!edit_replace(&doc, "redo", 4));
    REQUIRE(!edit_history(&doc, 0) && !strcmp(doc.text.data, "a中文"));
    xie_undo_checkpoint(u);
    REQUIRE(xie_undo_at_checkpoint(u) && !u->checkpoint.tail);
    REQUIRE(!edit_history(&doc, 0) && !edit_replace(&doc, "branch", 5));
    REQUIRE(!xie_undo_at_checkpoint(u) && !strcmp(doc.text.data, "a中branch"));
    REQUIRE(!edit_history(&doc, 0) && !edit_history(&doc, 0) && xie_undo_clean(u));
    REQUIRE(!edit_replace(&doc, "fork", 6) && !strcmp(doc.text.data, "afork"));
    REQUIRE(!xie_undo_restore(u, &doc.text) && !strcmp(doc.text.data, "a中文"));
    REQUIRE(!u->checkpoint.active && !u->checkpoint.tail && !xie_undo_clean(u));
    REQUIRE(!edit_history(&doc, 1) && !strcmp(doc.text.data, "a中文redo"));
    REQUIRE(!edit_history(&doc, 0) && !edit_history(&doc, 0) && !edit_history(&doc, 0));
    REQUIRE(xie_undo_clean(u) && !strcmp(doc.text.data, "a"));
    xie_undo_checkpoint(u);
    REQUIRE(!edit_replace(&doc, "saved", 7));
    xie_undo_mark_saved(u);
    REQUIRE(xie_undo_at_checkpoint(u) && !u->checkpoint.tail);
    REQUIRE(!edit_replace(&doc, "discard", 8));
    REQUIRE(!xie_undo_restore(u, &doc.text) && xie_undo_clean(u));
    REQUIRE(!strcmp(doc.text.data, "asaved") && edit_history(&doc, 1));
    xie_undo_checkpoint(u);
    REQUIRE(!edit_history(&doc, 0) && !edit_replace(&doc, "keep", 9));
    xie_undo_forget(u);
    REQUIRE(!strcmp(doc.text.data, "akeep") && !xie_undo_clean(u));
    REQUIRE(xie_undo_restore(u, &doc.text) == -1 && !u->checkpoint.tail);
    xie_undo_checkpoint_saved(u, u->next_id);
    REQUIRE(!u->checkpoint.active); /* "asaved" was displaced by "akeep". */
    xie_undo_checkpoint(u);
    REQUIRE(!edit_replace(&doc, "提交", 10));
    unsigned long long submitted = u->actions[u->cursor - 1].id;
    xie_undo_break(u);
    REQUIRE(!edit_replace(&doc, "later", 11));
    u->save_id = submitted;
    xie_undo_checkpoint_saved(u, submitted + 1);
    REQUIRE(u->checkpoint.active && !xie_undo_at_checkpoint(u));
    REQUIRE(!xie_undo_restore(u, &doc.text) && !strcmp(doc.text.data, "akeep提交"));
    REQUIRE(xie_undo_clean(u) && edit_history(&doc, 1));
    REQUIRE(!edit_history(&doc, 0) && !strcmp(doc.text.data, "akeep"));
    xie_undo_checkpoint_saved(u, submitted + 1);
    REQUIRE(!edit_replace(&doc, "fork", 12));
    REQUIRE(!xie_undo_restore(u, &doc.text) && !strcmp(doc.text.data, "akeep提交"));
    REQUIRE(xie_undo_clean(u));
    xie_undo_checkpoint(u);
    edit_move(&doc, doc.text.len, 0);
    unsigned long long boundary = u->next_id;
    REQUIRE(!edit_replace(&doc, "discard", 13) && !edit_history(&doc, 0));
    REQUIRE(xie_undo_clean(u) && u->count > u->cursor && u->actions[u->cursor].id == boundary);
    xie_undo_checkpoint_saved(u, boundary);
    REQUIRE(!xie_undo_restore(u, &doc.text) && edit_history(&doc, 1));
    REQUIRE(!edit_replace(&doc, "old", 14) && !edit_history(&doc, 0));
    xie_undo_checkpoint_saved(u, u->next_id);
    REQUIRE(!edit_replace(&doc, "new", 15) && !xie_undo_restore(u, &doc.text));
    REQUIRE(!edit_history(&doc, 1) && !strcmp(doc.text.data, "akeep提交old"));
    REQUIRE(!edit_history(&doc, 0));
    REQUIRE(!strcmp(doc.text.data, "akeep提交"));
    edit_free(&doc);
    return 0;
}

static int navigation(void)
{
    Edit doc;
    REQUIRE(!edit_init(&doc, "abcdef", 6));
    size_t count = 1, capacity = 1, current = 0, first = 0;
    Visit *trail = calloc(1, sizeof *trail);
    REQUIRE(trail);
    trail[0].owner = &doc;
    edit_move(&doc, 6, 0);
    edit_move(&doc, 1, 1);
    REQUIRE(visit_jump(&trail, &capacity, &count, &current, &doc, 4, 3));
    REQUIRE(count == 2 && current == 1 && doc.caret == 3 && doc.anchor == 3);
    REQUIRE(trail[0].owner == &doc && trail[1].owner == &doc);
    edit_move(&doc, 0, 0);
    edit_move(&doc, 6, 1);
    REQUIRE(!edit_replace(&doc, "中", 100));
    visit_restore(trail, &doc, &first);
    REQUIRE(doc.anchor == 3 && !doc.caret && first == 4);
    REQUIRE(!strcmp(doc.text.data, "中") && doc.history.cursor == 1);
    int other;
    trail[1].owner = &other;
    visit_remove(trail, &count, &current, &other);
    REQUIRE(count == 1 && !current && trail[0].owner == &doc);
    free(trail);
    edit_free(&doc);
    return 0;
}

int main(void)
{
    REQUIRE(!scan_boundaries());
    static char large[1000000];
    memset(large, 'a', sizeof large);
    Edit loaded;
    REQUIRE(!edit_init(&loaded, large, sizeof large));
    size_t capacity = loaded.text.cap;
    REQUIRE(!edit_replace(&loaded, "中😀", 1));
    REQUIRE(loaded.text.cap == capacity && loaded.text.len == sizeof large + 7);
    REQUIRE(!memcmp(loaded.text.data, "中😀", 7) && !loaded.text.data[loaded.text.len]);
    REQUIRE(!edit_history(&loaded, 0) && loaded.text.len == sizeof large);
    REQUIRE(!memcmp(loaded.text.data, large, sizeof large));
    edit_free(&loaded);
    REQUIRE(!checkpoint_test());
    REQUIRE(!navigation());
    static const struct {
        const char *bytes, *plain;
        xie_eol style;
    } endings[] = {{"\xef\xbb\xbf"
                    "a\nb\n",
                    "a\nb\n", XIE_EOL_LF},
                   {"a\r\nb\nc\n", "a\nb\nc\n", XIE_EOL_LF},
                   {"a\nb\r\n", "a\nb\n", XIE_EOL_LF},
                   {"a\r\nb\n", "a\nb\n", XIE_EOL_CRLF},
                   {"x\r\r\ny\r\nz\n", "x\r\ny\nz\n", XIE_EOL_CRLF},
                   {"\xef\xbb\xbf", "", XIE_EOL_LF}};
    for (size_t i = 0; i < sizeof endings / sizeof *endings; i++) {
        Edit sample;
        REQUIRE(!edit_init(&sample, endings[i].bytes, strlen(endings[i].bytes)));
        REQUIRE(sample.eol == endings[i].style && !strcmp(sample.text.data, endings[i].plain));
        edit_free(&sample);
    }
    Edit e;
    REQUIRE(edit_init(&e, "\xc0\xaf", 2) < 0);
    REQUIRE(edit_init(&e, "a\0b", 3) < 0);
    const char raw[] = "\xef\xbb\xbf中\n文\r\n😀\r\n";
    REQUIRE(!edit_init(&e, raw, sizeof(raw) - 1));
    REQUIRE(e.bom && e.eol == XIE_EOL_CRLF && !strcmp(e.text.data, "中\n文\n😀\n"));
    REQUIRE(edit_step(&e, 0, 1) == 3 && edit_step(&e, 12, 0) == 8);
    edit_move(&e, 10, 0);
    REQUIRE(e.caret == 8);
    edit_move(&e, 4, 1);
    REQUIRE(!edit_replace(&e, "字\r\n", 10));
    REQUIRE(!strcmp(e.text.data, "中\n字\n😀\n") && e.caret == 8 && e.anchor == 8);
    REQUIRE(!xie_undo_clean(&e.history));
    REQUIRE(!edit_history(&e, 0) && xie_undo_clean(&e.history));
    REQUIRE(!strcmp(e.text.data, "中\n文\n😀\n"));
    REQUIRE(!edit_history(&e, 1) && !strcmp(e.text.data, "中\n字\n😀\n"));
    REQUIRE(!edit_erase(&e, 1, 20) && !strcmp(e.text.data, "中\n字\n\n"));
    REQUIRE(!edit_erase(&e, 0, 21) && !strcmp(e.text.data, "中\n字\n"));
    xie_buffer encoded = {0};
    REQUIRE(!edit_encode(&e, &encoded));
    REQUIRE(!strcmp(encoded.data, "\xef\xbb\xbf中\r\n字\r\n"));
    xie_buf_free(&encoded);
    edit_free(&e);

    REQUIRE(!edit_init(&e, "", 0));
    REQUIRE(!edit_replace(&e, "a中a中", 0));
    REQUIRE(edit_find(&e, "中", 0) && e.anchor == 1 && e.caret == 4);
    REQUIRE(edit_find(&e, "中", 1) && e.anchor == 5 && e.caret == 8);
    REQUIRE(!edit_find(&e, "missing", 0) && e.caret == 8);
    REQUIRE(!edit_replace(&e, "", 5) && !strcmp(e.text.data, "a中a"));
    edit_free(&e);
    const char list[] = "甲\n- 乙\n末";
    REQUIRE(!edit_init(&e, list, sizeof list - 1));
    edit_move(&e, 10, 0);
    edit_move(&e, 0, 1);
    REQUIRE(!edit_indent(&e, 0, 10) && !strcmp(e.text.data, "    甲\n    - 乙\n末"));
    REQUIRE(e.anchor == 18 && !e.caret && e.history.count == 1);
    REQUIRE(!edit_indent(&e, 1, 11) && !strcmp(e.text.data, list));
    REQUIRE(e.anchor == 10 && !e.caret && e.history.count == 2);
    REQUIRE(!edit_history(&e, 0) && !strcmp(e.text.data, "    甲\n    - 乙\n末"));
    REQUIRE(!edit_history(&e, 0) && !strcmp(e.text.data, list));
    edit_free(&e);
    REQUIRE(!edit_init(&e, "\t中\n  文", 10));
    edit_move(&e, 1, 0);
    edit_move(&e, 6, 1);
    REQUIRE(!edit_indent(&e, 1, 12) && !strcmp(e.text.data, "中\n文"));
    REQUIRE(!e.anchor && e.caret == 4);
    REQUIRE(!edit_indent(&e, 1, 13) && e.history.count == 1);
    edit_free(&e);
    REQUIRE(!edit_init(&e, "   ", 3));
    edit_move(&e, 2, 0);
    REQUIRE(!edit_indent(&e, 1, 14) && !e.text.len && !e.anchor && !e.caret);
    REQUIRE(!edit_indent(&e, 0, 15) && !strcmp(e.text.data, "    "));
    edit_free(&e);
    const char words[] = "a_b9  中文，😀\n  café!";
    REQUIRE(!edit_init(&e, words, sizeof words - 1));
    REQUIRE(edit_boundary(&e, EDIT_WORD, 1) == 6);
    edit_move(&e, 6, 0);
    REQUIRE(edit_boundary(&e, EDIT_WORD, 0) == 0 && edit_boundary(&e, EDIT_WORD, 1) == 9);
    edit_move(&e, 12, 0);
    REQUIRE(edit_boundary(&e, EDIT_WORD, 1) == 15);
    REQUIRE(edit_boundary(&e, EDIT_LINE, 1) == 19);
    REQUIRE(!edit_erase_unit(&e, EDIT_WORD, 0, 101) &&
            !strcmp(e.text.data, "a_b9  中，😀\n  café!"));
    REQUIRE(!edit_erase_unit(&e, EDIT_WORD, 0, 102) && e.history.count == 2);
    REQUIRE(!edit_history(&e, 0) && e.caret == 9 && !strcmp(e.text.data, "a_b9  中，😀\n  café!"));
    REQUIRE(!edit_history(&e, 0) && !strcmp(e.text.data, words));
    edit_move(&e, 15, 0);
    REQUIRE(!edit_erase_unit(&e, EDIT_WORD, 1, 103) &&
            !strcmp(e.text.data, "a_b9  中文，\n  café!"));
    REQUIRE(!edit_history(&e, 0));
    edit_move(&e, 19, 0);
    REQUIRE(!edit_erase_unit(&e, EDIT_LINE, 1, 104) && !strcmp(e.text.data, words));
    REQUIRE(!edit_erase_unit(&e, EDIT_WORD, 1, 105) &&
            !strcmp(e.text.data, "a_b9  中文，😀  café!"));
    REQUIRE(!edit_history(&e, 0));
    edit_move(&e, 20, 0);
    REQUIRE(edit_boundary(&e, EDIT_LINE, 0) == 20);
    REQUIRE(!edit_erase_unit(&e, EDIT_WORD, 1, 106) && !strcmp(e.text.data, "a_b9  中文，😀\n!"));
    REQUIRE(!edit_history(&e, 0));
    edit_move(&e, 22, 0);
    REQUIRE(!edit_erase_unit(&e, EDIT_LINE, 1, 107) && !strcmp(e.text.data, "a_b9  中文，😀\n  "));
    REQUIRE(!edit_history(&e, 0));
    edit_move(&e, 12, 0);
    edit_move(&e, 9, 1);
    REQUIRE(!edit_erase_unit(&e, EDIT_LINE, 0, 108) &&
            !strcmp(e.text.data, "a_b9  中，😀\n  café!"));
    REQUIRE(!edit_history(&e, 0));
    edit_move(&e, 0, 0);
    REQUIRE(!edit_erase_unit(&e, EDIT_WORD, 0, 109) && xie_undo_clean(&e.history));
    edit_free(&e);
    return 0;
}
