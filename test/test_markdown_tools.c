#include "app/check_links.h"
#include "app/export.h"
#include "core/reader.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define MAKE_DIR(name) _mkdir(name)
#define ROOT L"markdown-fixture/"
#else
#include <sys/stat.h>
#define MAKE_DIR(name) mkdir(name, 0700)
#define ROOT "markdown-fixture/"
#endif

static void write_note(const char *name, const char *body)
{
    FILE *f = fopen(name, "wb");
    assert(f && fputs(body, f) >= 0 && !fclose(f));
}

int main(void)
{
    const char doc[] = "# Guide\n## Section\n中文 & emoji 😀\n## Next\n";
    size_t a, b;
    const char sample[] =
        "# Earlier\n## Straße Москва\n$x^2$\n\n~~~mermaid\nflowchart LR\nA --> B\n~~~\n## Later\n";
    assert(!reader_section(sample, strlen(sample), "STRASSE мос", &a, &b));
    assert(a == strlen("# Earlier\n") && b == (size_t)(strstr(sample, "## Later") - sample));
    assert(!reader_section(doc, strlen(doc), "Section", &a, &b));
    assert(a == 8 && b == (size_t)(strstr(doc, "## Next") - doc));
    FILE *out = tmpfile();
    assert(out && !export_html(doc + a, b - a, out, palettes, 1));
    rewind(out);
    char html[16384] = {0};
    assert(fread(html, 1, sizeof html - 1, out) > 0);
    assert(strstr(html, "中文 &amp; emoji 😀") && !strstr(html, "## Next"));
    fclose(out);
    MAKE_DIR("markdown-fixture");
    MAKE_DIR("markdown-fixture/notes");
    write_note("markdown-fixture/guide.md", doc);
    write_note("markdown-fixture/notes/plan.md", "# 目标\n[up](../guide.md#section)\n");
    write_note("markdown-fixture/repeated.md",
               "# Guide\n# Guide\n[duplicate](#guide-1)\n"
               "[[plan#目标|别名]]\n[encoded](notes/%70lan.md#目标)\n"
               "\x60[ignore](none.md)\x60\n~~~\n[[none]]\n~~~\n");
    write_note("markdown-fixture/index.md", "[good](guide.md#section) [[guide#next]]");
    assert(check_links(ROOT, 0) == 0);
    write_note("markdown-fixture/index.md", "[bad](guide.md#missing) [[absent]]");
    assert(check_links(ROOT, 0) == 1);
    return 0;
}
