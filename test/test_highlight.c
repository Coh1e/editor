#include "app/highlight.h"
#include "app/theme.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                     \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

int main(void)
{
    const char *a = "~~~c\nint an_int;\n~~~";
    const char *b = "~~~py\n# 备注\n~~~\n~~~unknown\nreturn\n~~~";
    Edit first, second;
    Highlight h = {0};
    View view = {0};
    CHECK(SDL_Init(0));
    CHECK(!edit_init(&first, a, strlen(a)) && !edit_init(&second, b, strlen(b)));
    CHECK(!view_build(&view, &first, VIEW_SOURCE));
    CHECK(highlight_build(&h, &view, first.text.data) && h.active && h.thread);
    CHECK(!highlight_line(&h, 1));
    /* Change the document before collecting the first worker's result. */
    CHECK(!view_build(&view, &second, VIEW_PREVIEW));
    CHECK(highlight_build(&h, &view, second.text.data) && h.active);
    CHECK(!highlight_finish(&h, true) && !highlight_line(&h, 1));
    CHECK(h.active && highlight_finish(&h, true) && !h.active);
    const unsigned char *result = highlight_line(&h, 1);
    CHECK(result && result[0] == SYNTAX_COMMENT && result[6] == SYNTAX_COMMENT);
    CHECK(!highlight_line(&h, 0) && !highlight_line(&h, 2) && !highlight_line(&h, 4));
    CHECK(!view_build(&view, &second, VIEW_HYBRID));
    CHECK(highlight_build(&h, &view, second.text.data) && !h.active &&
          result == highlight_line(&h, 1));
    CHECK(view.lines[1].expanded && !view.lines[4].expanded);
    CHECK(!view_build(&view, &first, VIEW_SOURCE));
    CHECK(highlight_build(&h, &view, first.text.data) && highlight_finish(&h, true));
    result = highlight_line(&h, 1);
    CHECK(result && result[0] == SYNTAX_TYPE);
    highlight_free(&h);
    edit_free(&first);
    edit_free(&second);
    view_free(&view);
    CHECK(theme_count() == 10 && theme_find("Dracula") != 0);
    for (int i = 0; i < theme_count(); i++) {
        Theme t = theme_get(i);
        CHECK(theme_find(theme_name(i)) == i);
        CHECK(t.paper.g != t.ink.g && t.code.g != t.syntax[SYNTAX_KEYWORD].g);
    }
    SDL_Quit();
    return 0;
}
