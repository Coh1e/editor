#include "core/view.h"
#include "core/cell.h"
#include "core/math_text.h"

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define REQUIRE(expr)                                                                              \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                     \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static int visible(const ViewLine *line, const char *expected)
{
    return line->length == strlen(expected) && !memcmp(line->data, expected, line->length);
}

static int html_table_test(void)
{
    const char *src = "<TABLE>\n<thead><tr><th align='right'>序号</th><th>任务</th></tr></thead>\n"
                      "<tbody><tr><td>12<br>34</td>\n<td>[[计划|明天]]</td></tr>"
                      "<tr><td></td><td><b>done</b></td></tr></tbody>\n</TABLE>\nafter\n"
                      "<table><tr><td colspan='2'>raw</td></tr></table>\n"
                      "~~~\n<table><tr><td>raw</td></tr></table>\n~~~";
    Edit e;
    View v = {0};
    REQUIRE(!edit_init(&e, src, strlen(src)) && !view_build(&v, &e, VIEW_PREVIEW));
    REQUIRE(v.count == 9 && v.source_count == 10);
    REQUIRE(view_line_target(&v, &e, "") == SIZE_MAX &&
            view_line_target(&v, &e, " -1") == SIZE_MAX);
    REQUIRE(view_line_target(&v, &e, "+2") == SIZE_MAX &&
            view_line_target(&v, &e, "2 ") == SIZE_MAX);
    REQUIRE(view_line_target(&v, &e, "999999999999999999999999x") == SIZE_MAX);
    REQUIRE(!view_line_target(&v, &e, "0") &&
            view_line_target(&v, &e, "002") == strlen("<TABLE>\n"));
    REQUIRE(view_line_target(&v, &e, "999999999999999999999999") == strlen(src) - 3);
    REQUIRE(view_center_first(30, 10, 17) == 12 && view_center_first(30, 10, 29) == 20);
    REQUIRE(!view_center_first(4, 10, 3) && !view_center_first(30, 9, 2));
    REQUIRE(view_progress(0, 0) == 0 && view_progress(1, 0) == 100);
    REQUIRE(view_progress(3, 0) == 0 && view_progress(3, 1) == 50 && view_progress(3, 2) == 100);
    REQUIRE(view_progress(4, 2) == 66 && view_progress(SIZE_MAX, SIZE_MAX - 2) == 99);
    TableEdit draft = {0};
    REQUIRE(!cell_begin(&draft, &v.lines[0], &e, NULL));
    REQUIRE(v.lines[0].columns == 2 && v.lines[1].separator &&
            v.lines[1].cells[0].align == XIE_ALIGN_RIGHT);
    REQUIRE(v.lines[2].number == 3 && v.lines[3].number == 4 && v.lines[4].number == 6);
    REQUIRE(visible(&v.lines[2], "12\n34 明天") && v.lines[2].rich.nlinks == 1);
    size_t label = (size_t)(strstr(src, "明天") - src);
    REQUIRE(view_source(&v.lines[2], 6) == label && view_visible(&v.lines[2], label) == 6);
    REQUIRE(v.lines[3].rich.nruns == 1 && v.lines[3].cells[0].right == 0);
    REQUIRE(view_table_rows(&v, 0, 3) == 3 && v.lines[3].table_offset == 2);
    TableWindow tiny = view_table_window(&v, 0, 3, 1), normal = view_table_window(&v, 0, 3, 2);
    REQUIRE(!tiny.pinned && tiny.rows == 4 && tiny.page == 1);
    REQUIRE(normal.pinned == 1 && normal.rows == 3 && normal.page == 1);
    size_t part = 0;
    REQUIRE(view_table_line(&v, 0, 3, tiny, &part) == 0 && !part);
    part = 2;
    REQUIRE(view_table_line(&v, 0, 3, tiny, &part) == 2 && part == 1);
    part = 2;
    REQUIRE(view_table_line(&v, 0, 3, normal, &part) == 3 && !part);
    REQUIRE(visible(&v.lines[4], "after") && !v.lines[5].columns && !v.lines[7].columns);
    const char *at = src;
    for (size_t i = 1; i <= 10; i++) {
        REQUIRE(view_line_start(&v, &e, i) == (size_t)(at - src));
        if (i < 10) at = strchr(at, '\n') + 1;
    }
    edit_move(&e, strlen(src), 0);
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID) && v.lines[0].columns == 2);
    edit_move(&e, label, 0);
    REQUIRE(view_moved(&v, &e) && !view_build(&v, &e, VIEW_HYBRID));
    REQUIRE(v.count == 10 && v.lines[0].expanded && v.lines[4].expanded && !v.lines[0].columns);
    edit_move(&e, strlen(src), 0);
    REQUIRE(view_moved(&v, &e) && !view_build(&v, &e, VIEW_HYBRID) && v.lines[0].columns == 2);
    REQUIRE(!view_build(&v, &e, VIEW_SOURCE) && v.count == 10 && visible(v.lines, "<TABLE>"));
    REQUIRE(!strcmp(src, e.text.data) && !e.history.count);
    view_free(&v);
    edit_free(&e);
    return 0;
}

static int folds_test(void)
{
    const char *src =
        "<details>\n<summary>**标题**</summary>\n<details open><summary>B</summary>\n"
        "secret\n</details>\n</details>\n~~~\n<details>\nx\n</details>\n~~~\n<details>\ny";
    Edit e;
    Folds f = {0};
    View v = {.folds = &f};
    REQUIRE(!edit_init(&e, src, strlen(src)));
    REQUIRE(!view_build(&v, &e, VIEW_PREVIEW) && v.count == 13);
    REQUIRE(visible(v.lines, "标题") && v.lines[0].marker == MARK_CLOSED);
    REQUIRE(view_source(v.lines, 0) == (size_t)(strstr(src, "标题") - src));
    REQUIRE(v.lines[3].hidden && !v.lines[8].hidden && !v.lines[12].hidden);
    REQUIRE(!view_toggle(&v, v.lines + 7) && view_toggle(&v, v.lines));
    REQUIRE(!view_build(&v, &e, VIEW_PREVIEW) && v.lines[2].marker == MARK_OPEN);
    REQUIRE(!v.lines[3].hidden && v.lines[1].hidden && v.lines[5].hidden);
    REQUIRE(view_toggle(&v, v.lines + 2) && !view_build(&v, &e, VIEW_PREVIEW) && v.lines[3].hidden);
    edit_move(&e, v.lines[3].start, 0);
    REQUIRE(view_moved(&v, &e) && !view_build(&v, &e, VIEW_PREVIEW) && !v.lines[3].hidden);
    REQUIRE(!view_build(&v, &e, VIEW_SOURCE) && visible(v.lines, "<details>") &&
            !v.lines[5].hidden);
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID) && !v.lines[1].hidden && !v.lines[3].hidden);
    REQUIRE(!strcmp(src, e.text.data) && !e.history.count);
    edit_move(&e, e.text.len, 0);
    REQUIRE(!edit_replace(&e, "!", 1) && !view_build(&v, &e, VIEW_PREVIEW));
    REQUIRE(!f.count && v.lines[0].marker == MARK_CLOSED && v.lines[3].hidden);
    view_free(&v);
    folds_free(&f);
    edit_free(&e);
    return 0;
}

static int html_test(void)
{
    Edit e;
    View v = {0};
    const char *src = "<b>粗<mark>体</mark></b>&amp;H<sub>2</sub>O<br />x<sup>10</sup>\n"
                      "<kbd>Ctrl+C</kbd> <u>under</u> <code>*raw*</code>\n"
                      "<script>alert(1)</script> <b>open\n"
                      "\x60<mark>literal</mark>\x60 \\<br>\n"
                      "<B>big</B><i>small</i><del>gone</del>\n"
                      "<iframe src='bad'></iframe>\n"
                      "<b>one<b>two</b>three</b>";
    REQUIRE(!edit_init(&e, src, strlen(src)));
    REQUIRE(!view_build(&v, &e, VIEW_PREVIEW) && v.count == 7);
    ViewLine *l = v.lines;
    REQUIRE(visible(l, "粗体&H₂O\nx¹⁰") && l->rich.overlapping);
    REQUIRE(l->rich.nruns == 4 && l->rich.runs[0].style == XIE_RUN_MARK);
    size_t at = (size_t)(strstr(src, "<br") - src), col = strlen("粗体&H₂O");
    REQUIRE(view_source(l, col) == at && view_visible(l, at + 3) == col);
    REQUIRE(view_source(l, col + 1) == at + 6 && view_visible(l, at + 6) == col + 1);
    REQUIRE(view_source(l, strlen("粗体&H")) == (size_t)(strstr(src, "2</sub>") - src));
    REQUIRE(visible(l + 1, "Ctrl+C under *raw*") && l[1].rich.nruns == 3);
    REQUIRE(l[1].rich.runs[0].style == XIE_RUN_KBD && l[1].rich.runs[1].style == XIE_RUN_UNDERLINE);
    REQUIRE(visible(l + 2, "<script>alert(1)</script> <b>open"));
    REQUIRE(visible(l + 3, "<mark>literal</mark> <br>"));
    REQUIRE(visible(l + 4, "bigsmallgone") && l[4].rich.nruns == 3);
    REQUIRE(visible(l + 5, "<iframe src='bad'></iframe>"));
    REQUIRE(visible(l + 6, "onetwothree"));
    edit_move(&e, at, 0);
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID) && v.lines[0].expanded);
    REQUIRE(v.lines[0].length == (size_t)(strchr(src, '\n') - src) &&
            !memcmp(v.lines[0].data, src, v.lines[0].length));
    view_free(&v);
    edit_free(&e);
    return 0;
}

static int ordered_lists(void)
{
    const char *src = "intro\n001. **中文**\n  12) [ ] 完成\n  13. [x]word\n1234567890. [ ] raw";
    Edit doc;
    View v = {0};
    REQUIRE(!edit_init(&doc, src, strlen(src)));
    REQUIRE(!view_build(&v, &doc, VIEW_HYBRID) && v.count == 5);
    REQUIRE(visible(v.lines + 1, "001. 中文") && v.lines[1].ordinal == 4 &&
            view_list_body(v.lines + 1) == 5);
    REQUIRE(view_source(v.lines + 1, 5) == (size_t)(strstr(src, "中文") - src));
    REQUIRE(v.lines[2].list_depth == 1 && v.lines[2].marker == MARK_TASK &&
            view_list_body(v.lines + 2) == 8);
    REQUIRE(visible(v.lines + 2, "12) [ ] 完成") && v.lines[2].ordinal == 3);
    REQUIRE(!v.lines[3].marker && !v.lines[4].ordinal && !v.lines[4].marker);
    REQUIRE(view_toggle_task(&v, v.lines + 2, &doc, 1) == 1 &&
            strstr(doc.text.data, "  12) [x] 完成"));
    REQUIRE(!edit_history(&doc, 0) && !strcmp(doc.text.data, src));
    REQUIRE(!view_build(&v, &doc, VIEW_SOURCE) && !v.lines[2].ordinal &&
            visible(v.lines + 2, "  12) [ ] 完成"));
    view_free(&v);
    edit_free(&doc);
    return 0;
}

static int nested_lists(void)
{
    const char *src = "intro\n- root\n  + child\n    * [ ] **中文**\n  + sibling\n- end\n\n"
                      "    - literal\n~~~\n- inside\n    + code\n~~~";
    View v = {0};
    Edit doc;
    REQUIRE(!edit_init(&doc, src, strlen(src)));
    edit_move(&doc, 0, 0);
    REQUIRE(!view_build(&v, &doc, VIEW_HYBRID) && v.count == 12);
    REQUIRE(v.lines[1].marker == MARK_BULLET && !v.lines[1].list_depth);
    REQUIRE(v.lines[2].marker == MARK_BULLET && v.lines[2].list_depth == 1);
    REQUIRE(v.lines[3].marker == MARK_TASK && v.lines[3].list_depth == 2 &&
            visible(v.lines + 3, "中文"));
    REQUIRE(view_source(v.lines + 3, 0) == (size_t)(strstr(src, "中文") - src));
    REQUIRE(v.lines[4].list_depth == 1 && !v.lines[5].list_depth);
    REQUIRE(!v.lines[7].marker && v.lines[7].kind == XIE_BLOCK_CODE &&
            visible(v.lines + 7, "- literal"));
    REQUIRE(view_source(v.lines + 7, 0) == v.lines[7].start + 4);
    REQUIRE(!v.lines[10].marker && visible(v.lines + 10, "    + code"));
    REQUIRE(view_toggle_task(&v, v.lines + 3, &doc, 1) == 1 &&
            strstr(doc.text.data, "    * [x] **中文**"));
    REQUIRE(!edit_history(&doc, 0) && !strcmp(doc.text.data, src));
    edit_move(&doc, (size_t)(strstr(src, "child") - src), 0);
    REQUIRE(!view_build(&v, &doc, VIEW_HYBRID) && v.lines[2].expanded && !v.lines[2].marker);
    REQUIRE(v.lines[3].list_depth == 2 && v.lines[3].marker == MARK_TASK);
    view_free(&v);
    edit_free(&doc);
    return 0;
}

static int tasks(void)
{
    const char *src = "中文\n- [ ] **first**\n  * [X]\tsecond\n+ [ ]\n- [x]word";
    Edit doc;
    View v = {0};
    REQUIRE(!edit_init(&doc, src, strlen(src)));
    edit_move(&doc, 6, 0);
    edit_move(&doc, 0, 1);
    REQUIRE(!view_build(&v, &doc, VIEW_HYBRID) && v.count == 5);
    REQUIRE(v.lines[1].marker == MARK_TASK && visible(v.lines + 1, "first"));
    REQUIRE(v.lines[2].marker == MARK_DONE && visible(v.lines + 2, "second"));
    REQUIRE(v.lines[3].marker == MARK_TASK && v.lines[4].marker == MARK_BULLET);
    REQUIRE(!view_toggle_task(&v, v.lines + 4, &doc, 10) && !doc.history.count);
    REQUIRE(view_toggle_task(&v, v.lines + 2, &doc, 11) == 1);
    REQUIRE(!strcmp(doc.text.data, "中文\n- [ ] **first**\n  * [ ]\tsecond\n+ [ ]\n- [x]word"));
    REQUIRE(doc.anchor == 6 && !doc.caret && doc.history.count == 1);
    REQUIRE(!edit_history(&doc, 0) && !strcmp(doc.text.data, src));
    REQUIRE(!view_build(&v, &doc, VIEW_HYBRID) && v.lines[2].expanded);
    REQUIRE(!view_toggle_task(&v, v.lines + 2, &doc, 12));
    REQUIRE(!view_build(&v, &doc, VIEW_PREVIEW) && v.lines[1].marker == MARK_TASK);
    REQUIRE(!view_toggle_task(&v, v.lines + 1, &doc, 13));
    REQUIRE(!view_build(&v, &doc, VIEW_SOURCE) && !view_toggle_task(&v, v.lines + 1, &doc, 14));
    REQUIRE(!strcmp(doc.text.data, src) && !doc.history.cursor);
    view_free(&v);
    edit_free(&doc);
    return 0;
}

static int highlights(void)
{
    const char *src = "a ==中文== b\n==**粗** 和 `x==y`==\n"
                      "a == b == c\n===x===\n\\==escaped==\n==open\n"
                      "==[label](abc)==\n`==raw==`";
    Edit doc;
    View v = {0};
    REQUIRE(!edit_init(&doc, src, strlen(src)));
    REQUIRE(!view_build(&v, &doc, VIEW_PREVIEW) && v.count == 8);
    ViewLine *l = v.lines;
    REQUIRE(visible(l, "a 中文 b") && l->rich.nruns == 1);
    REQUIRE(l->rich.runs[0].style == XIE_RUN_MARK && l->rich.runs[0].start == 2 &&
            l->rich.runs[0].len == 6);
    REQUIRE(view_source(l, 2) == 4 && view_visible(l, 7) == 5 && view_source(l, 8) == 12);
    REQUIRE(visible(l + 1, "粗 和 x==y") && l[1].rich.overlapping && l[1].rich.nruns == 3);
    REQUIRE(visible(l + 2, "a == b == c") && visible(l + 3, "===x==="));
    REQUIRE(visible(l + 4, "==escaped==") && visible(l + 5, "==open"));
    REQUIRE(visible(l + 6, "label") && l[6].rich.nlinks == 1 && l[6].rich.links[0].target == 10);
    REQUIRE(visible(l + 7, "==raw==") && l[7].rich.nruns == 1 &&
            l[7].rich.runs[0].style == XIE_RUN_CODE);
    REQUIRE(!view_build(&v, &doc, VIEW_HYBRID) && visible(v.lines, "a ==中文== b"));
    view_free(&v);
    edit_free(&doc);
    return 0;
}

static int callouts(void)
{
    const char *src = "> [!WARNING] **注意** [x](y)\n> 内容\n\n[!TIP]\n\n> [!TIP](url)";
    Edit doc;
    View v = {0};
    REQUIRE(!edit_init(&doc, src, strlen(src)));
    REQUIRE(!view_build(&v, &doc, VIEW_PREVIEW) && v.count == 6);
    REQUIRE(visible(v.lines, "WARNING 注意 x") && v.lines[0].rich.nruns >= 3);
    REQUIRE(v.lines[0].rich.runs[0].style & XIE_RUN_CALLOUT);
    REQUIRE(view_source(v.lines, 0) == 4 && view_source(v.lines, 7) == 12);
    REQUIRE(visible(v.lines + 1, "内容") && visible(v.lines + 3, "[!TIP]"));
    REQUIRE(visible(v.lines + 5, "!TIP") && v.lines[5].rich.nlinks == 1);
    REQUIRE(!view_build(&v, &doc, VIEW_HYBRID) && visible(v.lines, "> [!WARNING] **注意** [x](y)"));
    InlineView raw = {0};
    REQUIRE(!inline_build(&raw, v.lines->data, v.lines->length));
    REQUIRE(raw.nlinks == 1 && raw.links[0].start == (size_t)(strstr(src, "[x]") - src));
    inline_free(&raw);
    view_free(&v);
    edit_free(&doc);
    return 0;
}

static int footnotes(void)
{
    const char *src = "`[^甲]`\\\\\n~~~md\n[^甲]: sample\n~~~\n"
                      "正文[^甲] [next](a) [^lost]\n\n  [^甲]: 说明\n[^甲]: duplicate";
    Edit doc;
    View v = {0};
    REQUIRE(!edit_init(&doc, src, strlen(src)));
    REQUIRE(!view_build(&v, &doc, VIEW_PREVIEW) && v.count == 8);
    REQUIRE(!v.lines[0].rich.nlinks && !v.lines[2].rich.nlinks);
    ViewLine *line = &v.lines[4];
    REQUIRE(visible(line, "正文[甲] next [lost]") && line->rich.nlinks == 3);
    ViewLink first = line->rich.links[0];
    REQUIRE(first.footnote && !line->rich.links[1].footnote);
    size_t ref = line->base + first.start, at = 0;
    size_t def = (size_t)(strstr(src, "[^甲]: 说明") - src);
    REQUIRE(view_source(line, first.label + 1) == ref + 2);
    REQUIRE(view_footnote(&doc, ref, &at) && at == def);
    REQUIRE(view_footnote(&doc, def, &at) && at == ref);
    REQUIRE(!view_footnote(&doc, line->base + line->rich.links[2].start, &at));
    view_free(&v);
    edit_free(&doc);
    return 0;
}

static int table_draft(void)
{
    const char *src = "| A | B |\n| --- | --- |\n| 甲 | [[x|乙]] |";
    Edit e;
    View v = {0};
    TableEdit t = {0};
    REQUIRE(!edit_init(&e, src, strlen(src)));
    edit_move(&e, strlen(src) - 3, 0);
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID) && v.count == 3);
    REQUIRE(cell_begin(&t, &v.lines[2], &e, NULL) && t.row == 2 && t.col == 1);
    REQUIRE(!strcmp(t.field.text.data, "[[x|乙]]"));
    REQUIRE(!edit_replace(&t.field, "bad|split", 1) && !cell_move(&t, 1, 0));
    REQUIRE(!cell_commit(&t, &e, 2) && !strcmp(e.text.data, src));
    REQUIRE(!edit_history(&t.field, 0) && cell_structure(&t, ROW_ADD));
    REQUIRE(t.row == 3 && cell_structure(&t, COLUMN_ADD) && t.col == 2);
    REQUIRE(!edit_replace(&t.field, "新\\|值", 3) && !strcmp(e.text.data, src));
    REQUIRE(cell_commit(&t, &e, 4) && strstr(e.text.data, "新\\|值") &&
            strstr(e.text.data, "[[x|乙]]"));
    REQUIRE(!edit_history(&e, 0) && !strcmp(e.text.data, src));
    cell_free(&t);
    view_free(&v);
    edit_free(&e);
    return 0;
}

static int math_fence_test(void)
{
    const char *example = "\\newcommand{\\pair}[2]{(#1,#2)}\r\n\n";
    REQUIRE(math_definitions_only(example, strlen(example)));
    const char *mixed = "\\newcommand{\\a}{1}\n\\a + 2";
    REQUIRE(!math_definitions_only(mixed, strlen(mixed)));
    REQUIRE(!math_definitions_only(example, strlen(example) - 4));
    REQUIRE(!math_definitions_only(" \n", 2));
    const char *src = "```MATH caption\n  a +\n b \n```\n"
                      "~~~tex\n$$x$$\n~~~\n"
                      "~~~mathematics\nx\n~~~\n"
                      "~~~tex\n  \\newcommand{\\pair}[2]{(#1,#2)}\n\n\\newcommand{\\p}{x}\n~~~\n"
                      "~~~latex\nx";
    Edit doc;
    View v = {0};
    REQUIRE(!edit_init(&doc, src, strlen(src)));
    REQUIRE(!view_build(&v, &doc, VIEW_PREVIEW) && v.count == 17);
    const char *body = NULL;
    size_t n = 0, last = 0;
    REQUIRE(view_math_fence(&v, doc.text.data, 0, &last, &body, &n));
    REQUIRE(last == 3 && n == strlen("a +\n b") && !memcmp(body, "a +\n b", n));
    for (size_t i = 1; i < v.count; i++)
        REQUIRE(!view_math_fence(&v, doc.text.data, i, &last, &body, &n));
    REQUIRE(!view_build(&v, &doc, VIEW_SOURCE));
    REQUIRE(!view_math_fence(&v, doc.text.data, 0, &last, &body, &n));
    edit_move(&doc, doc.text.len, 1);
    REQUIRE(!edit_replace(&doc,
                          "~~~Mermaid\tcaption\n  A --> B\n~~~\n"
                          "~~~mermaidX\nx\n~~~\n~~~mermaid\ny",
                          1));
    REQUIRE(!view_build(&v, &doc, VIEW_PREVIEW) && v.count == 8);
    REQUIRE(view_mermaid_fence(&v, doc.text.data, 0, &last, &body, &n));
    REQUIRE(last == 2 && n == strlen("  A --> B\n") && !memcmp(body, "  A --> B\n", n));
    for (size_t i = 1; i < v.count; i++)
        REQUIRE(!view_mermaid_fence(&v, doc.text.data, i, &last, &body, &n));
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    REQUIRE(!edit_replace(&doc,
                          "````md\n```mermaid\nA --> B\n```\n# example\n`````\n# real\n"
                          "~~~~math\nx\n~~~",
                          2));
    REQUIRE(!view_build(&v, &doc, VIEW_PREVIEW) && v.count == 10);
    REQUIRE(visible(&v.lines[3], "```") && v.lines[4].kind == XIE_BLOCK_CODE &&
            v.lines[4].range_start == 0 && visible(&v.lines[5], "") &&
            v.lines[6].kind == XIE_BLOCK_HEADING);
    REQUIRE(!view_mermaid_fence(&v, doc.text.data, 1, &last, &body, &n));
    REQUIRE(!view_math_fence(&v, doc.text.data, 7, &last, &body, &n) &&
            visible(&v.lines[9], "~~~"));
    edit_move(&doc, doc.text.len, 0);
    REQUIRE(!edit_replace(&doc, "~", 3) && !view_build(&v, &doc, VIEW_PREVIEW));
    REQUIRE(view_math_fence(&v, doc.text.data, 7, &last, &body, &n) && last == 9 && n == 1 &&
            *body == 'x');
    view_free(&v);
    edit_free(&doc);
    return 0;
}

static int indented_code_test(void)
{
    const char *src = "    # 标题\n    A|B\n    -|-\n    [foo](bad)\n\n\t  more\n===\n\n"
                      "正文\n    续行\n\n    代码\n```\n    内容\n```\n";
    Edit e;
    View v = {0};
    REQUIRE(!edit_init(&e, src, strlen(src)));
    REQUIRE(!view_build(&v, &e, VIEW_PREVIEW) && v.count == 16);
    for (size_t i = 0; i < 6; i++)
        REQUIRE(v.lines[i].kind == XIE_BLOCK_CODE && !v.lines[i].level && !v.lines[i].range_start &&
                v.lines[i].range_end == v.lines[5].end);
    REQUIRE(visible(v.lines, "# 标题") && view_source(v.lines, 0) == 4);
    REQUIRE(visible(&v.lines[3], "[foo](bad)") && visible(&v.lines[5], "  more"));
    REQUIRE(v.lines[6].kind == XIE_BLOCK_PARAGRAPH && visible(&v.lines[6], "==="));
    REQUIRE(v.lines[9].kind == XIE_BLOCK_PARAGRAPH && v.lines[10].kind == XIE_BLOCK_BLANK);
    REQUIRE(v.lines[11].range_end == v.lines[11].end && visible(&v.lines[13], "    内容"));
    edit_move(&e, v.lines[3].start + 5, 0);
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID) && v.lines[5].expanded &&
            visible(v.lines, "    # 标题"));
    REQUIRE(!v.lines[6].expanded && !v.lines[11].expanded);
    view_free(&v);
    edit_free(&e);
    return 0;
}

static int delimiter_test(void)
{
    const char *src = "|甲|乙|\n|-:|:-:|\n|1|2|";
    Edit e;
    View v = {0};
    TableEdit t = {0};
    REQUIRE(!edit_init(&e, src, strlen(src)));
    edit_move(&e, strlen(src) - 4, 0);
    REQUIRE(!view_build(&v, &e, VIEW_PREVIEW) && v.count == 3);
    REQUIRE(v.lines[1].separator && v.lines[1].columns == 2 && v.lines[2].columns == 2);
    REQUIRE(v.lines[1].cells[0].align == XIE_ALIGN_RIGHT &&
            v.lines[1].cells[1].align == XIE_ALIGN_CENTER);
    REQUIRE(cell_begin(&t, &v.lines[2], &e, NULL) && t.col == 0 &&
            cell_structure(&t, COLUMN_ALIGN));
    REQUIRE(cell_commit(&t, &e, 1) && strstr(e.text.data, ":---|:-:"));
    REQUIRE(!edit_history(&e, 0) && !strcmp(e.text.data, src));
    cell_free(&t);
    view_free(&v);
    edit_free(&e);

    static const struct {
        const char *text;
        int table;
    } cases[] = {
        {"A|B\n-|-\nx|y", 1},       {"A|B\n:-- | -:\nx|y", 1},    {"A|B\n   :-- | -:\nx|y", 1},
        {"A|B\n|---|---|\nx|y", 1}, {"A|B\n--- | :\nx|y", 0},     {"A|B\n--- || ---\nx|y", 0},
        {"A|B\n|::---|-|\nx|y", 0}, {"A|B\n|-- -|-|\nx|y", 0},    {"A|B\n|\nx|y", 0},
        {"A|B\n---\nx|y", 0},       {"A|B\n    ---|---\nx|y", 0}, {"A|B\n\t---|---\nx|y", 0},
        {"A|B\ntext|more\nx|y", 0}, {"AB\n---|---\nx|y", 0}};
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        REQUIRE(!edit_init(&e, cases[i].text, strlen(cases[i].text)));
        REQUIRE(!view_build(&v, &e, VIEW_PREVIEW) && v.count == 3);
        REQUIRE(!!v.lines[1].separator == cases[i].table);
        if (cases[i].table) REQUIRE(v.lines[2].kind == XIE_BLOCK_TABLE);
        if (!strcmp(cases[i].text, "A|B\n---\nx|y"))
            REQUIRE(v.lines[0].level == 2 && v.lines[1].hidden);
        view_free(&v);
        edit_free(&e);
    }
    return 0;
}

static int setext_test(void)
{
    const char *src = "**标题**\n  === \n内容\n第二行\n---\n\n---\n\n~~~md\n示例\n===\n~~~\n尾";
    Edit e;
    View v = {0};
    REQUIRE(!edit_init(&e, src, strlen(src)));
    REQUIRE(!view_build(&v, &e, VIEW_PREVIEW) && v.count == 13 && v.source_count == 13);
    REQUIRE(v.lines[0].level == 1 && visible(v.lines, "标题") && v.lines[1].hidden);
    REQUIRE(view_source(&v.lines[0], 0) == 2 && view_line_start(&v, &e, 2) == strlen("**标题**\n"));
    REQUIRE(v.lines[2].level == 2 && v.lines[3].level == 2 && v.lines[4].hidden &&
            v.lines[2].range_end == v.lines[4].end && v.lines[4].range_start == v.lines[2].start);
    REQUIRE(v.lines[6].kind == XIE_BLOCK_HR && !v.lines[6].hidden);
    REQUIRE(v.lines[9].kind == XIE_BLOCK_CODE && visible(&v.lines[10], "===") &&
            !v.lines[10].hidden);
    edit_move(&e, v.lines[4].start + 1, 0);
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID) && v.lines[1].hidden && v.lines[2].expanded &&
            v.lines[3].expanded && !v.lines[4].hidden && visible(&v.lines[4], "---"));
    edit_move(&e, e.text.len, 0);
    REQUIRE(view_moved(&v, &e) && !view_build(&v, &e, VIEW_HYBRID) && v.lines[4].hidden);
    REQUIRE(!view_build(&v, &e, VIEW_SOURCE) && !v.lines[1].hidden &&
            visible(&v.lines[1], "  === "));
    view_free(&v);
    edit_free(&e);
    return 0;
}

static int anchor_hit_test(void)
{
    const char *text = "intro\n[here](#target) [file](doc.md#target) [web](https://example.org)"
                       " [empty](#) [^1] [[#target|local]]\n# Target";
    View view = {0};
    Edit doc;
    REQUIRE(!edit_init(&doc, text, strlen(text)) && !view_build(&view, &doc, VIEW_PREVIEW));
    REQUIRE(view.count == 3 && view.lines[1].rich.nlinks == 6);
    const ViewLine *line = &view.lines[1];
    REQUIRE(view_anchor_hit(line, &doc, strstr(text, "here") - text));
    REQUIRE(view_anchor_hit(line, &doc, strstr(text, "local") - text));
    REQUIRE(!view_anchor_hit(line, &doc, strstr(text, "file") - text));
    REQUIRE(!view_anchor_hit(line, &doc, strstr(text, "web") - text));
    REQUIRE(!view_anchor_hit(line, &doc, strstr(text, "empty") - text));
    REQUIRE(!view_anchor_hit(line, &doc, strstr(text, "^1") - text));
    REQUIRE(!view_anchor_hit(line, &doc, SIZE_MAX));
    view_free(&view);
    edit_free(&doc);
    return 0;
}

int main(void)
{
    REQUIRE(!anchor_hit_test());
    REQUIRE(!indented_code_test());
    REQUIRE(!delimiter_test());
    REQUIRE(!setext_test());
    REQUIRE(!math_fence_test());
    REQUIRE(!table_draft());
    REQUIRE(!ordered_lists());
    REQUIRE(!nested_lists());
    REQUIRE(!tasks());
    REQUIRE(!highlights());
    REQUIRE(!callouts());
    REQUIRE(!footnotes());

    REQUIRE(!html_table_test());
    REQUIRE(!folds_test());
    REQUIRE(!html_test());
    const char *src = "# Title\n- [x] **中文**\n- [[计划#目标|明天]]\n- [label](hidden.md) tail\n"
                      "\n> one\n> two\n\n```c\n**raw**\n```\n\n|a|b|\n|---|---|\n|1|2|\n";
    Edit e;
    View v = {0};
    REQUIRE(!edit_init(&e, src, strlen(src)));
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID));
    REQUIRE(v.count == 16 && v.lines[0].expanded && visible(&v.lines[0], "# Title"));
    REQUIRE(visible(&v.lines[1], "中文") && v.lines[1].marker == MARK_DONE);
    REQUIRE(visible(&v.lines[2], "明天") && v.lines[2].rich.nlinks == 1);
    REQUIRE(visible(&v.lines[3], "label tail") && v.lines[3].rich.nlinks == 1);
    REQUIRE(visible(&v.lines[9], "**raw**") && !v.lines[9].rich.nruns);
    size_t alias = (size_t)(strstr(src, "明天") - src);
    REQUIRE(view_source(&v.lines[2], 0) == alias && view_visible(&v.lines[2], alias + 3) == 3);
    size_t target = (size_t)(strstr(src, "hidden") - src);
    size_t left, right;
    view_selection(&v.lines[3], target, target + 6, &left, &right);
    REQUIRE(left == 0 && right == 5);
    unsigned char *mask = NULL;
    size_t capacity = 0;
    REQUIRE(view_matches(&e, &v.lines[3], "hidden", 6, &mask, &capacity));
    REQUIRE(mask && capacity >= v.lines[3].length && v.lines[3].length > 5 &&
            !memcmp(mask, "\1\1\1\1\1\0", 6));
    REQUIRE(!view_matches(&e, &v.lines[3], "absent", 6, &mask, &capacity));
    REQUIRE(!view_matches(&e, &v.lines[3], "", 0, &mask, &capacity));
    REQUIRE(view_matches(&e, &v.lines[3], "tail\n", 5, &mask, &capacity));
    REQUIRE(!mask[0] && mask[v.lines[3].length - 1]);
    free(mask);
    edit_move(&e, alias, 0);
    REQUIRE(view_moved(&v, &e));
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID));
    REQUIRE(!v.lines[1].expanded && v.lines[2].expanded && !v.lines[3].expanded);
    REQUIRE(visible(&v.lines[2], "- [[计划#目标|明天]]"));
    edit_move(&e, alias + 3, 0);
    REQUIRE(!view_moved(&v, &e));
    edit_move(&e, target, 1);
    REQUIRE(view_moved(&v, &e) && !view_build(&v, &e, VIEW_HYBRID));
    REQUIRE(v.lines[2].expanded && v.lines[3].expanded && !v.lines[1].expanded);
    edit_move(&e, v.lines[6].start, 0);
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID));
    REQUIRE(v.lines[5].expanded && v.lines[6].expanded && !v.lines[3].expanded);
    edit_move(&e, v.lines[9].start, 0);
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID));
    REQUIRE(v.lines[8].expanded && v.lines[9].expanded && v.lines[10].expanded);
    edit_move(&e, v.lines[14].start, 0);
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID));
    REQUIRE(v.lines[12].expanded && v.lines[13].expanded && v.lines[14].expanded);
    REQUIRE(!view_build(&v, &e, VIEW_SOURCE));
    REQUIRE(visible(&v.lines[0], "# Title") && visible(&v.lines[3], "- [label](hidden.md) tail"));
    REQUIRE(!view_build(&v, &e, VIEW_PREVIEW));
    REQUIRE(visible(&v.lines[0], "Title") && !v.lines[14].expanded);
    REQUIRE(!strcmp(e.text.data, src) && xie_undo_clean(&e.history) && !e.history.count);
    REQUIRE(v.lines[12].columns == 2 && v.lines[13].separator && v.lines[14].columns == 2);
    edit_move(&e, 0, 0);
    edit_move(&e, e.text.len, 1);
    const char *table = "|任务|状态|费用|\n|:---|:---:|---:|\n|[[计划|周末]]|甲\\|乙|32|";
    REQUIRE(!edit_replace(&e, table, 10) && !view_build(&v, &e, VIEW_PREVIEW));
    REQUIRE(v.count == 3 && v.lines[2].columns == 3 && v.lines[1].separator);
    REQUIRE(v.lines[1].cells[1].align == XIE_ALIGN_CENTER &&
            v.lines[1].cells[2].align == XIE_ALIGN_RIGHT);
    REQUIRE(view_source(&v.lines[2], v.lines[2].cells[0].left) ==
            (size_t)(strstr(table, "周末") - table));
    REQUIRE(v.lines[2].cells[1].right - v.lines[2].cells[1].left == strlen("甲|乙"));
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID) && v.lines[0].expanded && !v.lines[2].columns);
    edit_move(&e, 0, 0);
    edit_move(&e, e.text.len, 1);
    const char *code =
        "---\n# hidden\ntitle: **raw**\n---\n```c\nint n;\n```\n~~~py\npass\n~~~\n# after";
    REQUIRE(!edit_replace(&e, code, 12) && !view_build(&v, &e, VIEW_PREVIEW));
    REQUIRE(v.count == 11 && v.lines[1].frontmatter && v.lines[1].kind == XIE_BLOCK_CODE);
    REQUIRE(visible(&v.lines[2], "title: **raw**") && visible(&v.lines[10], "after"));
    REQUIRE(v.lines[4].range_end < v.lines[7].range_start && visible(&v.lines[7], "py"));
    edit_move(&e, v.lines[5].start, 0);
    REQUIRE(!view_build(&v, &e, VIEW_HYBRID) && v.lines[4].expanded && !v.lines[7].expanded);
    REQUIRE(!view_build(&v, &e, VIEW_SOURCE) && v.lines[8].kind == XIE_BLOCK_CODE &&
            visible(&v.lines[7], "~~~py") && visible(&v.lines[10], "# after"));
    view_free(&v);
    edit_free(&e);
    return 0;
}
