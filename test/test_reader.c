#include "core/reader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "failed: %s\n", #expr);                                                \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static int append(const char *data, size_t len, void *context)
{
    char *dst = context;
    if (!dst || strlen(dst) + len >= 4096) return 1;
    strncat(dst, data, len);
    return 0;
}

static int resolve_link(const char *path, int wiki, void *context)
{
    (void)context;
    return wiki ? strcmp(path, "目标") != 0 : strcmp(path, "guide.md") != 0;
}

static int missing_link(ReaderKind kind, size_t offset, unsigned level, const char *text,
                        size_t len, void *context)
{
    (void)offset;
    (void)level;
    CHECK(kind != READER_HEADING);
    return append(text, len, context);
}

static int visit(ReaderKind kind, size_t offset, unsigned level, const char *text, size_t len,
                 void *context)
{
    int *count = context;
    const char *names[] = {"Heading", "note.md", "目标#标题"};
    size_t offsets[] = {3, 14, 27};
    CHECK(*count < 3 && kind == (ReaderKind)*count);
    CHECK(offset == offsets[*count] && level == (kind == READER_HEADING ? 1u : 0u));
    CHECK(len == strlen(names[*count]) && !memcmp(text, names[*count], len));
    (*count)++;
    return 0;
}

static int stop_image(const char *data, size_t len, void *context)
{
    (void)data;
    (void)len;
    (*(int *)context)++;
    return 1;
}

static int stop_visit(ReaderKind kind, size_t offset, unsigned level, const char *text, size_t len,
                      void *context)
{
    (void)kind;
    (void)offset;
    (void)level;
    return stop_image(text, len, context);
}

int main(void)
{
    const char *sample = "---\ntitle: Skip\n---\n# **标题**\r\n~~~\n## fake\n~~~\n"
                         "## [标题](a.md)\n### 标题-1\nSetext\n======\n";
    char path[] = "a%3Fb%23c.md?raw=1#which?one";
    char *fragment = reader_split_target(path, 0);
    CHECK(fragment && !strcmp(fragment, "which?one"));
    CHECK(!reader_decode(path) && !strcmp(path, "a?b#c.md"));
    const char *raw = "A&amp;B\\&amp;C&amp;amp;.md&#35;&#x4E2D;%23";
    char *target = reader_target(raw, strlen(raw));
    CHECK(target && !strcmp(target, "A&B&amp;C&amp;.md#中%23"));
    free(target);
    char image_path[] = "../A%20B/%2520.png";
    CHECK(!reader_image_decode(image_path) && !strcmp(image_path, "../A B/%20.png"));
    char wiki[] = "a?b#part";
    fragment = reader_split_target(wiki, 1);
    CHECK(fragment && !strcmp(fragment, "part") && !strcmp(wiki, "a?b"));
    char local[] = "?raw#heading";
    fragment = reader_split_target(local, 0);
    CHECK(fragment && !strcmp(fragment, "heading") && !*local);
    char plain[] = "guide.md?q=%23";
    CHECK(!reader_split_target(plain, 0) && !strcmp(plain, "guide.md"));
    ReaderOutline outline = {0};
    CHECK(!reader_outline(&outline, sample, strlen(sample)));
    CHECK(outline.count == 4);
    CHECK(outline.items[0].line == 4 && outline.items[0].level == 1);
    CHECK(!strcmp(outline.items[0].title, "标题") && !strcmp(outline.items[0].id, "标题"));
    CHECK(outline.items[1].level == 2 && outline.items[1].line == 8);
    CHECK(outline.items[1].offset == (size_t)(strstr(sample, "## [") - sample));
    CHECK(!strcmp(outline.items[1].id, "标题-1") && !strcmp(outline.items[2].id, "标题-1-1"));
    CHECK(outline.items[3].line == 10 && !strcmp(outline.items[3].title, "Setext"));
    CHECK(!reader_outline(&outline, "plain", 5) && !outline.count);
    static char repeated[4 * 10000 + 1];
    for (size_t i = 0; i < 10000; i++) memcpy(repeated + i * 4, "# X\n", 4);
    CHECK(!reader_outline(&outline, repeated, sizeof repeated - 1));
    CHECK(outline.count == 10000 && !strcmp(outline.items[9999].id, "x-9999"));
    CHECK(outline.items[9999].offset == 39996 && outline.items[9999].line == 10000);
    reader_outline_free(&outline);
    const char *links = "\xef\xbb\xbf# Heading\r\n[x](note.md) [[目标#标题|别名]] `[[skip]]`";
    int count = 0;
    CHECK(!reader_visit(links, strlen(links), visit, &count));
    CHECK(count == 3);
    const char *images = "---\ncover: ![[ignore.png]]\n---\n# ![[插图.png|80]]\n"
                         "![caption](./a.jpg) [[not.png]] \\![[escaped.png]] `![[code.png]]`\n"
                         "~~~\n![[example.png]]\n~~~\n<img src=\"end.bmp\">\n";
    char destinations[4096] = {0};
    CHECK(!reader_images(images, strlen(images), append, destinations));
    CHECK(!strcmp(destinations, "插图.png./a.jpgend.bmp"));
    CHECK(reader_images(images, strlen(images), append, NULL));
    const char *paths = "![a](A&amp;B.png) ![b](&#x4E2D;.png) ![c](a\\&amp;b.png)";
    destinations[0] = 0;
    CHECK(!reader_images(paths, strlen(paths), append, destinations));
    CHECK(!strcmp(destinations, "A&B.png中.pnga&amp;b.png"));
    int stops = 0;
    const char *pair = "![one](1.png)\n\n![two](2.png)\n\nend";
    CHECK(reader_images(pair, strlen(pair), stop_image, &stops) && stops == 1);
    const char *reject[] = {"# First\n# Second\nend", "[x](a.md)\n\n[y](b.md)\n\nend",
                            "[[first]]\n\n[[second]]\n\nend"};
    for (size_t i = 0; i < sizeof reject / sizeof reject[0]; i++) {
        stops = 0;
        CHECK(reader_visit(reject[i], strlen(reject[i]), stop_visit, &stops) && stops == 1);
    }
    const char *src = "\xef\xbb\xbf# Top\r\n~~~\r\n## Guide\r\n~~~\r\n"
                      "## **Guide** 中文\r\n### Sub\r\nbody\r\n## End";
    const char *expected = "## **Guide** 中文\r\n### Sub\r\nbody\r\n";
    size_t start, end;
    CHECK(!reader_section(src, strlen(src), "gUiDe 中文", &start, &end));
    CHECK(end <= strlen(src) && start < end && end - start == strlen(expected));
    CHECK(!memcmp(src + start, expected, end - start));
    CHECK(!reader_section(src, strlen(src), "top", &start, &end));
    CHECK(start == 3 && end == strlen(src));
    CHECK(reader_section(src, strlen(src), "missing", &start, &end) == 1);
    const char *intl = "# Cafe\r\n## **CAF&Eacute;** Straße Москва\r\n### 子节\r\n## End";
    CHECK(!reader_section(intl, strlen(intl), "fé STRASSE мос", &start, &end));
    CHECK(start == strlen("# Cafe\r\n") && end == strlen(intl) - strlen("## End"));
    CHECK(reader_section(intl, strlen(intl), "cafe strasse", &start, &end) == 1);
    CHECK(!reader_section(intl, strlen(intl), "МОСКВА", &start, &end));
    CHECK(start == strlen("# Cafe\r\n") && end == strlen(intl) - strlen("## End"));
    src = "Heading\n=======\nText\n#\n";
    CHECK(!reader_section(src, strlen(src), "ead", &start, &end));
    CHECK(start == 0 && end == strlen(src) - 2);
    src = "# 中文\n\n|a|b|\n|---|---|\n|1|2|\n\n<script>alert(1)</script>\n\n"
          "[bad](JaVaScript:alert) [bad](javascript&colon;alert) [ok](https://example.org)";
    const char *entities = "# A &amp; <em>B</em> &#x4E2D;&#128512;\r\nbody\r\n"
                           "# C&plus;&plus;\n# C++\n# &fjlig; &unknown; "
                           "`&amp;`\n";
    CHECK(!reader_section(entities, strlen(entities), "A & B 中😀", &start, &end));
    CHECK(start == 0 && end == strlen("# A &amp; <em>B</em> &#x4E2D;&#128512;\r\nbody\r\n"));
    CHECK(reader_section(entities, strlen(entities), "<em>", &start, &end) == 1);
    CHECK(!reader_outline(&outline, entities, strlen(entities)) && outline.count == 4);
    CHECK(!strcmp(outline.items[0].title, "A & B 中😀"));
    CHECK(!strcmp(outline.items[1].id, "c") && !strcmp(outline.items[2].id, "c-1"));
    CHECK(!strcmp(outline.items[3].title, "fj &unknown; &amp;"));
    reader_outline_free(&outline);
    char html[4096] = {0};
    CHECK(!reader_html(entities, strlen(entities), append, html));
    CHECK(strstr(html, "id=\"c\"") && strstr(html, "id=\"c-1\""));
    html[0] = 0;
    const char *notes = "See [^注] and [ref].\n\n[ref]: guide.md\n[^注]: details\n";
    CHECK(!reader_html(notes, strlen(notes), append, html));
    CHECK(strstr(html, "See <a id=\"note:5\" href=\"#note:") &&
          strstr(html, "href=\"#note:5\">[^注]</a>: details"));
    CHECK(strstr(html, "href=\"guide.md\"") && !strstr(html, "href=\"details\""));
    html[0] = 0;
    notes = "[^a] [^a]\n\n[^a]: one\n\n[^a]: two\n\n[^A] `[^a]` \\[^a] [^a](doc.md)\n";
    CHECK(!reader_html(notes, strlen(notes), append, html));
    CHECK(strstr(html, "id=\"note:1\" href=\"#note:12\"") &&
          strstr(html, "id=\"note:6\" href=\"#note:12\"") &&
          strstr(html, "id=\"note:12\" href=\"#note:1\"") &&
          strstr(html, "id=\"note:23\" href=\"#note:1\""));
    CHECK(strstr(html, "[^A] <code>[^a]</code> [^a] <a href=\"doc.md\">^a</a>"));
    html[0] = 0;
    notes = "[see [^x]](url) ![alt [^x]](pic)\n\n~~~\n[^x]: example\n~~~\n\n"
            "[^x]: first\n\n[^x] [^<b>]\n\n[^<b>]: safe\n";
    CHECK(!reader_html(notes, strlen(notes), append, html));
    CHECK(strstr(html, "href=\"url\">see [^x]</a>") && strstr(html, "alt=\"alt [^x]\""));
    CHECK(strstr(html, "[^x]: example") && strstr(html, "[^x]</a>: first"));
    CHECK(strstr(html, "[^&lt;b&gt;]</a>: safe") && !strstr(html, "<b>"));
    html[0] = 0;
    CHECK(!reader_html(src, strlen(src), append, html));
    CHECK(strstr(html, "<h1 id=\"中文\">中文</h1>") && strstr(html, "<table>"));
    CHECK(!strstr(html, "<script>") && !strstr(html, "alert\""));
    CHECK(strstr(html, "href=\"https://example.org\"") && strstr(html, "</html>"));
    CHECK(reader_html(src, strlen(src), append, NULL) < 0);
    src = "---\r\n# hidden\r\nname: <tag>\r\n---\r\n# visible";
    CHECK(reader_section(src, strlen(src), "hidden", &start, &end) == 1);
    CHECK(!reader_section(src, strlen(src), "visible", &start, &end));
    CHECK(start == strlen(src) - 9 && end == strlen(src));
    html[0] = 0;
    CHECK(!reader_html(src, strlen(src), append, html));
    CHECK(strstr(html, "YAML") && strstr(html, "&lt;tag&gt;") &&
          strstr(html, "<h1 id=\"visible\">visible"));
    src = "+++\na = 1\n+++\n# title";
    html[0] = 0;
    CHECK(!reader_html(src, strlen(src), append, html));
    CHECK(strstr(html, "TOML") && strstr(html, "<h1 id=\"title\">title"));
    html[0] = 0;
    CHECK(!reader_html(sample, strlen(sample), append, html));
    CHECK(strstr(html, "<h1 id=\"标题\">") && strstr(html, "<h2 id=\"标题-1\">"));
    CHECK(strstr(html, "<h3 id=\"标题-1-1\">") && strstr(html, "<h1 id=\"setext\">"));
    CHECK(!strstr(html, "id=\"fake\""));
    src = "[jump](#Top%20Heading-1) [remote](guide.md#Other)\n\n# Top Heading\n# Top Heading";
    html[0] = 0;
    CHECK(!reader_html(src, strlen(src), append, html));
    CHECK(strstr(html, "href=\"#top-heading-1\"") && strstr(html, "id=\"top-heading-1\""));
    CHECK(strstr(html, "href=\"guide.md#Other\""));
    src = "---\n# visible";
    CHECK(!reader_section(src, strlen(src), "visible", &start, &end) && start == 4);
    src = "[ok](#Title) [bad](#gone) [ok](guide.md) [[目标]] [[missing]]\n\n# Title";
    html[0] = 0;
    CHECK(!reader_check_links(src, strlen(src), resolve_link, missing_link, html));
    CHECK(!strcmp(html, "#gonemissing"));
    html[0] = 0;
    CHECK(!reader_check_links(src, strlen(src), NULL, missing_link, html));
    CHECK(!strcmp(html, "#gone"));
    return 0;
}
