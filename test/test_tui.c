#include "tui/page.h"
#include "app/picture.h"
#include "tui/scan.h"
#include "tui/reload.h"
#include "tui/tabs.h"
#include "platform/notes.h"
#ifdef XIE_TEST_MODULES
#include "core/syntax.h"
#endif
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#include <psapi.h>
#define make_dir(path) _mkdir(path)
#define drop_dir(path) _rmdir(path)
#else
#include <sys/stat.h>
#ifdef __linux__
#include <dirent.h>
#include <errno.h>
#endif
#include <poll.h>
#include <unistd.h>
#define make_dir(path) mkdir(path, 0700)
#define drop_dir(path) rmdir(path)
#endif

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                     \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static int event_ready(intptr_t event, int timeout)
{
    if (event == -1) return 0;
#ifdef _WIN32
    return WaitForSingleObject((HANDLE)event, (DWORD)timeout) == WAIT_OBJECT_0;
#else
    struct pollfd fd = {(int)event, POLLIN, 0};
    return poll(&fd, 1, timeout) == 1 && (fd.revents & POLLIN);
#endif
}

static int wiki_test(void)
{
    Tabs tabs = {0};
    Scans jobs = {0};
    Picker menu = {0};
    Page page = {0};
    View view = {0};
    CHECK(!make_dir("tui-wiki") && !make_dir("tui-wiki/a") && !make_dir("tui-wiki/b"));
    FILE *fp = note_create("tui-wiki/a/Alpha.md");
    CHECK(fp && fputs("# Disk\n", fp) >= 0 && !fclose(fp));
    CHECK(tabs_open(&tabs, "tui-wiki/a/Alpha.md", VIEW_HYBRID));
    Buffer *target = tabs.active;
    CHECK(!edit_replace(&target->doc, "# 中文\n# 中文\n", 1));
    CHECK(tabs_open(&tabs, "tui-wiki/home.md", VIEW_HYBRID));
    Buffer *home = tabs.active;
    Edit *doc = &home->doc;
    CHECK(!edit_replace(doc, "[[Ap]]", 2));
    edit_move(doc, 4, 0);
    CHECK(scan_complete(&jobs, &menu, &tabs, 1) && !jobs.running);
    CHECK(scan_complete(&jobs, &menu, &tabs, 0) && jobs.running && menu.loading);
    CHECK(scan_finish(&jobs, &menu, &tabs, "") && scan_complete(&jobs, &menu, &tabs, 0));
    Completion *c = &menu.completion;
    CHECK(c->count == 1 && !strcmp(c->items[0].value, "Alpha"));
    CHECK(page_layout(&page, doc, VIEW_HYBRID, doc->caret, 30, 4, 0, 0, 1));
    CHECK(page_render(&page, doc, "", 30) && page_suggest(&page, c, 30));
    CHECK(!xie_buf_insert(&page.output, page.output.len, "", 1) &&
          strstr(page.output.data, "> Alpha"));
    CHECK(completion_insert(c, doc, 3) && !strcmp(doc->text.data, "[[Alpha]]"));
    CHECK(!edit_history(doc, 0) && !strcmp(doc->text.data, "[[Ap]]"));
    scan_dismiss(&jobs, &menu);
    edit_move(doc, 0, 0);
    edit_move(doc, doc->text.len, 1);
    CHECK(!edit_replace(doc, "[[Alpha", 4) && scan_complete(&jobs, &menu, &tabs, 0));
    CHECK(!edit_replace(doc, "#中", 5) && scan_complete(&jobs, &menu, &tabs, 0));
    CHECK(jobs.pending && scan_finish(&jobs, &menu, &tabs, "") && menu.loading);
    CHECK(scan_finish(&jobs, &menu, &tabs, "") && scan_complete(&jobs, &menu, &tabs, 0));
    CHECK(c->count == 2 && !strcmp(c->items[1].value, "中文-1"));
    c->selected = 1;
    CHECK(completion_insert(c, doc, 6) && !strcmp(doc->text.data, "[[Alpha#中文-1]]"));
    scan_dismiss(&jobs, &menu);
    CHECK(!view_build(&view, doc, VIEW_HYBRID) && view.count == 1);
    WikiLookup lookup = {0};
    CHECK(!tabs_follow(&tabs, &view.lines[0], 3, &lookup) && lookup.path && lookup.anchor);
    fp = note_create("tui-wiki/b/Other.md");
    CHECK(fp && !fclose(fp));
    CHECK(scan_targets(&jobs, &menu, &tabs, lookup) && scan_finish(&jobs, &menu, &tabs, ""));
    CHECK(menu.visible == 1 && !strcmp(picker_label(&menu, 0), "a/Alpha.md"));
    CHECK(menu.links.count == 1 && menu.links.opened == 1);
    CHECK(!remove("tui-wiki/b/Other.md"));
    CHECK(picker_enter(&menu, &tabs) == 1 && tabs.active == target &&
          target->doc.caret == strlen("# 中文\n"));
    CHECK(tabs_history(&tabs, 0) && tabs.active == home);
    fp = note_create("tui-wiki/b/Alpha.md");
    CHECK(fp && !fclose(fp));
    lookup = (WikiLookup){0};
    CHECK(!tabs_follow(&tabs, &view.lines[0], 3, &lookup) && lookup.path);
    CHECK(scan_targets(&jobs, &menu, &tabs, lookup) && scan_finish(&jobs, &menu, &tabs, ""));
    CHECK(menu.visible == 2 && tabs.active == home && tabs.count == 2);
    CHECK(strcmp(picker_label(&menu, 0), picker_label(&menu, 1)));
    picker_free(&menu);
    view_free(&view);
    edit_move(doc, 0, 0);
    edit_move(doc, doc->text.len, 1);
    CHECK(!edit_replace(doc, "[[Al", 7) && scan_complete(&jobs, &menu, &tabs, 0));
    CHECK(scan_finish(&jobs, &menu, &tabs, "") && scan_complete(&jobs, &menu, &tabs, 0));
    CHECK(c->count == 2 && !strcmp(c->items[0].value, "a/Alpha") &&
          !strcmp(c->items[1].value, "b/Alpha"));
    scan_dismiss(&jobs, &menu);
    CHECK(!edit_replace(doc, "#x", 8) && scan_complete(&jobs, &menu, &tabs, 0) && jobs.running);
    scan_dismiss(&jobs, &menu);
    CHECK(scan_finish(&jobs, &menu, &tabs, "") && !c->count && !jobs.running);
    edit_move(doc, 0, 0);
    edit_move(doc, doc->text.len, 1);
    CHECK(!edit_replace(doc, "# 当前\n[[#当", 9));
    CHECK(scan_complete(&jobs, &menu, &tabs, 0) && scan_finish(&jobs, &menu, &tabs, ""));
    CHECK(scan_complete(&jobs, &menu, &tabs, 0) && c->count == 1);
    CHECK(!strcmp(c->items[0].value, "当前"));
    scan_dismiss(&jobs, &menu);
    CHECK(!edit_replace(doc, "\n`[[Al", 10));
    CHECK(scan_complete(&jobs, &menu, &tabs, 0) && !jobs.running);
    CHECK(!make_dir("tui-wiki/.xie") && tabs_visit(&tabs, target));
    Edit *nested = &target->doc;
    edit_move(nested, 0, 0);
    CHECK(!edit_replace(nested, "[[Al\n", 11));
    edit_move(nested, 4, 0);
    CHECK(scan_complete(&jobs, &menu, &tabs, 0) && scan_finish(&jobs, &menu, &tabs, ""));
    CHECK(scan_complete(&jobs, &menu, &tabs, 0) && c->count == 2);
    CHECK(!strcmp(c->items[0].value, "Alpha") && !strcmp(c->items[1].value, "b/Alpha"));
    c->selected = 1;
    CHECK(completion_insert(c, nested, 12) && !strncmp(nested->text.data, "[[b/Alpha]]", 11));
    CHECK(!view_build(&view, nested, VIEW_HYBRID) && view.count);
    lookup = (WikiLookup){0};
    CHECK(!tabs_follow(&tabs, &view.lines[0], 3, &lookup) && !lookup.path);
    CHECK(tabs.active != target && tabs.active->file.exists &&
          strstr(tabs.active->file.path, "/b/Alpha.md"));
    view_free(&view);
    CHECK(!drop_dir("tui-wiki/.xie"));
    scan_free(&jobs);
    picker_free(&menu);
    page_free(&page);
    tabs_free(&tabs);
    CHECK(!remove("tui-wiki/a/Alpha.md") && !remove("tui-wiki/b/Alpha.md"));
    CHECK(!drop_dir("tui-wiki/a") && !drop_dir("tui-wiki/b") && !drop_dir("tui-wiki"));
    return 0;
}

static int code_frames(Page *p, Edit *doc, int ready)
{
    clock_t start = clock();
    for (int i = 0; i < 10000; i++) {
        CHECK(page_layout(p, doc, VIEW_PREVIEW, 0, 64, 14, 0, 0, 0));
        CHECK(page_render(p, doc, "test", 64));
    }
    printf("highlight=%d frames=10000 ms=%.2f bytes=%zu\n", ready,
           (double)(clock() - start) * 1000 / CLOCKS_PER_SEC, p->output.len);
    return 0;
}

#ifdef XIE_TUI_MERMAN
static int chart_pixels(Page *p, Edit *doc, const char *body, int protocol)
{
    char input[4096];
    CHECK(snprintf(input, sizeof input, "~~~mermaid\n%s\n~~~", body) < (int)sizeof input);
    edit_move(doc, 0, 0);
    edit_move(doc, doc->text.len, 1);
    CHECK(!edit_replace(doc, input, 1));
    p->charts.graphics = protocol;
    CHECK(page_layout(p, doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1));
    CHECK(p->charts.thread);
    charts_finish(&p->charts);
    CHECK(page_layout(p, doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0));
    Chart *c = p->rows[0].chart;
    if (!c || !c->pixels) fprintf(stderr, "no diagram pixels for %s\n", body);
    CHECK(c && c->pixels && c->rows && !c->image && !p->chart_error);
    CHECK(c->width > 1 && c->height > 1 && c->width <= 512 && c->height <= 512);
    if (p->charts.mermaid_height) {
        CHECK(c->preview_height == p->charts.mermaid_height);
        CHECK(p->count > 0 && p->count <= (size_t)c->preview_height);
        CHECK(c->height > c->preview_height * 2);
    }
    size_t n = (size_t)c->width * c->height;
    /* A transparent diagram canvas hides dark connectors on dark terminals. */
    for (size_t pixel = 0; pixel < n; pixel++) CHECK(c->pixels[4 * pixel + 3] == 255);
    size_t i = 1;
    while (i < n && !memcmp(c->pixels, c->pixels + 4 * i, 4)) i++;
    CHECK(i < n);
    CHECK(page_render(p, doc, "test", 80) && !xie_buf_insert(&p->output, p->output.len, "", 1));
    const char *packet = protocol == GRAPHICS_KITTY   ? "\033_Ga=t,f=32"
                         : protocol == GRAPHICS_SIXEL ? "\033P0;1;0q"
                         : protocol == GRAPHICS_ITERM ? "\033]1337;File=inline=1;"
                                                      : "▀";
    CHECK(strstr(p->output.data, packet));
    TableViewer viewer = {0};
    CHECK(page_table_open(p, &viewer) && viewer.chart == c && page_table_draw(p, &viewer, 40, 10));
    CHECK(!xie_buf_insert(&p->output, p->output.len, "", 1) &&
          strstr(p->output.data, "Mermaid 1/"));
    CHECK(strstr(p->output.data, protocol == GRAPHICS_KITTY ? "\033_Ga=p" : packet));
    return 0;
}

static int png_files(int count, char **names)
{
    Page p = {0};
    Edit doc = {0};
    CHECK(!edit_init(&doc, "", 0));
    int errors = 0;
    for (int i = 0; i < count; i++) {
        FILE *file = note_open(names[i]);
        CHECK(file);
        char body[4000];
        size_t n = fread(body, 1, sizeof body, file);
        CHECK(!ferror(file) && n && n < sizeof body);
        fclose(file);
        body[n] = 0;
        int failed = chart_pixels(&p, &doc, body, 1);
        printf("%s %s\n", names[i], failed ? "FAILED" : "OK");
        errors += failed;
    }
    page_free(&p);
    edit_free(&doc);
    return errors;
}

#include "chart_samples.h"

static int png_test(void)
{
    Page p = {0};
    Edit doc = {0};
    CHECK(!edit_init(&doc, "", 0));
    int errors = 0;
    for (size_t i = 0; i < sizeof chart_raster / sizeof *chart_raster; i++)
        errors += chart_pixels(&p, &doc, chart_raster[i], 0);
    p.charts.mermaid_mode = MERMAID_IMAGE;
    p.charts.mermaid_height = 8;
    errors += chart_pixels(&p, &doc, "flowchart LR\nA[中文] --> B --> C --> D[完成]", 1);
    p.charts.mermaid_height = 0;
    p.charts.graphics = 0;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1));
    CHECK(!p.charts.thread && p.count && !p.rows[0].chart);
    CHECK(page_render(&p, &doc, "test", 80) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "flowchart"));
    p.charts.graphics = GRAPHICS_KITTY;
    p.charts.mermaid_mode = MERMAID_TEXT;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1));
    CHECK(p.charts.thread);
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0));
    CHECK(p.count && p.rows[0].chart && p.rows[0].chart->rows && !p.rows[0].chart->pixels);
    Chart *normal = p.rows[0].chart;
    CHECK(normal->text && normal->layout_width == 80);
    p.charts.mermaid_layout = LAYOUT_COMPACT;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1) && p.charts.thread);
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0));
    CHECK(p.count && p.rows[0].chart);
    Chart *small = p.rows[0].chart;
    CHECK(small->text && strcmp(normal->text, small->text));
    p.charts.mermaid_layout = LAYOUT_CANONICAL;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 30, 30, 0, 0, 1) && p.charts.thread);
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 30, 30, 0, 0, 0));
    CHECK(p.count && p.rows[0].chart && p.rows[0].chart->text &&
          !strcmp(p.rows[0].chart->text, normal->text));
    p.charts.mermaid_layout = LAYOUT_AUTO;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1));
    CHECK(p.count && p.rows[0].chart == normal && !p.charts.thread);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 30, 30, 0, 0, 0) && p.charts.thread);
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 30, 30, 0, 0, 0));
    CHECK(p.count && p.rows[0].chart && p.rows[0].chart->text &&
          !strcmp(p.rows[0].chart->text, small->text));
    p.charts.mermaid_mode = MERMAID_AUTO;
    errors += chart_pixels(&p, &doc, "sequenceDiagram\nA->>B: hello", 1);
    page_free(&p);
    edit_free(&doc);
    return errors;
}

static int chart_gallery(void)
{
    const int protocols[] = {GRAPHICS_KITTY, GRAPHICS_SIXEL, GRAPHICS_ITERM};
    const size_t ascii_count = sizeof chart_ascii / sizeof *chart_ascii;
    const size_t total = ascii_count + sizeof chart_raster / sizeof *chart_raster;
    CHECK(total == 34);
    CHECK(!png_test());
    for (size_t j = 0; j < sizeof protocols / sizeof *protocols; j++) {
        Page p = {0};
        Edit doc = {0};
        CHECK(!edit_init(&doc, "", 0));
        for (size_t i = 0; i < total; i++) {
            const char *body = i < ascii_count ? chart_ascii[i] : chart_raster[i - ascii_count];
            if (chart_pixels(&p, &doc, body, protocols[j])) {
                fprintf(stderr, "protocol %d failed for %s\n", protocols[j], body);
                page_free(&p);
                edit_free(&doc);
                return 1;
            }
        }
        printf("protocol %d: %zu diagrams passed\n", protocols[j], total);
        page_free(&p);
        edit_free(&doc);
    }
    return 0;
}

static int chart_families(void)
{
    Page p = {0};
    Edit doc = {0};
    CHECK(!edit_init(&doc, "", 0));
    for (size_t i = 0; i < sizeof chart_ascii / sizeof *chart_ascii; i++) {
        char input[512];
        snprintf(input, sizeof input, "~~~mermaid\n%s\n~~~", chart_ascii[i]);
        edit_move(&doc, 0, 0);
        edit_move(&doc, doc.text.len, 1);
        CHECK(!edit_replace(&doc, input, 10 + i));
        CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1) && p.charts.thread);
        charts_finish(&p.charts);
        CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0));
        Chart *c = p.rows[0].chart;
        if (!c) fprintf(stderr, "missing chart %s\n", chart_ascii[i]);
        CHECK(c && c->rows && c->text[0] && !p.chart_error);
        CHECK(page_render(&p, &doc, "test", 80));
        if (!i) CHECK(strstr(c->text, "开始") && strstr(c->text, "完成"));
    }
    page_free(&p);
    edit_free(&doc);
    return 0;
}
#endif

static int html_table_test(void)
{
    const char *src = "<table><tr><th>A</th><th>B</th></tr><tr><td>x<br>y</td>"
                      "<td>中文</td></tr></table>\nafter";
    Edit doc;
    Page p = {0};
    CHECK(!edit_init(&doc, src, strlen(src)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 14, 0, 1, 1));
    CHECK(p.table_count == 1 && p.tables[0].last == 2 && p.count == 5);
    CHECK(p.view.lines[3].number == 2 && view_line_start(&p.view, &doc, 2) == strlen(src) - 5);
    CHECK(page_hit(&p, 3, 0) == (size_t)(strstr(src, "y</td>") - src));
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "中文") && strstr(p.output.data, "after") &&
          !strstr(p.output.data, "<td>"));
    TableViewer viewer = {0};
    CHECK(page_table_open(&p, &viewer) && page_table_draw(&p, &viewer, 64, 10));
    CHECK(!xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "Table 1/2") && strstr(p.output.data, "中文"));
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, 0, 64, 14, 0, 1, 1) && !p.table_count);
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int folds_test(int bench)
{
    Page p = {0};
    Folds f = {0};
    Edit doc = {0};
    const char *src = "<details><summary>More</summary>\nsecret\n</details>\nafter";
    CHECK(!edit_init(&doc, src, strlen(src)));
    if (bench) {
        clock_t start = clock();
        for (int i = 0; i < 10000; i++) {
            CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 14, 0, 0, 1));
            CHECK(page_render(&p, &doc, "test", 64));
        }
        printf("literal rebuild+render 10000 ms=%.2f\n",
               (double)(clock() - start) * 1000 / CLOCKS_PER_SEC);
    }
    p.view.folds = &f;
    for (int open = 0; open < 2; open++) {
        clock_t start = clock();
        for (int i = 0; i < (bench ? 10000 : 1); i++) {
            CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 14, 0, 0, 1));
            CHECK(page_render(&p, &doc, "test", 64));
        }
        if (bench)
            printf("open=%d rebuild+render 10000 ms=%.2f\n", open,
                   (double)(clock() - start) * 1000 / CLOCKS_PER_SEC);
        CHECK(p.count == (size_t)(2 + open) && p.rows[p.count - 1].line == 3);
        CHECK(strstr(p.output.data, open ? "▾ " : "▸ ") && strstr(p.output.data, "More"));
        CHECK(!!strstr(p.output.data, "secret") == open);
        CHECK(view_toggle(&p.view, p.view.lines));
    }
    page_free(&p);
    folds_free(&f);
    edit_free(&doc);
    return 0;
}

static int html_test(int bench)
{
    Page p = {0};
    Edit doc = {0};
    const char *source = "<b>ab<mark>cd</mark>ef</b><br>中<br/><br>z<br>\n"
                         "<kbd>Esc</kbd> <u>U</u> H<sub>2</sub>O\n\n"
                         "|first|last|\n|---|---|\n|x<br>y|z|";
    CHECK(!edit_init(&doc, source, strlen(source)));
    if (bench) {
        for (int preview = 0; preview <= 1; preview++) {
            ViewMode mode = preview ? VIEW_PREVIEW : VIEW_SOURCE;
            CHECK(page_layout(&p, &doc, mode, 0, 64, 14, 0, 0, 1));
            clock_t start = clock();
            for (int i = 0; i < 10000; i++) {
                CHECK(page_layout(&p, &doc, mode, 0, 64, 14, 0, 0, 0));
                CHECK(page_render(&p, &doc, "test", 64));
            }
            printf("preview=%d frames=10000 ms=%.2f bytes=%zu\n", preview,
                   (double)(clock() - start) * 1000 / CLOCKS_PER_SEC, p.output.len);
        }
    }
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 14, 0, 0, 1));
    CHECK(p.count >= 10 && p.rows[4].line == 0 && p.rows[5].line == 1);
    CHECK(p.rows[2].start == p.rows[2].end && p.rows[4].start == p.rows[4].end);
    size_t at = (size_t)(strstr(source, "中") - source);
    CHECK(page_hit(&p, 1, 0) == at);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, at, 64, 14, 0, 0, 0) && p.cursor == 1);
    CHECK(p.table_count == 1 && p.tables[0].lines[2].height == 2);
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033[1mab") && strstr(p.output.data, "\033[30;103mcd"));
    CHECK(strstr(p.output.data, "\033[1mef") && strstr(p.output.data, "\033[1;7mEsc"));
    CHECK(strstr(p.output.data, "\033[4mU") && strstr(p.output.data, "₂"));
    CHECK(!strstr(p.output.data, "<br") && !strstr(p.output.data, "<mark>"));
    TableViewer v = {0};
    CHECK(page_table_open(&p, &v) && page_table_draw(&p, &v, 64, 10));
    CHECK(!xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "Table 1/2") && strstr(p.output.data, "mx") &&
          strstr(p.output.data, "my"));
    CHECK(!strstr(p.output.data, "x?y"));
    page_free(&p);
    edit_free(&doc);
    const char *mark = "==重点==";
    CHECK(!edit_init(&doc, mark, strlen(mark)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 14, 0, 0, 1));
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033[30;103m重点") && !strstr(p.output.data, "==重点=="));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static const char *expected_image;
static int image_launches;

static int capture_original(const char *target)
{
    image_launches++;
    return !strcmp(target, expected_image);
}

static int image_test(int bench)
{
    static const unsigned char bmp[70] = {
        'B',       'M',        70,  [10] = 54, [14] = 40, [18] = 2, [22] = 2, [26] = 1, [28] = 24,
        [34] = 16, [54] = 255, 0,   0,         255,       255,      255,      0,        0,
        [62] = 0,  0,          255, 0,         255,       0,        0,        0};
    const char *path = "tui-picture-test/swatch.BMP";
    CHECK(!make_dir("tui-picture-test"));
    FILE *file = note_create(path);
    CHECK(file && fwrite(bmp, 1, sizeof bmp, file) == sizeof bmp && !fclose(file));
    Page p = {0};
    Edit doc = {0};
    p.charts.file = "tui-picture-test/note.md";
    const char *remote = "![a](https://host/a%20b.png?x=1&amp;y=2)";
    ViewLine ref = {.kind = XIE_BLOCK_PARAGRAPH, .end = strlen(remote)};
    char url[4097];
    CHECK(picture_remote(&ref, remote, url) && !strcmp(url, "https://host/a%20b.png?x=1&y=2"));
    const char *literal = "![[a%20&amp;.png]]";
    CHECK(picture_reference(literal, strlen(literal), url) && !strcmp(url, "a%20&amp;.png"));
    const char *encoded = "![a](%E4%B8%AD%20A&amp;B.png)";
    char *resolved = picture_path(NULL, encoded, strlen(encoded));
    CHECK(resolved && !strcmp(resolved, "中 A&B.png"));
    free(resolved);
    const char *invalid[] = {"![](%2Froot.png)",     "![](%5Croot.png)",   "![](x%00.png)",
                             "![](C%3A/hidden.png)", "![](&#47;root.png)", "![](%2e%2e/x.png)"};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++)
        CHECK(!picture_path(NULL, invalid[i], strlen(invalid[i])));
    const char *source =
        "![alt](swatch.BMP)\n\n![[swatch.BMP|sample]]\n\n![bad](https://host/a.png)\n\n"
        "<IMG alt=\"sample\" src='swatch.BMP' />\n\n<img src='swatch.BMP' onload='bad()'>";
    CHECK(!edit_init(&doc, source, strlen(source)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 14, 0, 0, 1));
    CHECK(p.charts.thread && !p.rows[0].chart);
    CHECK(page_render(&p, &doc, " [1/1] Preview", 64) &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(!strstr(p.output.data, "Rendering Mermaid"));
    if (bench) CHECK(!code_frames(&p, &doc, 0));
    charts_finish(&p.charts);
    CHECK(!p.charts.thread && p.charts.dirty);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 14, 0, 0, 0));
    Chart *image = p.rows[0].chart;
    CHECK(image && image->image && image->width == 2 && image->height == 2);
    CHECK(p.count == 9 && p.rows[2].chart == image && !p.rows[4].chart);
    CHECK(p.rows[6].chart == image && !p.rows[8].chart);
    size_t clicked;
    CHECK(page_text_hit(&p, 0, 31, &clicked) && !clicked);
    CHECK(!page_text_hit(&p, 0, 30, &clicked) && !page_text_hit(&p, 0, 33, &clicked));
    char *absolute = note_absolute(path);
    CHECK(absolute && p.view.count == 9);
    expected_image = absolute;
    image_launches = 0;
    for (int i = 0; i <= 6; i += 2) {
        if (i == 4) continue;
        CHECK(picture_original(p.view.lines + i, source, p.charts.file, capture_original) == 1);
    }
    free(absolute);
    expected_image = "https://host/a.png";
    CHECK(picture_original(p.view.lines + 4, source, p.charts.file, capture_original) == 1);
    CHECK(!picture_original(p.view.lines + 8, source, p.charts.file, capture_original));
    CHECK(image_launches == 4);
    const char *fake = "tui-picture-test/not-a-picture.png";
    file = note_create(fake);
    CHECK(file && fputs("MZ-not-an-image", file) >= 0 && !fclose(file));
    CHECK(!picture_launch(fake, 0, capture_original) && image_launches == 4 && !remove(fake));
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033[38;2;255;0;0;48;2;0;0;255m▀"));
    CHECK(strstr(p.output.data, "\033[38;2;0;255;0;48;2;255;255;255m▀"));
    if (bench) CHECK(!code_frames(&p, &doc, 1));
    TableViewer v = {0};
    CHECK(page_table_open(&p, &v) && v.chart == image && page_table_draw(&p, &v, 1, 3));
    CHECK(v.max_pan == 1);
    page_table_scroll(&v, 1, 0);
    CHECK(page_table_draw(&p, &v, 1, 3) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(!strstr(p.output.data, "255;0;0;48") && strstr(p.output.data, "0;255;0;48"));
    p.charts.graphics = GRAPHICS_SIXEL;
    /* Shrinking green over white to one pixel must retain the top row. */
    p.charts.cell_width = p.charts.cell_height = 1;
    CHECK(page_table_draw(&p, &v, 1, 3) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\"1;1;1;1#29;2;33;100;33@"));
    p.charts.cell_width = 5;
    p.charts.cell_height = 6;
    CHECK(page_table_draw(&p, &v, 1, 3) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033P0;1;0q\"1;1;5;6#12;2;0;100;0!5F$#63;2;100;100;100!5w\033\\"));
    CHECK(!p.charts.sent && !image->uploaded && !strstr(p.output.data, "\033_G"));
    p.charts.cell_width = p.charts.cell_height = 0;
    CHECK(page_table_draw(&p, &v, 1, 3) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data,
                 "\"1;1;8;16#12;2;0;100;0!8~-#12!8B$#63;2;100;100;100!8{-#63!8N\033\\"));
    p.charts.graphics = GRAPHICS_ITERM;
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    const char *osc = strstr(p.output.data, "\033]1337;File=inline=1;size=");
    CHECK(osc && strstr(osc + 1, "\033]1337;File=") && !strstr(osc, "\033_G"));
    CHECK(strstr(osc, ":iVBORw0KGgoAAAANSUhEUgAAAAIAAAAC") && strchr(osc, 7));
    CHECK(page_table_draw(&p, &v, 1, 3) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data,
                 ";width=1;height=1;preserveAspectRatio=0:iVBORw0KGgoAAAANSUhEUgAAAAEAAAAC"));
    CHECK(!p.charts.sent && !image->uploaded);
    p.charts.graphics = GRAPHICS_KITTY;
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    const char *upload = strstr(p.output.data, "\033_Ga=t,f=32,s=2,v=2,");
    CHECK(upload && !strstr(upload + 1, "\033_Ga=t,") && !strstr(upload, "▀"));
    CHECK(strstr(upload, ";/wAA/wD/AP8AAP///////w==\033\\"));
    const char *place = strstr(upload, "\033_Ga=p,");
    CHECK(place && strstr(place + 1, "\033_Ga=p,"));
    CHECK(page_table_draw(&p, &v, 1, 3) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033_Ga=d,d=i,") && !strstr(p.output.data, "\033_Ga=t,"));
    CHECK(strstr(p.output.data, "C=1,x=1,y=0,w=1,h=2,c=1,r=1"));
    /* An RGBA frame larger than one 4096-character packet must resume
       on a base64 group boundary, and only the last chunk is padded. */
    unsigned char *large = calloc(32 * 32, 4);
    CHECK(large);
    free(image->pixels);
    image->pixels = large;
    image->width = image->height = 32;
    image->rows = 16;
    image->uploaded = 0;
    v.pan = 0;
    CHECK(page_table_draw(&p, &v, 32, 18) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    const char *first = strstr(p.output.data, ",m=1;");
    CHECK(first);
    const char *next = strstr(first, "\033\\\033_Gm=0,q=2;");
    CHECK(next && next - (first + 5) == 4096 && strstr(next, "==\033\\"));
    CHECK(!remove(path) && !drop_dir("tui-picture-test"));
    p.charts.generation++;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 14, 0, 0, 1) && p.charts.thread);
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 14, 0, 0, 0));
    CHECK(p.image_error && !p.rows[0].chart);
    CHECK(page_render(&p, &doc, " [1/1]", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "Image failed") && strstr(p.output.data, "![alt](swatch.BMP)"));
    CHECK(strstr(p.output.data, "\033_Ga=d,d=I,") && !strstr(p.output.data, "\033_Ga=p,"));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

#ifdef XIE_TUI_MERMAN
static int chart_edit_test(void)
{
    const char *input =
        "first\n\nparagraph\n\n~~~mermaid\nflowchart TD\nA[Hello] --> B[World]\n~~~";
    Page p = {0};
    Edit doc;
    CHECK(!edit_init(&doc, input, strlen(input)));
    edit_move(&doc, strlen("first\n\npara"), 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 26, 30, 0, 0, 1) && p.charts.thread);
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 26, 30, 0, 0, 0));
    size_t first = 0;
    while (first < p.count && !p.rows[first].chart) first++;
    CHECK(first < p.count && page_hit(&p, first, 0) == (size_t)(strstr(input, "~~~") - input));
    Chart *chart = p.rows[first].chart;
    size_t anchors[128], count = p.count - first;
    CHECK(count >= 3 && count <= sizeof anchors / sizeof *anchors);
    for (size_t i = 0; i < count; i++) {
        CHECK(p.rows[first + i].chart == chart);
        anchors[i] = page_hit(&p, first + i, 0);
    }
    char insert[256];
    memset(insert, 'x', sizeof insert - 1);
    insert[sizeof insert - 1] = 0;
    size_t cap = doc.text.cap;
    int rebuild = 0;
    CHECK(!page_type(&p, &doc, insert, 0, 1, &rebuild) && !rebuild && doc.text.cap > cap);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 26, 30, 0, 0, 0) &&
          p.count > first + count);
    CHECK(!memcmp(p.view.lines[0].data, "first", 5));
    for (size_t i = 0; i < count; i++) {
        size_t row = p.count - count + i;
        CHECK(p.rows[row].chart == chart && page_hit(&p, row, 0) == anchors[i] + strlen(insert));
    }
    edit_move(&doc, doc.caret - strlen(insert), 1);
    CHECK(!page_type(&p, &doc, "字", 0, 2, &rebuild) && !rebuild);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 26, 30, 0, 0, 0) &&
          p.count == first + count);
    for (size_t i = 0; i < count; i++)
        CHECK(page_hit(&p, first + i, 0) == anchors[i] + strlen("字"));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int chart_cache_test(void)
{
    Page p = {0};
    Edit doc;
    CHECK(!edit_init(&doc, "", 0));
    char blocks[32][96], combined[4096] = "";
    for (int i = 0; i < 32; i++) {
        int n =
            snprintf(blocks[i], sizeof blocks[i], "~~~mermaid\nflowchart TD\nA%d --> B\n~~~\n", i);
        CHECK(n > 0 && n < (int)sizeof blocks[i]);
        strcat(combined, blocks[i]);
        edit_move(&doc, 0, 0);
        edit_move(&doc, doc.text.len, 1);
        CHECK(!edit_replace(&doc, blocks[i], 1));
        CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1) && p.charts.thread);
        charts_finish(&p.charts);
        CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0) && p.rows[0].chart);
    }
    /* Refresh the oldest entry, then force eviction of the second oldest. */
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, blocks[0], 2));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1));
    Chart *hot = p.rows[0].chart;
    CHECK(hot && !p.charts.thread && strstr(hot->source, "A0 -->"));
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, "~~~mermaid\nflowchart TD\nExtra --> B\n~~~", 3));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1) && p.charts.thread);
    for (int i = 0; i < 32; i++)
        CHECK(p.charts.cache[i] && !strstr(p.charts.cache[i]->source, "A1 -->"));
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, combined, 4));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1));
    CHECK(p.rows[0].chart == hot && p.charts.waiting_for_slot && !p.charts.active->needed);
    charts_finish(&p.charts);
    CHECK(!p.charts.thread && p.charts.dirty && p.charts.waiting_for_slot);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0));
    CHECK(!p.charts.waiting_for_slot && p.charts.thread &&
          strstr(p.charts.active->source, "A1 -->"));
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0));
    CHECK(!p.chart_error && !p.charts.thread && p.rows[0].chart == hot);
    for (int i = 0; i < 32; i++)
        CHECK(p.charts.cache[i] && p.charts.cache[i]->needed && p.charts.cache[i]->rows);
    /* Move to an uncached fence without rebuilding the Markdown view. */
    edit_move(&doc, doc.text.len, 0);
    size_t tail = doc.caret;
    CHECK(!edit_replace(&doc, "~~~mermaid\nflowchart TD\nLast --> B\n~~~", 5));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 12, 0, 0, 1));
    CHECK(p.charts.overflow && !p.charts.thread && p.rows[0].chart == hot && !p.chart_error);
    edit_move(&doc, tail + 14, 0);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 80, 12, 0, 0, 0));
    CHECK(p.charts.thread && p.charts.active && strstr(p.charts.active->source, "Last -->"));
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 80, 12, 0, 0, 0));
    CHECK(p.rows[p.cursor].chart && strstr(p.rows[p.cursor].chart->source, "Last -->"));
    CHECK(!p.charts.thread && page_render(&p, &doc, "test", 80));
    edit_move(&doc, 0, 0);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 12, 0, 0, 0));
    if (p.charts.thread) charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 12, 0, 0, 0));
    CHECK(p.rows[0].chart && strstr(p.rows[0].chart->source, "A0 -->"));
    page_free(&p);
    edit_free(&doc);
    return 0;
}
#endif

static int chart_test(int bench)
{
    /* Match code_frames so timing samples do not request a different layout. */
    Page p = {0};
    Edit doc = {0};
    const char *input = "~~~Mermaid title=demo\nflowchart TD\nA[Hello] --> B[World]\n~~~\nafter";
    CHECK(!edit_init(&doc, input, strlen(input)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 30, 0, 0, 1));
#ifdef XIE_TUI_MERMAN
    CHECK(p.charts.thread && !p.rows[0].chart);
    CHECK(page_render(&p, &doc, " [1/1] Preview", 64) &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "Rendering Mermaid"));
    CHECK(page_render(&p, &doc, " Find: ", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, " Find: ") && !strstr(p.output.data, "Rendering Mermaid"));
    if (bench) CHECK(!code_frames(&p, &doc, 0));
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 30, 0, 0, 0));
    Chart *c = p.rows[0].chart;
    CHECK(c && c->rows >= 3 && !p.chart_error);
    p.graphics_hint = " tmux: text ";
    CHECK(page_render(&p, &doc, " [1/1] Preview", 64) &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "tmux: text") && !strstr(p.output.data, "Rendering Mermaid"));
    p.graphics_hint = NULL;
    if (bench) CHECK(!code_frames(&p, &doc, 1));
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "Hello") && strstr(p.output.data, "World"));
    CHECK(strstr(p.output.data, "after") && !strstr(p.output.data, "flowchart"));
    for (size_t i = 0; i < c->rows; i++) {
        size_t at = page_hit(&p, i, 0);
        CHECK(at < strlen(input) && page_layout(&p, &doc, VIEW_PREVIEW, at, 64, 30, 0, 0, 0));
        CHECK(p.cursor == i);
    }
    TableViewer viewer = {0};
    CHECK(page_table_open(&p, &viewer) && viewer.chart == c);
    CHECK(page_table_draw(&p, &viewer, 4, 3) && viewer.max_pan && viewer.last);
    page_table_scroll(&viewer, 1, 1);
    CHECK(viewer.pan == 1 && viewer.top == 1 && page_table_draw(&p, &viewer, 4, 3));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 30, 0, 0, 1));
    CHECK(p.rows[0].chart == c && !p.charts.thread);
#else
    (void)bench;
    CHECK(!p.charts.thread && p.chart_error && !p.rows[0].chart);
#endif
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, 0, 64, 30, 0, 0, 1));
    CHECK(!p.rows[0].chart && !p.chart_error);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 30, 0, 0, 1));
#ifdef XIE_TUI_MERMAN
    CHECK(!p.charts.thread && p.rows[0].chart == c && c->needed);
    Edit other;
    const char *second = "~~~mermaid\nflowchart TD\nX --> Y\n~~~";
    CHECK(!edit_init(&other, second, strlen(second)));
    CHECK(page_layout(&p, &other, VIEW_PREVIEW, 0, 64, 30, 0, 0, 1));
    CHECK(p.charts.thread && !p.rows[0].chart && !c->needed);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 30, 0, 0, 1));
    CHECK(p.rows[0].chart == c && p.charts.thread && !p.charts.active->needed);
    charts_finish(&p.charts);
    CHECK(!p.charts.thread && !p.charts.dirty && p.rows[0].chart == c);
    CHECK(page_layout(&p, &other, VIEW_PREVIEW, 0, 64, 30, 0, 0, 1));
    CHECK(!p.charts.thread && p.rows[0].chart && p.rows[0].chart != c);
    /* A distinct request must still finish as stale after the next edit. */
    edit_move(&other, 0, 0);
    edit_move(&other, other.text.len, 1);
    CHECK(!edit_replace(&other, "~~~mermaid\nflowchart TD\nZ --> W\n~~~", 1));
    CHECK(page_layout(&p, &other, VIEW_PREVIEW, 0, 64, 30, 0, 0, 1) && p.charts.thread);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 30, 0, 0, 1) && p.rows[0].chart == c);
    edit_free(&other);
#endif
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, "~~~mermaid\ninvalid chart\n~~~", 10));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 30, 0, 0, 1));
#ifdef XIE_TUI_MERMAN
    CHECK(p.charts.thread);
    charts_finish(&p.charts);
    CHECK(!p.charts.dirty && p.charts.thread);
    charts_finish(&p.charts);
#endif
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 30, 0, 0, 0));
    CHECK(p.chart_error && !p.rows[0].chart);
    CHECK(page_render(&p, &doc, " [1/1]", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "Mermaid source") && strstr(p.output.data, "invalid chart"));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int code_test(int bench)
{
    Page p = {0};
    Highlight *h = &p.highlight;
    Edit doc = {0};
    const char *old = "~~~python\n# previous\n~~~";
    const char *code =
        "---\ntitle: hello\n---\n~~~c\nint n = 42; /* 中文 */\n~~~\n~~~unknown\nreturn\n~~~";
    CHECK(!edit_init(&doc, old, strlen(old)));
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, 0, 64, 14, 0, 0, 1));
    CHECK(h->active && h->thread && worker_event(h->thread) != -1);
    CHECK(!highlight_line(h, 1));
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, code, 10));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 14, 0, 0, 1));
    CHECK(p.view.count == 9 && p.view.lines[1].frontmatter);
    if (bench) CHECK(!code_frames(&p, &doc, 0));
    CHECK(!highlight_finish(h, true) && !highlight_line(h, 1));
    CHECK(h->thread && highlight_finish(h, true));
    CHECK(h->thread && highlight_finish(h, true) && !h->active && !h->thread);
    const unsigned char *meta = highlight_line(h, 1), *c = highlight_line(h, 4);
    CHECK(meta && meta[0] == SYNTAX_PROPERTY);
    CHECK(c && c[0] == SYNTAX_TYPE && c[8] == SYNTAX_CONSTANT && c[15] == SYNTAX_COMMENT);
    CHECK(!highlight_line(h, 3) && !highlight_line(h, 7));
    if (bench) CHECK(!code_frames(&p, &doc, 1));
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033[38;5;81mint") && strstr(p.output.data, "\033[38;5;215m42"));
    CHECK(strstr(p.output.data, "\033[38;5;109m/* 中文 */") &&
          strstr(p.output.data, "\033[38;5;252mreturn"));
    CHECK(strstr(p.output.data, "\033[48;5;235m") && !strstr(p.output.data, "~~~"));
    CHECK(strstr(p.output.data, "frontmatter YAML") && strstr(p.output.data, "┌─"));
    CHECK(strstr(p.output.data, "│") && strstr(p.output.data, "┘"));
    CHECK(page_click(&p, 1, 2) == strlen("---\n"));
    term_theme_set(&p.theme, 3);
    CHECK(!strcmp(term_theme_name(p.theme.index), "Dracula"));
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033[38;2;139;233;253mint"));
    CHECK(strstr(p.output.data, "48;2;40;42;54m\033[2K"));
    CHECK(strstr(p.output.data, "\033[38;2;189;147;249m42"));
    if (bench) CHECK(!code_frames(&p, &doc, 1));
    term_theme_set(&p.theme, -1);
    CHECK(!strcmp(term_theme_name(p.theme.index), "Gaia Aether"));
    term_theme_set(&p.theme, p.theme.index + 1);
    CHECK(!p.theme.index);
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, 0, 64, 14, 0, 0, 0));
    CHECK(!h->thread && c == highlight_line(h, 4) && meta == highlight_line(h, 1));
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "~~~c") && strstr(p.output.data, "\033[38;5;81mint"));
    CHECK(!strstr(p.output.data, "frontmatter") && !strstr(p.output.data, "┌─"));
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, "+++\ntitle = '文档'\n+++\n正文", 20));
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 36, 10, 0, 1, 1));
    CHECK(page_render(&p, &doc, "test", 36) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "frontmatter TOML") && strstr(p.output.data, "+++"));
    CHECK(page_click(&p, 1, p.gutter + 2) == 4);
    edit_move(&doc, 4, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 36, 10, 0, 1, 0));
    CHECK(page_render(&p, &doc, "test", 36) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(!strstr(p.output.data, "frontmatter") && !strstr(p.output.data, "┌─"));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 8, 10, 0, 0, 0));
    CHECK(page_render(&p, &doc, "test", 8) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(!strstr(p.output.data, "┌─") && strstr(p.output.data, "+++"));
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, "intro\n~~~js\n中文\n~~~\n~~~\nunfinished", 30));
    edit_move(&doc, 0, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 32, 10, 0, 1, 1) && p.count == 6);
    CHECK(page_render(&p, &doc, "test", 32) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    char *start = strstr(p.output.data, "┌─");
    CHECK(start && strstr(start + 6, "┌─") && strstr(start, "└─") && !strstr(start, "frontmatter"));
    CHECK(strstr(p.output.data, "js") && strstr(p.output.data, "中文") &&
          strstr(p.output.data, "unfinished"));
    CHECK(page_click(&p, 2, p.gutter + 4) == strlen("intro\n~~~js\n中"));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 8, 10, 0, 0, 0));
    CHECK(page_render(&p, &doc, "test", 8) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(!strstr(p.output.data, "┌─") && strstr(p.output.data, "中文"));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int ams_test(void)
{
    const char *names[] = {"align",    "align*", "split",   "alignedat", "alignat",
                           "alignat*", "gather", "gather*", "gathered",  "smallmatrix"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        char input[256];
        const char *body = i < 3   ? "x&=1\\\\abc&=2"
                           : i < 6 ? "{2}x&=1&y&=3\\\\abc&=2&z&=4"
                           : i < 9 ? "x\\\\abc"
                                   : "a&b\\\\c&d";
        const char *expected = i < 3   ? "  x=1\nabc=2"
                               : i < 6 ? "  x=1y=3\nabc=2z=4"
                               : i < 9 ? " x \nabc"
                                       : "a  b\nc  d";
        snprintf(input, sizeof input, "$$\\begin{%s}%s\\end{%s}$$", names[i], body, names[i]);
        Edit doc;
        Page p = {0};
        CHECK(!edit_init(&doc, input, strlen(input)));
        CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 70, 12, 0, 0, 1));
        CHECK(p.view.count == 1 && p.count == 2 && !strcmp(p.view.lines[0].data, expected));
        page_free(&p);
        edit_free(&doc);
    }
    const char *bad = "$$\\begin{alignedat}{1}a&b&c\\end{alignedat}$$";
    Page p = {0};
    Edit doc;
    CHECK(!edit_init(&doc, bad, strlen(bad)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 70, 12, 0, 0, 1));
    CHECK(p.view.count == 1 && !strcmp(p.view.lines[0].data, bad));
    CHECK(page_render(&p, &doc, "test", 70) && p.math_error);
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int nested_grid_test(void)
{
    const char *src =
        "$$\\begin{cases}A=\\begin{pmatrix}1&\\alpha\\\\3&4\\end{pmatrix}+I&x>0"
        "\\\\0&x=0\\end{cases}$$\n\n"
        "B=$\\begin{bmatrix}a&\\begin{pmatrix}b&c\\end{pmatrix}\\\\d&e\\end{bmatrix}$\n\n"
        "$$\\begin{matrix}\\begin{cases}a&b\\end{pmatrix}&c\\end{matrix}$$";
    Edit doc;
    Page p = {0};
    CHECK(!edit_init(&doc, src, strlen(src)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 18, 0, 0, 1));
    CHECK(p.view.count == 5 && p.count == 6);
    ViewLine *l = p.view.lines;
    CHECK(strstr(l[0].data, "⎧ A=(1, α; 3, 4)+I  x>0") && strstr(l[0].data, "⎩ 0"));
    CHECK(!strcmp(l[2].data, "B=[a, (b, c); d, e]"));
    CHECK(strstr(l[4].data, "\\end{pmatrix}"));
    size_t pos = (size_t)(strstr(src, "\\alpha") - src);
    size_t visible = (size_t)(strstr(l[0].data, "α") - l[0].data);
    CHECK(view_source(l, visible) == pos && view_visible(l, pos) == visible);
    CHECK(view_source(l, visible + strlen("α")) == (size_t)(strstr(src, "\\\\3") - src));
    CHECK(page_render(&p, &doc, "test", 80) && p.math_error);
    edit_move(&doc, pos, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, pos, 80, 18, 0, 0, 1));
    CHECK(p.view.lines[0].expanded && p.view.lines[0].data == doc.text.data);
    page_free(&p);
    edit_free(&doc);

    char deep[512] = "$$";
    for (int i = 0; i < 10; i++) strcat(deep, "\\begin{matrix}");
    strcat(deep, "x");
    for (int i = 0; i < 10; i++) strcat(deep, "\\end{matrix}");
    strcat(deep, "$$");
    CHECK(!edit_init(&doc, deep, strlen(deep)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 18, 0, 0, 1));
    CHECK(p.view.count == 1 && p.view.lines[0].length == strlen(deep));
    CHECK(page_render(&p, &doc, "test", 80) && p.math_error);
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int inline_grid_test(void)
{
    const char *text =
        "A=$\\begin{pmatrix}1&2\\\\3&\\alpha\\end{pmatrix}$ 中文 $\\vec{v}+\\hat x+\\bar{y}$\n"
        "$\\begin{matrix}1&2\\end{cases}$\n\n"
        "$$\\begin{cases}1&x>0\\\\0&x=0\\\\-1&x<0\\end{cases}$$";
    Edit doc = {0};
    Page p = {0};
    CHECK(!edit_init(&doc, text, strlen(text)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 16, 0, 0, 1));
    CHECK(p.view.count == 4 && p.count == 6);
    ViewLine *line = p.view.lines;
    CHECK(!strcmp(line->data, "A=(1, 2; 3, α) 中文 v⃗+x̂+ȳ"));
    const char *v = strstr(line->data, "v⃗");
    int width = -1;
    CHECK(v && text_fit(v, 0, strlen("v⃗"), 1, &width) == strlen("v⃗") && width == 1);
    CHECK(view_source(line, (size_t)(v - line->data)) == (size_t)(strstr(text, "\\vec") - text));
    CHECK(view_source(line, 7) == (size_t)(strstr(text, "\\\\3") - text));
    CHECK(view_source(line, 9) == (size_t)(strstr(text, "3&") - text));
    CHECK(!strcmp(line[1].data, "$\\begin{matrix}1&2\\end{cases}$"));
    CHECK(strstr(line[3].data, "⎧") && strstr(line[3].data, "⎨") && strstr(line[3].data, "⎩"));
    page_free(&p);
    edit_free(&doc);

    char wide[512] = "$$\\begin{matrix}";
    for (int i = 0; i < 128; i++) strcat(wide, "1&");
    strcat(wide, "1\\end{matrix}$$");
    CHECK(!edit_init(&doc, wide, strlen(wide)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 12, 0, 0, 1));
    CHECK(p.view.count == 1 && p.view.lines[0].length == strlen(wide));
    CHECK(!memcmp(p.view.lines[0].data, wide, strlen(wide)));
    CHECK(page_render(&p, &doc, " [1/1] Preview", 64) && p.math_error);
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int grid_test(int bench)
{
    const char *text = "$$\\begin{bmatrix}1&\\alpha\\\\23&x^2\\end{bmatrix}$$\n\n"
                       "$$\n\\begin{vmatrix}\n甲 & b \\\\\nc & 12\n\\end{vmatrix}\n$$\n\n"
                       "$$f(x)=\\begin{cases}x^2&x\\ge0\\\\-x&x<0\\end{cases}$$\n\n"
                       "$$\\begin{aligned}a&=1\\\\long&=2\\end{aligned}$$\n\n"
                       "$$\\begin{pmatrix}1&2\\end{matrix}$$";
    Edit doc = {0};
    Page p = {0};
    CHECK(!edit_init(&doc, text, strlen(text)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 20, 0, 0, 1));
    CHECK(p.view.count == 14 && p.count == 17);
    ViewLine *l = p.view.lines;
    CHECK(!strcmp(l[0].data, "⎡ 1   α  ⎤\n⎣ 23  x² ⎦"));
    CHECK(!strcmp(l[4].data, "│ 甲  b  │") && !strcmp(l[5].data, "│ c   12 │"));
    CHECK(!strcmp(l[9].data, "f(x)=⎧ x²  x≥0\n     ⎩ -x  x<0"));
    CHECK(!strcmp(l[11].data, "   a=1\nlong=2"));
    CHECK(l[13].length == strlen(l[13].data) && strstr(l[13].data, "\\end{matrix}"));
    CHECK(page_render(&p, &doc, " [1/1] Preview", 64) && p.math_error);
    CHECK(!xie_buf_insert(&p.output, p.output.len, "", 1) && strstr(p.output.data, "⎣ 23  x² ⎦"));
    CHECK(p.rows[0].math_frame && p.rows[1].math_frame && !p.rows[2].math_frame);
    CHECK(strstr(p.output.data, " math ") && strstr(p.output.data, "┐") &&
          strstr(p.output.data, "┘"));
    size_t alpha = (size_t)(strstr(text, "\\alpha") - text);
    size_t x = (size_t)(strstr(text, "x^2") - text);
    CHECK(page_hit(&p, 0, 6) == alpha && page_hit(&p, 1, 6) == x);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, x, 9, 12, 0, 0, 0) && p.cursor == 1 && p.pan == 2);
    CHECK(page_click(&p, 1, 6) == x);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, x, 64, 12, 0, 0, 0) && !p.pan && p.cursor == 1);
    size_t caret = (size_t)(strstr(text, "甲") - text);
    edit_move(&doc, caret, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, caret, 64, 12, 0, 0, 0));
    CHECK(p.view.lines[2].expanded && p.view.lines[6].expanded && !p.view.lines[9].expanded);
    CHECK(!memcmp(p.view.lines[3].data, "\\begin", 6));
    edit_move(&doc, 0, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 64, 12, 0, 0, 0));
    CHECK(!p.view.lines[4].expanded && !strcmp(p.view.lines[4].data, "│ 甲  b  │"));
    CHECK(p.view.lines[0].expanded && !strcmp(doc.text.data, text));
    if (bench) {
        for (int mode = VIEW_SOURCE; mode <= VIEW_PREVIEW; mode++) {
            clock_t start = clock();
            for (int i = 0; i < 5000; i++) {
                CHECK(page_layout(&p, &doc, mode, 0, 64, 20, 0, 0, 1));
                CHECK(page_render(&p, &doc, " [1/1] Test", 64));
            }
            printf("grid mode=%d frames=5000 ms=%.2f bytes=%zu\n", mode,
                   (double)(clock() - start) * 1000 / CLOCKS_PER_SEC, p.output.len);
        }
    }
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int search_position_test(void)
{
    const char *src = "a\nb\nc\nd\n123456中文\nf\ng\nh\ni\nj";
    Edit doc;
    Page p = {.center_match = 1};
    CHECK(!edit_init(&doc, src, strlen(src)) && edit_find(&doc, "6中文", 0));
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, doc.caret, 8, 6, 0, 0, 1));
    CHECK(p.count == 11 && p.cursor == 5 && p.first == 2 && !p.center_match);
    edit_move(&doc, strlen(src), 0);
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, doc.caret, 8, 6, 0, 0, 0) && p.first == 6);
    edit_move(&doc, strlen(src) - 4, 0);
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, doc.caret, 8, 6, 0, 0, 0) && p.first == 6);
    p.center_match = 1;
    edit_move(&doc, 0, 0);
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, 0, 8, 6, 0, 0, 0) && !p.first);
    p.center_match = 1;
    edit_move(&doc, strlen(src), 0);
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, doc.caret, 8, 6, 0, 0, 0) && p.first == 6);
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int find_marks_test(void)
{
    const char *src =
        "中文 [说明](中文.md) **中文**\nnext $\\alpha$ end\n\n| a | b |\n|---|---|\n| 中文 | ok |";
    Page p = {0};
    Edit doc;
    CHECK(!edit_init(&doc, src, strlen(src)));
    CHECK(edit_find(&doc, "中文", 0) && doc.anchor == 0 && doc.caret == strlen("中文"));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 72, 20, 0, 0, 1));
    CHECK(page_render_find(&p, &doc, "test", 72, "中文") &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033[7m中文") && strstr(p.output.data, "\033[27;30;103m说明"));
    const char *second = strstr(p.output.data, "\033[27;30;103m中文");
    CHECK(second && strstr(second + 1, "\033[27;30;103m中文"));
    CHECK(!strstr(p.output.data, ".md") && !strstr(p.output.data, "\033[27;30;103mok"));
    CHECK(edit_find(&doc, "中文", 0) && doc.anchor == (size_t)(strstr(src, "中文.md") - src));
    CHECK(page_render_find(&p, &doc, "test", 72, "中文") &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033[7m说明"));
    CHECK(edit_find(&doc, "中文", 1) && doc.anchor == 0);
    edit_move(&doc, 0, 0);
    CHECK(page_render_find(&p, &doc, "test", 72, "alpha") &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033[27;30;103mα"));
    CHECK(page_render(&p, &doc, "test", 72) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(!strstr(p.output.data, "\033[27;30;103m"));
    page_free(&p);
    edit_free(&doc);

    src = "123456abcdef\nnext";
    CHECK(!edit_init(&doc, src, strlen(src)));
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, 0, 8, 10, 0, 0, 1) && p.count == 3);
    CHECK(page_render_find(&p, &doc, "test", 8, "abcdef\nne") &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033[27;30;103mab") &&
          strstr(p.output.data, "\033[27;30;103mcdef") &&
          strstr(p.output.data, "\033[27;30;103mne"));
    CHECK(page_render_find(&p, &doc, "test", 8, "absent") &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(!strstr(p.output.data, "\033[27;30;103m"));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int preview_return_test(void)
{
    Buffer b = {.mode = VIEW_HYBRID, .preview_edit = 1};
    CHECK(!edit_init(&b.doc, "", 0));
    CHECK(!edit_replace(&b.doc, "旧草稿", 1));
    buffer_checkpoint(&b);
    CHECK(!edit_replace(&b.doc, "new", 2));
    CHECK(!buffer_return(&b, 0) && b.preview_edit && !strcmp(b.doc.text.data, "旧草稿new"));
    CHECK(buffer_return(&b, 1) == 1 && !b.preview_edit && b.mode == VIEW_PREVIEW);
    CHECK(!strcmp(b.doc.text.data, "旧草稿") && !xie_undo_clean(&b.doc.history));
    b.preview_edit = 1;
    b.mode = VIEW_SOURCE;
    b.first = 9;
    edit_move(&b.doc, 3, 0);
    edit_move(&b.doc, 0, 1);
    buffer_checkpoint(&b);
    b.first = 2;
    CHECK(!edit_history(&b.doc, 0) && !edit_replace(&b.doc, "other", 3));
    CHECK(!buffer_return(&b, 0) && !strcmp(b.doc.text.data, "other"));
    CHECK(buffer_return(&b, 1) == 1 && b.mode == VIEW_PREVIEW && !b.preview_edit);
    CHECK(!strcmp(b.doc.text.data, "旧草稿") && !xie_undo_clean(&b.doc.history));
    CHECK(b.first == 9 && b.doc.anchor == 3 && !b.doc.caret);
    CHECK(edit_history(&b.doc, 1) && !edit_history(&b.doc, 0) && !b.doc.text.len);
    CHECK(!edit_history(&b.doc, 1) && !strcmp(b.doc.text.data, "旧草稿"));
    b.mode = VIEW_HYBRID;
    b.preview_edit = 1;
    CHECK(!edit_encode(&b.doc, &b.file.disk));
    xie_undo_mark_saved(&b.doc.history);
    buffer_checkpoint(&b);
    CHECK(!edit_history(&b.doc, 0) && !edit_replace(&b.doc, "replacement", 4));
    CHECK(buffer_return(&b, 1) == 1 && b.mode == VIEW_PREVIEW && !b.preview_edit);
    CHECK(xie_undo_clean(&b.doc.history) && !strcmp(b.doc.text.data, "旧草稿"));
    xie_buf_free(&b.file.disk);
    edit_free(&b.doc);
    return 0;
}

static int background_close_test(void)
{
    Tabs t = {0};
    CHECK(tabs_open(&t, NULL, VIEW_HYBRID));
    Buffer *draft = t.active;
    CHECK(!edit_replace(&draft->doc, "draft", 1));
    CHECK(tabs_open(&t, NULL, VIEW_PREVIEW));
    Buffer *shown = t.active;
    CHECK(!edit_replace(&shown->doc, "abcdefgh", 2));
    edit_move(&shown->doc, 1, 0);
    CHECK(tabs_jump(&t, 4));
    CHECK(t.visits >= 2 && t.trail[t.current].owner == shown);
    edit_move(&shown->doc, 6, 0);
    edit_move(&shown->doc, 7, 1);
    shown->first = 5;
    CHECK(t.alternate == draft);
    CHECK(tabs_history(&t, 0) && t.active == shown && t.alternate == draft);
    CHECK(tabs_history(&t, 0) && t.active == draft && t.alternate == shown);
    CHECK(tabs_history(&t, 1) && t.active == shown && t.alternate == draft);
    CHECK(tabs_history(&t, 1) && t.active == shown && t.alternate == draft);
    t.active = draft;
    tabs_close(&t);
    CHECK(!t.alternate && t.count == 1 && t.active == shown && shown->doc.caret == 7 &&
          shown->doc.anchor == 6 && shown->first == 5);
    CHECK(tabs_history(&t, 0) && t.active == shown && shown->doc.caret == 1);
    CHECK(tabs_history(&t, 1) && shown->doc.caret == 7 && shown->first == 5);
    tabs_free(&t);
    return 0;
}

static int alphabet_test(void)
{
    const char *src =
        "$\\mathbb{CHNPQRZx2}$\n"
        "$\\mathbf{Aa0\\mathrm{R}b}\\mathit{hi}$\n"
        "$\\mathcal{BEFHILMRego}\\mathscr{A}$\n"
        "$\\mathfrak{CHIRZ}\\mathsf{Ax1}\\mathtt{Az9}$\n"
        "$\\mathbb R+\\mathbf{\\hat x}+y$\n"
        "$\\boldsymbol{\\Gamma\\alpha\\partial\\phi\\pi Ω}\\bm{v}\\mathit{α}\\alpha$\n"
        "$\\mathbb{}$\n"
        "$$\\begin{matrix}\\mathbb{R}&\\mathcal{F}\\\\x&\\mathbf{A}\\end{matrix}$$";
    const char *expected[] = {"ℂℍℕℙℚℝℤ𝕩𝟚", "𝐀𝐚𝟎R𝐛ℎ𝑖",    "ℬℰℱℋℐℒℳℛℯℊℴ𝒜", "ℭℌℑℜℨ𝖠𝗑𝟣𝙰𝚣𝟿",
                              "ℝ+𝐱̂+y",     "𝚪𝛂𝛛𝛟𝛑 𝛀𝐯𝛼α", "$\\mathbb{}$", "ℝ  ℱ\nx  𝐀"};
    Edit doc;
    Page p = {0};
    CHECK(!edit_init(&doc, src, strlen(src)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 20, 0, 0, 1));
    CHECK(p.view.count == sizeof expected / sizeof *expected);
    for (size_t i = 0; i < p.view.count; i++) CHECK(!strcmp(p.view.lines[i].data, expected[i]));
    const ViewLine *l = &p.view.lines[0];
    size_t pos = (size_t)(strstr(src, "x2") - src);
    size_t at = strlen("ℂℍℕℙℚℝℤ");
    CHECK(view_source(l, at) == pos && view_visible(l, pos + 1) == at + 4);
    CHECK(page_hit(&p, 0, 7) == pos && page_hit(&p, 0, 8) == pos + 1);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 8, 20, 0, 0, 0));
    CHECK(p.count > 1 && p.rows[0].end == at + 4 && p.rows[1].start == at + 4);
    CHECK(page_render(&p, &doc, "test", 8));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int macro_test(void)
{
    const char *src = "before $\\pair{x}{y}$ after\n\n"
                      "\\newcommand{\\unit}{\\alpha}\n"
                      "\\newcommand{\\pair}[2]{#1+\\unit+#2}\n"
                      "\\newcommand{\\loop}{\\loop}\n\n"
                      "bad $\\loop$ and $\\pair{x}$\n\n"
                      "~~~tex\n\\newcommand{\\other}{hidden}\n~~~\n\n"
                      "example $\\other$\n\n$$\n\\pair{1}{2}\n$$";
    Edit doc;
    Page p = {0};
    CHECK(!edit_init(&doc, src, strlen(src)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 70, 24, 0, 0, 1));
    CHECK(p.view.count == 17 && !strcmp(p.view.lines[0].data, "before x+α+y after"));
    CHECK(view_source(&p.view.lines[0], 9) == (size_t)(strstr(src, "\\pair") - src));
    CHECK(strstr(p.view.lines[6].data, "$\\loop$") && strstr(p.view.lines[6].data, "$\\pair{x}$"));
    CHECK(strstr(p.view.lines[12].data, "$\\other$"));
    CHECK(!strcmp(p.view.lines[15].data, "1+α+2"));
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, 0, 70, 24, 0, 0, 1));
    CHECK(!p.charts.macros && p.view.lines[0].expanded);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 70, 24, 0, 0, 1));
    CHECK(p.view.lines[0].expanded && !strcmp(p.view.lines[15].data, "1+α+2"));
    page_free(&p);
    edit_free(&doc);

    src = "$\\power{x}$ $\\power[3]{y}$ $\\power[]{z}$\n\n"
          "\\newcommand{\\power}[2][2]{#2+#1}\n"
          "\\newcommand{\\pick}[1][\\alpha]{#1}\n\n"
          "$\\pick$ $\\pick[7]$ $\\power[3{x}$ $\\power[4]$";
    CHECK(!edit_init(&doc, src, strlen(src)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 70, 24, 0, 0, 1));
    CHECK(p.view.count == 6 && !strcmp(p.view.lines[0].data, "x+2 y+3 z+"));
    CHECK(!strcmp(p.view.lines[5].data, "α 7 $\\power[3{x}$ $\\power[4]$"));
    page_free(&p);
    edit_free(&doc);

    src = "\\newcommand{\\dup}[1]{#1#1#1#1#1#1#1#1#1}\n\n"
          "$\\dup{\\dup{\\dup{\\dup{\\dup{\\dup{x}}}}}}$";
    CHECK(!edit_init(&doc, src, strlen(src)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 70, 24, 0, 0, 1));
    CHECK(p.view.count == 3 && !strcmp(p.view.lines[2].data, strchr(src, '$')));
    page_free(&p);
    edit_free(&doc);

    src = "\\newcommand{\\unit}{\\alpha}\n\nvalue $\\unit$";
    CHECK(!edit_init(&doc, src, strlen(src)));
    p = (Page){0};
    p.charts.graphics = 1;
    for (int i = 0; i < 2; i++) {
        CHECK(page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 70, 24, 0, 0, 1));
        CHECK(p.view.count == 3 && !strcmp(p.view.lines[2].data, i ? "value β" : "value α"));
#ifdef XIE_RATEX
        CHECK(p.charts.thread && p.view.lines[2].rich.nformulas == 1);
        charts_finish(&p.charts);
        Chart *item = chart_inline(&p.charts, &p.view.lines[2], doc.text.data, 0);
        CHECK(item && item->pixels && !strcmp(item->source, i ? "{\\beta}" : "{\\alpha}"));
#endif
        if (!i) {
            size_t start = (size_t)(strstr(src, "alpha") - src);
            edit_move(&doc, start, 0);
            edit_move(&doc, start + 5, 1);
            CHECK(!edit_replace(&doc, "beta", 1));
        }
    }
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, "value $\\unit$", 2));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 70, 24, 0, 0, 1));
    CHECK(!p.charts.macros && p.view.count == 1 && !strcmp(p.view.lines[0].data, "value $\\unit$"));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int math_test(int bench)
{
    const char *text = "中文 $x_1^2 + \\alpha = \\sqrt{3}$ **end** [[note|别名]]\n"
                       "\n$$\\frac{a^2}{b_1}$$\n\n$$\n\\sum_{i=1}^{n} i + \\int_0^1 x\\,dx\n"
                       "\\lim_{x\\to0}\\frac{\\sin x}{x}\n$$\n\n"
                       "code `$x^2$` \\$x^2$ and $x*y*z$\n\n"
                       "$\\unknown{1}$ $\\frac{a}$\n\n"
                       "```tex\n$x^2$\n```\n";
    Page p = {0};
    Edit doc = {0};
    CHECK(!edit_init(&doc, text, strlen(text)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 100, 24, 0, 0, 1));
    CHECK(p.view.count == 17);
    ViewLine *l = p.view.lines;
    CHECK(l[0].length && !strcmp(l[0].data, "中文 x₁² + α = √(3) end 别名"));
    size_t alpha = (size_t)(strstr(text, "\\alpha") - text);
    size_t glyph = (size_t)(strstr(l[0].data, "α") - l[0].data);
    CHECK(view_source(l, glyph) == alpha && view_visible(l, alpha + 2) == glyph);
    CHECK(view_source(l, glyph + 2) == alpha + 6);
    size_t a, b;
    view_selection(l, alpha + 1, alpha + 3, &a, &b);
    CHECK(a == glyph && b == glyph + 2);
    CHECK(l->rich.nlinks == 1 &&
          view_source(l, l->rich.links[0].label) == (size_t)(strstr(text, "别名") - text));
    CHECK(!strcmp(l[2].data, "(a²)/(b₁)") && view_source(&l[2], l[2].length) == l[2].end);
    CHECK(p.count == 19 && p.rows[2].fraction == 2 && p.rows[3].fraction == -4 &&
          p.rows[4].fraction == 2);
    CHECK(page_hit(&p, 2, 0) == (size_t)(strstr(text, "a^2") - text));
    CHECK(page_hit(&p, 3, 3) == (size_t)(strstr(text, "}{b_1") - text));
    CHECK(page_click(&p, 4, 49) == (size_t)(strstr(text, "b_1") - text));
    CHECK(!l[4].length && !l[7].length);
    CHECK(!strcmp(l[5].data, "∑ᵢ₌₁ⁿ i + ∫₀¹ x dx"));
    CHECK(!strcmp(l[6].data, "lim_(x→0)(sin x)/(x)"));
    CHECK(!strcmp(l[9].data, "code $x^2$ $x^2$ and x*y*z"));
    CHECK(!strcmp(l[11].data, "$\\unknown{1}$ $\\frac{a}$"));
    CHECK(l[14].length == 5 && !memcmp(l[14].data, "$x^2$", 5));
    CHECK(page_render(&p, &doc, " [1/1] Preview", 100) && p.math_error);
    CHECK(!xie_buf_insert(&p.output, p.output.len, "", 1) && strstr(p.output.data, "Math source"));
    CHECK(strstr(p.output.data, "────") && strstr(p.output.data, "a²") &&
          strstr(p.output.data, "b₁"));
    CHECK(!p.rows[0].math_frame && p.rows[2].math_frame && p.rows[4].math_frame);
    CHECK(p.rows[6].math_frame && p.rows[9].math_frame && !p.rows[10].math_frame);
    CHECK(strstr(p.output.data, "┌ math ─") && strstr(p.output.data, "└──"));
    p.charts.math_mode = MATH_IMAGE;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 100, 24, 0, 1, 1));
    CHECK(page_render(&p, &doc, " Find: ", 100) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "└ Math: no graphics ─") && strstr(p.output.data, " Find: "));
    p.charts.math_mode = MATH_AUTO;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 100, 24, 0, 0, 1));
    l = p.view.lines;
    size_t den = page_hit(&p, 4, 0);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, den, 100, 24, 0, 0, 0) && p.cursor == 4);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, l[2].start, 100, 24, 0, 0, 0) && p.cursor == 2);
    size_t hit = l[5].start + 1;
    edit_move(&doc, hit, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, hit, 100, 24, 0, 0, 0));
    CHECK(p.view.lines[4].expanded && p.view.lines[6].expanded && p.view.lines[7].expanded);
    CHECK(!p.rows[6].math_frame && !p.rows[9].math_frame);
    CHECK(!memcmp(p.view.lines[5].data, "\\sum", 4));
    edit_move(&doc, 0, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 100, 24, 0, 0, 0));
    CHECK(!p.view.lines[5].expanded && strstr(p.view.lines[5].data, "∫"));
    CHECK(p.view.lines[0].expanded && !strcmp(doc.text.data, text));
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, 0, 100, 24, 0, 0, 1));
    CHECK(p.view.lines[2].expanded && !memcmp(p.view.lines[2].data, "$$\\frac", 7));
    size_t after = p.view.lines[2].end;
    edit_move(&doc, after, 0);
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, after, 100, 4, 0, 0, 0));
    p.first = p.cursor;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, after, 100, 4, 0, 0, 0));
    CHECK(p.cursor == 4 && p.first == 2 && p.rows[p.first].fraction == 2);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, after, 1, 4, 0, 0, 0));
    CHECK(!p.rows[p.cursor].fraction);
    if (bench) {
        for (int mode = VIEW_SOURCE; mode <= VIEW_PREVIEW; mode++) {
            clock_t start = clock();
            for (int i = 0; i < 5000; i++) {
                CHECK(page_layout(&p, &doc, mode, 0, 100, 24, 0, 0, 1));
                CHECK(page_render(&p, &doc, " [1/1] Test", 100));
            }
            printf("math mode=%d frames=5000 ms=%.2f bytes=%zu\n", mode,
                   (double)(clock() - start) * 1000 / CLOCKS_PER_SEC, p.output.len);
        }
    }
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int cell_structure_test(void)
{
    const char *src = "before\n\n| A | B |\n|:---|---:|\n| [[dest|中文]] | x\\|y |\n\nafter";
    const char *want =
        "before\n\n| A |  | B |\n|:---|:---:|---:|\n| [[dest|中文]] |  新| x\\|y |\n|  |  值|  |\n\nafter";
    Page p = {0};
    TableEdit t = {0};
    Edit doc;
    CHECK(!edit_init(&doc, src, strlen(src)));
    edit_move(&doc, (size_t)(strstr(src, "中文") - src), 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 60, 12, 0, 0, 1) &&
          cell_open(&t, &p, &doc));
    CHECK(cell_structure(&t, COLUMN_ADD) && t.col == 1 && t.row == 2 && !t.field.text.len);
    CHECK(!edit_replace(&t.field, "新", 1));
    CHECK(cell_structure(&t, COLUMN_ALIGN) && t.view.lines[1].cells[1].align == XIE_ALIGN_CENTER);
    CHECK(cell_structure(&t, ROW_ADD) && t.row == 3 && t.col == 1);
    CHECK(!edit_replace(&t.field, "值", 2));
    CHECK(!strcmp(doc.text.data, src) && cell_commit(&t, &doc, 3) && !strcmp(doc.text.data, want));
    cell_free(&t);
    CHECK(!edit_history(&doc, 0) && !strcmp(doc.text.data, src));
    CHECK(!edit_history(&doc, 1) && !strcmp(doc.text.data, want));
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 60, 12, 0, 0, 1) &&
          cell_open(&t, &p, &doc));
    CHECK(t.row == 3 && cell_move(&t, -1, 0) && t.col == 1);
    CHECK(cell_structure(&t, ROW_REMOVE) && t.row == 2);
    CHECK(cell_structure(&t, COLUMN_REMOVE) && !strcmp(t.field.text.data, "x\\|y"));
    CHECK(cell_commit(&t, &doc, 4) && !strcmp(doc.text.data, src));
    cell_free(&t);
    page_free(&p);
    edit_free(&doc);

    src = "A|B\n---|---\nx|y";
    CHECK(!edit_init(&doc, src, strlen(src)));
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 60, 12, 0, 0, 1) && cell_open(&t, &p, &doc));
    CHECK(!cell_structure(&t, ROW_REMOVE));
    CHECK(cell_structure(&t, COLUMN_REMOVE) && !strcmp(t.draft.text.data, "|B|\n|---|\n|y|"));
    CHECK(!cell_structure(&t, COLUMN_REMOVE));
    CHECK(cell_move(&t, 0, 1) && cell_structure(&t, ROW_REMOVE) && !t.row);
    CHECK(cell_structure(&t, ROW_ADD) && t.row == 2 && !t.field.text.len);
    CHECK(cell_structure(&t, COLUMN_ADD) && t.col == 1);
    CHECK(cell_structure(&t, COLUMN_ALIGN) && cell_structure(&t, COLUMN_ALIGN));
    CHECK(t.view.lines[1].cells[1].align == XIE_ALIGN_RIGHT);
    CHECK(cell_structure(&t, COLUMN_ALIGN) && t.view.lines[1].cells[1].align == XIE_ALIGN_LEFT);
    cell_free(&t);
    CHECK(!strcmp(doc.text.data, src));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int cell_edit_test(void)
{
    const char *src =
        "intro\n\n| A | B |\n|:---|---:|\n| [[a|中文]] | **bold** |\n| x\\|y |  |\n\nend";
    const char *want =
        "intro\n\n| A | B |\n|:---|---:|\n| [[a|中文]] | 新值 |\n| x\\|y |  ok|\n\nend";
    Edit doc;
    Page p = {0};
    Page display = {0};
    TableEdit t = {0};
    CHECK(!edit_init(&doc, src, strlen(src)));
    size_t at = (size_t)(strstr(src, "中文") - src);
    edit_move(&doc, at, 0);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, at, 50, 12, 0, 0, 1));
    CHECK(!cell_open(&t, &p, &doc));
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, at, 50, 12, 0, 0, 1));
    CHECK(cell_open(&t, &p, &doc) && t.row == 2 && !t.col);
    CHECK(!strcmp(t.field.text.data, "[[a|中文]]"));
    CHECK(cell_move(&t, 0, -1) && !t.row && !strcmp(t.field.text.data, "A"));
    CHECK(cell_move(&t, 0, 1) && cell_move(&t, 1, 0) && !strcmp(t.field.text.data, "**bold**"));
    CHECK(!edit_replace(&t.field, "bad|extra", 1) && !cell_move(&t, 1, 0));
    CHECK(!cell_commit(&t, &doc, 2) && !strcmp(doc.text.data, src));
    CHECK(!edit_history(&t.field, 0));
    edit_move(&t.field, 0, 0);
    edit_move(&t.field, t.field.text.len, 1);
    CHECK(!edit_replace(&t.field, "新值", 3) && cell_move(&t, 1, 0));
    CHECK(t.row == 3 && t.col == 0 && !strcmp(t.field.text.data, "x\\|y"));
    CHECK(cell_move(&t, 1, 0) && !t.field.text.len);
    CHECK(!edit_replace(&t.field, "ok", 4) && cell_draw(&t, &display, 48, 10, NULL));
    CHECK(!xie_buf_insert(&display.output, display.output.len, "", 1));
    CHECK(strstr(display.output.data, "Cell 3,2") && strstr(display.output.data, "新值"));
    CHECK(!strcmp(doc.text.data, src) && doc.caret == at);
    CHECK(cell_commit(&t, &doc, 5) && !strcmp(doc.text.data, want));
    cell_free(&t);
    CHECK(!edit_history(&doc, 0) && !strcmp(doc.text.data, src));
    CHECK(!edit_history(&doc, 1) && !strcmp(doc.text.data, want));
    edit_move(&doc, (size_t)(strstr(want, ":---") - want), 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 50, 12, 0, 0, 1));
    CHECK(cell_open(&t, &p, &doc) && !t.row && !t.col && !strcmp(t.field.text.data, "A"));
    cell_free(&t);
    edit_move(&doc, (size_t)(strstr(want, "---:") - want), 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 50, 12, 0, 0, 1));
    CHECK(cell_open(&t, &p, &doc) && !t.row && t.col == 1 && !strcmp(t.field.text.data, "B"));
    CHECK(!edit_replace(&t.field, "too|many|columns", 6) && !cell_move(&t, 1, 0));
    CHECK(cell_draw(&t, &display, 24, 6, " Invalid cell") &&
          !xie_buf_insert(&display.output, display.output.len, "", 1));
    CHECK(strstr(display.output.data, " Invalid") && !strcmp(doc.text.data, want));
    page_free(&display);
    cell_free(&t);
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int tall_header_test(void)
{
    const char *src = "|head<br>middle<br>末行|B|\n|---|---|\n|body|x|";
    Edit doc;
    Page p = {0};
    TableViewer v;
    CHECK(!edit_init(&doc, src, strlen(src)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 40, 8, 0, 0, 1));
    CHECK(p.table_count == 1 && p.view.lines[0].hard_rows == 3 && page_table_open(&p, &v));
    CHECK(page_table_draw(&p, &v, 40, 3) && v.height == 2 && v.last == 2);
    page_table_scroll(&v, 0, 1);
    CHECK(page_table_draw(&p, &v, 40, 3) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "middle") && strstr(p.output.data, "末行") &&
          !strstr(p.output.data, "head"));
    CHECK(page_table_draw(&p, &v, 40, 2) && v.height == 1 && v.last == 3);
    page_table_scroll(&v, 0, 10);
    CHECK(page_table_draw(&p, &v, 40, 2) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "body") && !strstr(p.output.data, "末行"));
    CHECK(page_table_draw(&p, &v, 40, 8) && !v.top && !v.last &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "head") && strstr(p.output.data, "末行") &&
          strstr(p.output.data, "body"));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int compact_table_test(void)
{
    const char *src = "|A|B|\n|---:|---|\n|甲乙丙丁<br>next|12345678|";
    Edit doc;
    Page p = {.compact_tables = 1};
    TableViewer v;
    CHECK(!edit_init(&doc, src, strlen(src)));
    size_t at = (size_t)(strstr(src, "丁") - src);
    edit_move(&doc, at, 0);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, at, 15, 10, 0, 0, 1));
    CHECK(p.table_count == 1 && p.count == 5 && p.cursor == 2);
    TuiTable *t = p.tables;
    CHECK(t->width == 15 && t->lines[2].count == 2 && t->lines[2].height == 2);
    CellSpan first = t->lines[2].cells[0].spans[0];
    CHECK(first.ellipsis == 5 && first.end - first.begin == strlen("甲") &&
          p.column == first.ellipsis);
    CHECK(table_hit(t, 2, 0, first.ellipsis, &p.view.lines[2]) ==
          (size_t)(strstr(src, "乙") - src));
    CHECK(page_render(&p, &doc, "test", 15) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "…") && strstr(p.output.data, "next") &&
          strstr(p.output.data, "123"));
    CHECK(!strstr(p.output.data, "乙") && !strstr(p.output.data, "456"));
    CHECK(strstr(p.output.data, "Table Enter") && page_hit(&p, 4, 0) == doc.text.len);
    edit_move(&doc, at + strlen("丁"), 1);
    CHECK(page_render_find(&p, &doc, "test", 15, "678") &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033[0;7m…") && strstr(p.output.data, "\033[0;30;103m…"));
    edit_move(&doc, at, 0);
    CHECK(page_table_open(&p, &v) && page_table_draw(&p, &v, 40, 9));
    CHECK(!xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "甲乙丙丁") && strstr(p.output.data, "12345678") &&
          strstr(p.output.data, "next"));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, at, 40, 10, 0, 0, 0) && p.table_count == 1);
    CHECK(!p.tables[0].lines[2].cells[0].spans[0].ellipsis && p.count == 4);
    CHECK(page_render(&p, &doc, "test", 40) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(!strstr(p.output.data, "Enter"));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, at, 14, 10, 0, 0, 0));
    CHECK(p.count == 1 && p.tables[0].collapsed && !p.cursor && !p.pan);
    CHECK(page_hit(&p, 0, 0) == 0 && page_hit(&p, 0, 13) == doc.text.len);
    size_t hit;
    CHECK(!page_text_hit(&p, 0, 2, &hit));
    CHECK(page_render(&p, &doc, "test", 14) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "Table Enter") && !strstr(p.output.data, "│"));
    CHECK(page_table_open(&p, &v) && v.table == 1 && page_table_draw(&p, &v, 40, 9));
    CHECK(!xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "甲乙丙丁") && strstr(p.output.data, "12345678"));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, at, 15, 10, 0, 0, 0));
    CHECK(!p.tables[0].collapsed && p.cursor == 2 && doc.caret == at);
    p.compact_tables = 0;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, at, 15, 10, 0, 0, 1) && p.count == 5 &&
          p.cursor == 3);
    p.compact_tables = 1;
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, "|A|B|\n|---|---|\n|12345678|1234567890123456|\nafter", 1));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 23, 10, 0, 0, 1));
    CHECK(p.table_count == 1 && p.tables[0].count == 2 && p.tables[0].width == 23);
    CHECK(p.tables[0].cols[0].width == 6 && p.tables[0].cols[1].width == 10);
    CHECK(p.count == 5 && p.cursor == 4 && !p.rows[4].table);
    CHECK(page_render(&p, &doc, "test", 23) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "[Enter full table]") && strstr(p.output.data, "after"));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int table_columns_test(void)
{
    const char *src = "| A | B | C | D |\n|---|---|---|---|\n|甲乙|12345678|42|last|";
    Page p = {0};
    Edit doc;
    TableViewer v;
    CHECK(!edit_init(&doc, src, strlen(src)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 16, 8, 0, 0, 1));
    CHECK(page_table_open(&p, &v) && v.table == 1 && p.table_count == 1);
    CHECK(page_table_draw(&p, &v, 12, 8) && v.max_pan == 21);
    page_table_column(&p, &v, 1);
    CHECK(v.pan == 7);
    page_table_scroll(&v, 4, 0);
    CHECK(v.pan == 11);
    page_table_column(&p, &v, 0);
    CHECK(v.pan == 7);
    page_table_column(&p, &v, 1);
    CHECK(v.pan == 18);
    page_table_column(&p, &v, 1);
    CHECK(v.pan == 21);
    page_table_column(&p, &v, 1);
    CHECK(v.pan == 21);
    page_table_column(&p, &v, 0);
    CHECK(v.pan == 18);
    CHECK(page_table_draw(&p, &v, 43, 8) && v.pan == 0);
    CHECK(!page_table_outside(&v, 5, 0) && !page_table_outside(&v, 37, 2));
    CHECK(page_table_outside(&v, 4, 1) && page_table_outside(&v, 38, 1));
    CHECK(page_table_outside(&v, 5, 3) && page_table_outside(&v, 5, 7));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int table_viewer_test(int bench)
{
    const char *text = "intro\n\n|A|B|\n|---|---|\n|FIRST|one|\n\nmiddle\n\n"
                       "|任务|尾列|\n|:---|---:|\n|[[项目|周末]]abcdefghij|top|\n"
                       "|next|2|\n|middle|3|\n|last|bottom|\n";
    Edit doc = {0};
    Page p = {0};
    TableViewer v = {0};
    CHECK(!edit_init(&doc, text, strlen(text)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 16, 3, 0, 0, 1));
    CHECK(p.table_count == 2 && !page_table_open(&p, &v));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 16, 20, 0, 0, 0));
    CHECK(page_table_open(&p, &v) && v.table == 1);
    CHECK(page_table_draw(&p, &v, 32, 6) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "FIRST") && !strstr(p.output.data, "周末"));
    size_t at = (size_t)(strstr(text, "middle|3") - text);
    edit_move(&doc, at - 1, 0);
    edit_move(&doc, at, 1);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, at, 16, 4, 0, 0, 0));
    CHECK(p.first && p.rows[p.first].table == 2 && p.rows[p.first].line > p.tables[1].first);
    size_t first = p.first, cursor = p.cursor, pan = p.pan;
    p.offset = 9;
    CHECK(page_table_open(&p, &v) && v.table == 2);
    CHECK(p.tables[1].natural_width == 27 && p.tables[1].width <= 16);
    CHECK(page_table_draw(&p, &v, 16, 5) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(v.height == 2 && v.last == 2 && v.max_pan == 11);
    CHECK(strstr(p.output.data, "任务") && strstr(p.output.data, "周末") &&
          strstr(p.output.data, "abcdefghij"));
    CHECK(!strstr(p.output.data, "项目") && !strstr(p.output.data, "bottom"));
    page_table_scroll(&v, 3, 99);
    CHECK(v.pan == 3 && v.top == 2);
    CHECK(page_table_draw(&p, &v, 16, 5) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "务") && strstr(p.output.data, "ast") &&
          !strstr(p.output.data, "ext"));
    page_table_scroll(&v, 99, 1);
    CHECK(v.pan == 11 && v.top == 2);
    CHECK(page_table_draw(&p, &v, 16, 5) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "尾列") && strstr(p.output.data, "bottom") &&
          !strstr(p.output.data, "top"));
    CHECK(page_table_draw(&p, &v, 42, 10) && !v.pan && !v.top && !v.last && !v.max_pan);
    CHECK(!xie_buf_insert(&p.output, p.output.len, "", 1) && strstr(p.output.data, "┼"));
    CHECK(p.offset == 9 && p.first == first && p.cursor == cursor && p.pan == pan);
    CHECK(doc.caret == at && doc.anchor == at - 1 && !strcmp(doc.text.data, text));
    if (bench) {
        p.offset = 0;
        for (int full = 0; full <= 1; full++) {
            clock_t start = clock();
            for (int i = 0; i < 10000; i++) {
                if (full)
                    CHECK(page_table_draw(&p, &v, 16, 4));
                else
                    CHECK(page_render(&p, &doc, "Table", 16));
            }
            printf("viewer=%d frames=10000 ms=%.2f bytes=%zu\n", full,
                   (double)(clock() - start) * 1000 / CLOCKS_PER_SEC, p.output.len);
        }
    }
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int tab_strip_test(int bench)
{
    Tabs t = {0};
    Page p = {.top = 1};
    for (int i = 0; i < 5; i++) CHECK(tabs_open(&t, NULL, VIEW_HYBRID));
    Buffer *b = t.active;
    b->file.path = note_join("", 0, "dir/中文长名称.md");
    CHECK(b->file.path && !edit_replace(&b->doc, "body", 1));
    CHECK(page_layout(&p, &b->doc, b->mode, 0, 25, 5, 0, 0, 1));
    int repeats = bench ? 10000 : 1;
    for (int strip = 0; strip < 2; strip++) {
        p.top = strip;
        clock_t start = clock();
        for (int i = 0; i < repeats; i++) {
            CHECK(page_render(&p, &b->doc, "status", 25));
            CHECK(page_tabs(&p, &t, 25));
        }
        if (bench)
            printf("strip=%d frames=%d ms=%.2f bytes=%zu\n", strip, repeats,
                   (double)(clock() - start) * 1000 / CLOCKS_PER_SEC, p.output.len);
    }
    CHECK(p.tab_first == 3 && p.tab_count == 2 && p.tab_width == 12);
    CHECK(!xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, " 5*中文长 × ") && !strstr(p.output.data, "名称"));
    CHECK(strstr(p.output.data, "\033[2;1H") && strstr(p.output.data, "\033[6;1H"));
    int close = 0;
    CHECK(page_tab_hit(&p, &t, 22, &close) == b && close);
    CHECK(page_tab_hit(&p, &t, 21, &close) == b && !close);
    CHECK(page_tab_hit(&p, &t, 23, &close) == b && !close);
    CHECK(page_tab_hit(&p, &t, 0, &close) == t.items[3] && !close);
    CHECK(!page_tab_hit(&p, &t, 24, &close) && !page_tab_hit(&p, &t, -1, &close));
    CHECK(tabs_visit(&t, t.items[0]));
    CHECK(page_tabs(&p, &t, 25) && !p.tab_first);
    CHECK(page_tab_hit(&p, &t, 10, &close) == t.active && close);
    p.top = 0;
    CHECK(page_tabs(&p, &t, 20) && !page_tab_hit(&p, &t, 10, &close));
    page_free(&p);
    tabs_free(&t);
    return 0;
}

static int sidebar_test(int bench)
{
    Sidebar s = {0};
    Tree *t = &s.tree;
    TreeNode node = {
        .name = "甲\033]52;bad\a", .length = strlen("甲\033]52;bad\a"), .state = NOTE_MODIFIED};
    size_t row = 0;
    t->nodes = &node;
    t->rows = &row;
    t->visible = t->count = 1;
    Page p = {0};
    Edit doc = {0};
    const char *text =
        "中文 abc def ghi jkl mno pqr stu vwx yz 0123456789 abc def ghi jkl mno pqr stu vwx yz";
    CHECK(!edit_init(&doc, text, strlen(text)));
    size_t lines = 0;
    for (int side = 0; side < 3; side++) {
        node.state = side == 2 ? NOTE_ADDED : NOTE_MODIFIED;
        int width = side ? 24 : 0;
        p.offset = side == 1 ? width : 0;
        int repeats = bench ? 10000 : 1;
        clock_t start = clock();
        for (int i = 0; i < repeats; i++) {
            CHECK(page_layout(&p, &doc, VIEW_SOURCE, 0, 80 - width, 24, 0, 0, 0));
            CHECK(page_render(&p, &doc, "status", 80));
            CHECK(page_tree(&p, &s, width, side == 2, 0, 80));
        }
        if (bench)
            printf("side=%d frames=%d ms=%.2f bytes=%zu\n", side, repeats,
                   (double)(clock() - start) * 1000 / CLOCKS_PER_SEC, p.output.len);
        CHECK(!xie_buf_insert(&p.output, p.output.len, "", 1));
        CHECK(strstr(p.output.data, "\033[24;1H") && strstr(p.output.data, "status"));
        if (!side) {
            CHECK(!strstr(p.output.data, "Files"));
            continue;
        }
        CHECK(strstr(p.output.data, side == 2 ? "\033[0;7m\033[32m+* 甲?]52;bad?"
                                              : "\033[0;7m\033[33mM* 甲?]52;bad?"));
        CHECK(!strstr(p.output.data, "\033]52"));
        CHECK(page_click(&p, 0, p.offset + 4) == strlen("中"));
        if (side == 1) {
            CHECK(strstr(p.output.data, "\033[1;25H\033[0m\033[2K"));
            CHECK(strstr(p.output.data, "\033[1;1H\033[0;37;44m Files"));
            lines = p.count;
        } else {
            CHECK(lines > 1 && p.count == lines);
            CHECK(strstr(p.output.data, "\033[1;1H\033[0m\033[2K"));
            CHECK(strstr(p.output.data, "\033[1;57H\033[0;37;44m Files"));
        }
    }
    page_free(&p);
    edit_free(&doc);
    return 0;
}

#ifdef XIE_RATEX
static int formula_overflow_test(void)
{
    char input[512] = "inline ";
    for (int i = 0; i < 33; i++) {
        char part[16];
        snprintf(part, sizeof part, "$x_{%d}$ ", i);
        strcat(input, part);
    }
    Page p = {0};
    Edit doc;
    CHECK(!edit_init(&doc, input, strlen(input)));
    p.charts.graphics = GRAPHICS_KITTY;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 48, 8, 0, 0, 1));
    CHECK(p.view.count == 1 && p.view.lines[0].rich.nformulas == 33 && p.charts.overflow);
    CHECK(!chart_inline(&p.charts, p.view.lines, input, 32));
    int jobs = 0;
    while (p.charts.thread && jobs++ < 33) charts_finish(&p.charts);
    CHECK(jobs == 32 && !p.charts.thread);
    edit_move(&doc, strlen(input) - 3, 0);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 48, 8, 0, 0, 0));
    CHECK(p.charts.thread && p.charts.expression == 32);
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, doc.caret, 48, 8, 0, 0, 0));
    Chart *last = chart_inline(&p.charts, p.view.lines, input, 32);
    CHECK(last && last->done && last->pixels && !strcmp(last->source, "x_{32}"));
    CHECK(page_render(&p, &doc, "test", 48));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int formula_table_test(void)
{
    const char *input = "| left | right |\n| --- | ---: |\n| before $abcdefgh$ after | 中文 $y$ |";
    Edit doc;
    Page p = {0};
    TableViewer v = {0};
    CHECK(!edit_init(&doc, input, strlen(input)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 12, 0, 0, 1));
    CHECK(!p.charts.thread && p.view.count == 3 && p.view.lines[2].rich.nformulas == 2);
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "abcdefgh") && !strstr(p.output.data, "\033_Ga=p,"));
    p.charts.graphics = 1;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 12, 0, 0, 1));
    int jobs = 0;
    while (p.charts.thread && jobs < 4) {
        charts_finish(&p.charts);
        jobs++;
    }
    CHECK(jobs == 2 && !p.charts.thread);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 64, 12, 0, 0, 0));
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "before") && strstr(p.output.data, "after") &&
          strstr(p.output.data, "中文"));
    CHECK(strstr(p.output.data, ",c=8,r=1\033\\") && strstr(p.output.data, ",c=1,r=1\033\\"));
    CHECK(!strstr(p.output.data, "abcdefgh"));
    size_t at = (size_t)(strstr(input, "$abcdefgh$") - input);
    edit_move(&doc, at, 0);
    edit_move(&doc, at + 10, 1);
    CHECK(page_render(&p, &doc, "test", 64) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "abcdefgh") && !strstr(p.output.data, ",c=8,r=1\033\\"));
    CHECK(strstr(p.output.data, ",c=1,r=1\033\\"));
    CHECK(page_table_open(&p, &v) && v.table);
    CHECK(page_table_draw(&p, &v, 64, 12) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, ",c=8,r=1\033\\") && !strstr(p.output.data, "abcdefgh"));
    CHECK(page_table_draw(&p, &v, 13, 8) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "abcd") && !strstr(p.output.data, "\033_Ga=p,"));
    page_table_scroll(&v, 11, 0);
    CHECK(page_table_draw(&p, &v, 13, 8) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "cdefgh") && !strstr(p.output.data, "\033_Ga=p,"));
    edit_move(&doc, 0, 0);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 16, 24, 0, 0, 0));
    CHECK(page_render(&p, &doc, "test", 16) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(p.table_count == 1 && p.tables[0].cols[0].width == 4);
    CHECK(!strstr(p.output.data, ",c=8,r=1\033\\") && strstr(p.output.data, "bcde") &&
          strstr(p.output.data, "fgh"));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

#include "app/formula.h"

static int stroke_test(void)
{
    const char *samples[] = {"\\cancel{\\phantom{MM}}", "\\bcancel{\\phantom{MM}}",
                             "\\xcancel{\\phantom{MM}}", "\\sout{\\phantom{MM}}"};
    for (int i = 0; i < 4; i++) {
        int w = 0, h = 0;
        unsigned char *pixels = formula_pixels(samples[i], true, &w, &h);
        CHECK(pixels && w > 10 && h > 10);
        unsigned corners = 0;
        int top = h, bottom = -1;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                if (pixels[4 * (y * w + x) + 3] < 32) continue;
                if (y < top) top = y;
                bottom = y;
                if (x < w / 3 || x >= 2 * w / 3) corners |= 1u << ((x >= w / 2) + 2 * (y >= h / 2));
            }
        free(pixels);
        if (i < 3)
            CHECK(corners == (i == 0 ? 6u : i == 1 ? 9u : 15u));
        else
            CHECK(bottom >= top && bottom - top <= 2 && (corners & 5) && (corners & 10));
    }
    /* Same glyph, with a closed Bezier ellipse overlaid on the second. */
    int w, h, ow, oh;
    unsigned char *plain = formula_pixels("\\iint", true, &w, &h);
    unsigned char *loop = formula_pixels("\\oiint", true, &ow, &oh);
    CHECK(plain && loop && w == ow && h == oh && w > 10 && h > 10);
    int added = 0;
    for (int i = 0; i < w * h; i++)
        if (!plain[4 * i + 3] && loop[4 * i + 3] > 64) added++;
    free(plain);
    free(loop);
    CHECK(added > 10);
    return 0;
}

static int formula_test(int bench)
{
    if (!bench) CHECK(!stroke_test());
    Page p = {0};
    p.charts.math_height = 4;
    Edit doc = {0};
    const char *input = "$$\\frac{1}{\\sqrt{x^2+1}}$$\n\n"
                        "$$\n\\begin{pmatrix}a&b\\\\c&d\\end{pmatrix}\n$$\n\n"
                        "$\\alpha_1$\n\n$x$ and $y$\n\n~~~tex\n$$a$$\n~~~";
    CHECK(!edit_init(&doc, input, strlen(input)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1));
    CHECK(!p.charts.thread && !p.rows[0].chart);
    p.charts.math_mode = MATH_IMAGE;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1));
    CHECK(page_render(&p, &doc, " [1/1]", 80) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "Math: no graphics"));
    p.charts.graphics = GRAPHICS_KITTY;
    p.charts.math_mode = MATH_UNICODE;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1) && !p.charts.thread);
    p.charts.math_mode = MATH_AUTO;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1));
    CHECK(p.charts.thread && !p.rows[0].chart);
    if (bench) CHECK(!code_frames(&p, &doc, 0));
    int jobs = 0;
    while (p.charts.thread && jobs < 8) {
        charts_finish(&p.charts);
        jobs++;
    }
    CHECK(jobs == 5 && !p.charts.thread);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0));
    int count = 0;
    for (size_t i = 0; i < p.count; i++) {
        Chart *c = p.rows[i].chart;
        if (!c || p.rows[i].part) continue;
        CHECK(c->formula == (count == 2 ? 1 : 2) && c->pixels && c->width > 10 && c->height > 10);
        CHECK(c->preview_height == 4 && (i + 4 >= p.count || p.rows[i + 4].chart != c));
        int ink = 0, paper = 0;
        for (int j = 0; j < c->width * c->height; j++) {
            ink |= c->pixels[4 * j] < 128;
            paper |= c->pixels[4 * j] == 255;
        }
        CHECK(ink && paper);
        count++;
    }
    CHECK(count == 3 && !p.chart_error);
    if (bench) {
        CHECK(!code_frames(&p, &doc, 1));
        page_clear_images(&p);
        CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0));
    }
    CHECK(page_render(&p, &doc, "test", 80) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033_Ga=t,f=32") && strstr(p.output.data, "$$a$$"));
    CHECK(p.view.count > 8 && p.view.lines[8].rich.nformulas == 2);
    const char *middle = strstr(p.output.data, " and ");
    CHECK(middle && strstr(middle, "\033_Ga=p,"));
    CHECK(strstr(p.output.data, ",c=1,r=1\033\\"));
    p.charts.math_mode = MATH_IMAGE;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1) && !p.charts.thread);
    CHECK(p.rows[0].chart && p.rows[0].chart->formula == 2);
    CHECK(p.rows[0].math_frame);
    for (size_t i = 0; i < p.count; i++) CHECK(!p.rows[i].chart || p.rows[i].chart->formula == 2);
    CHECK(page_render(&p, &doc, "test", 80) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033_Ga=p,") && !strstr(p.output.data, ",c=1,r=1\033\\"));
    p.charts.math_mode = MATH_UNICODE;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1) && !p.charts.thread);
    CHECK(page_render(&p, &doc, "test", 80) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(!strstr(p.output.data, "\033_Ga=p,") && strstr(p.output.data, "α"));
    p.charts.math_mode = MATH_AUTO;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1) && p.charts.thread);
    for (int i = 0; i < 5; i++) {
        CHECK(p.charts.thread);
        charts_finish(&p.charts);
    }
    CHECK(!p.charts.thread && page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0));
    CHECK(p.rows[0].chart && p.rows[0].chart->pixels);
    size_t at = (size_t)(strstr(input, "$x$") - input);
    edit_move(&doc, at, 0);
    edit_move(&doc, at + 3, 1);
    CHECK(page_render(&p, &doc, "test", 80) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "\033[7mx") && strstr(p.output.data, " and "));
    TableViewer v = {0};
    CHECK(page_table_open(&p, &v) && v.chart && v.chart->formula);
    CHECK(page_table_draw(&p, &v, 40, 12) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "Formula 1/") && strstr(p.output.data, "\033_Ga=p,"));
    edit_move(&doc, 1, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, 1, 80, 30, 0, 0, 1));
    CHECK(!p.rows[0].chart && p.view.lines[0].expanded);
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, 1, 80, 30, 0, 0, 1));
    CHECK(!p.charts.thread && !p.rows[0].chart);
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, "$$\\frac{$$", 3));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1) && p.charts.thread);
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0) && !p.rows[0].chart);
    CHECK(page_render(&p, &doc, " [1/1]", 80) && !p.chart_error && p.math_error);
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, "A $abcdefgh$ Z", 4));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 6, 15, 0, 0, 1) && p.charts.thread);
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 6, 15, 0, 0, 0));
    CHECK(page_render(&p, &doc, "test", 6) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(!strstr(p.output.data, "\033_Ga=p,") && strstr(p.output.data, "abcd") &&
          strstr(p.output.data, "efgh"));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 40, 15, 0, 0, 0));
    CHECK(page_render(&p, &doc, "test", 40) && !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, ",c=8,r=1\033\\") && !strstr(p.output.data, "abcdefgh"));
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, "$$x$$\nafter", 5));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 40, 15, 0, 0, 1) && p.charts.thread);
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 40, 15, 0, 0, 0));
    CHECK(p.rows[0].chart && p.rows[0].chart->formula == 2 && !p.rows[p.count - 1].chart);
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(
        &doc, "~~~LaTeX title\n\\sq{z}\n~~~\n\n\\newcommand{\\sq}[1]{#1^2}\n\n~~~math\nx", 6));
    p.charts.math_mode = MATH_IMAGE;
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1) && p.charts.thread);
    charts_finish(&p.charts);
    CHECK(!p.charts.thread && page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0));
    CHECK(p.count && p.rows[0].chart && p.rows[0].chart->pixels && p.rows[0].math_frame &&
          !strcmp(p.rows[0].chart->source, "{z^2}") && !p.rows[p.count - 1].chart);
    edit_move(&doc, 16, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, 1, 80, 30, 0, 0, 1) && p.view.lines[0].expanded &&
          !p.rows[0].chart && !p.charts.thread);
    edit_move(&doc, 0, 0);
    edit_move(&doc, doc.text.len, 1);
    CHECK(!edit_replace(&doc, "~~~math\n\\frac{\n~~~", 7));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 1) && p.charts.thread);
    charts_finish(&p.charts);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 80, 30, 0, 0, 0) && !p.rows[0].chart);
    CHECK(page_render(&p, &doc, " [1/1]", 80) && p.math_error && !p.chart_error);
    page_free(&p);
    edit_free(&doc);
    return 0;
}
#endif

static int heading_test(int bench)
{
    const char *src =
        "# 中文标题很长\n## [链接](hidden.md)\n### 第三\n#### four\n##### five\n###### six";
    Page p = {0};
    Edit doc;
    CHECK(!edit_init(&doc, src, strlen(src)));
    if (bench) {
        clock_t start = clock();
        for (int i = 0; i < 10000; i++) {
            CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 16, 12, 0, 0, 1));
            CHECK(page_render(&p, &doc, "test", 16));
        }
        printf("10000 heading layout+render %.2f ms, %zu bytes/frame\n",
               (clock() - start) * 1000.0 / CLOCKS_PER_SEC, p.output.len);
    } else {
        CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 16, 12, 0, 0, 1));
        CHECK(p.width == 12 && p.count == 7 && p.rows[0].indent == 2 && p.rows[1].indent == 2 &&
              p.rows[1].start == 15);
        CHECK(page_hit(&p, 0, 4) == strlen("# 中") && page_hit(&p, 1, 2) == strlen("# 中文标题很"));
        size_t link;
        CHECK(!page_text_hit(&p, 2, p.margin + 1, &link) &&
              page_text_hit(&p, 2, p.margin + 2, &link));
        CHECK(link == (size_t)(strstr(src, "链接") - src));
        CHECK(page_render_find(&p, &doc, "test", 16, "hidden.md") &&
              !xie_buf_insert(&p.output, p.output.len, "", 1));
        CHECK(strstr(p.output.data, "█ ") && strstr(p.output.data, "▌ ") &&
              strstr(p.output.data, "▎ "));
        CHECK(!strstr(strstr(p.output.data, "█ ") + 4, "█ ") &&
              strstr(p.output.data, "\033[27;30;103m链接"));
        CHECK(strstr(p.output.data, "\033[1;4;36m中") && strstr(p.output.data, "\033[1;35m第三"));
        CHECK(strstr(p.output.data, "\033[1;34m▌ ") && strstr(p.output.data, "\033[1mfour"));
        CHECK(strstr(p.output.data, "\033[1;3mfive") && strstr(p.output.data, "\033[1;2msix"));
        term_theme_set(&p.theme, 3);
        CHECK(page_render(&p, &doc, "test", 16) && !xie_buf_insert(&p.output, p.output.len, "", 1));
        CHECK(strstr(p.output.data, p.theme.role[SYNTAX_TYPE]) &&
              strstr(p.output.data, p.theme.role[SYNTAX_KEYWORD]));
        CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 3, 12, 0, 0, 0) && !p.rows[0].indent);
        CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 16, 12, 0, 0, 0) && !p.rows[0].indent);
        CHECK(p.view.lines[0].expanded && page_hit(&p, 0, 0) == 0);
        CHECK(page_layout(&p, &doc, VIEW_SOURCE, 0, 16, 12, 0, 0, 0));
        CHECK(page_render(&p, &doc, "test", 16) && !xie_buf_insert(&p.output, p.output.len, "", 1));
        CHECK(!strstr(p.output.data, "█ ") && strstr(p.output.data, "# 中文"));
        edit_move(&doc, 0, 0);
        edit_move(&doc, doc.text.len, 1);
        CHECK(!edit_replace(&doc, "一级\n===\n二级\n---\n正文", 1));
        CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 40, 12, 0, 0, 1));
        CHECK(p.count == 3 && p.rows[0].line == 0 && p.rows[1].line == 2 && p.rows[2].line == 4);
        CHECK(page_render(&p, &doc, "test", 40) && !xie_buf_insert(&p.output, p.output.len, "", 1));
        CHECK(strstr(p.output.data, "█ ") && strstr(p.output.data, "▌ ") &&
              !strstr(p.output.data, "===") && !strstr(p.output.data, "---"));
        edit_move(&doc, strlen("一级\n===\n二级\n-"), 0);
        CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 40, 12, 0, 0, 1));
        CHECK(p.count == 4 && p.view.lines[2].expanded && p.view.lines[3].expanded);
        edit_move(&doc, 0, 0);
        edit_move(&doc, doc.text.len, 1);
        CHECK(!edit_replace(&doc, "    # literal\n    [link](url)", 2));
        CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 40, 12, 0, 0, 1) && p.count == 2);
        CHECK(page_render(&p, &doc, "test", 40) && !xie_buf_insert(&p.output, p.output.len, "", 1));
        CHECK(strstr(p.output.data, "# literal") && strstr(p.output.data, "[link](url)") &&
              strstr(p.output.data, "│") && !strstr(p.output.data, "┌─"));
    }
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int typing_bench(void)
{
    /* Exercise the end of one wrapped line, not just short paragraphs. */
    size_t bytes = 1000000;
    char *long_line = malloc(bytes + 1);
    CHECK(long_line);
    memset(long_line, 'a', bytes);
    long_line[bytes] = 0;
    Page page = {0};
    Edit edit;
    CHECK(!edit_init(&edit, long_line, bytes));
    edit_move(&edit, bytes, 0);
    CHECK(page_layout(&page, &edit, VIEW_HYBRID, edit.caret, 100, 25, 88, 1, 1));
    CHECK(page.count > 10000);
    clock_t begin = clock();
    for (int i = 0; i < 32; i++) {
        int rebuild = 0;
        CHECK(!page_type(&page, &edit, i % 2 ? NULL : "字", 0, i + 1, &rebuild) && !rebuild);
        CHECK(page_layout(&page, &edit, VIEW_HYBRID, edit.caret, 100, 25, 88, 1, rebuild));
        CHECK(page_render(&page, &edit, "test", 100));
    }
    printf("1 MB wrapped line end: %.3f ms/key\n",
           (clock() - begin) * 1000.0 / CLOCKS_PER_SEC / 32);
    CHECK(edit.text.len == bytes && !memcmp(edit.text.data, long_line, bytes));
    page_free(&page);
    edit_free(&edit);
    free(long_line);
    const char sample[] = "中文段落和 **强调**，用于测试长文档中间连续编辑的开销。\n\n";
    size_t step = sizeof(sample) - 1;
    for (size_t limit = 1000000; limit <= 10000000; limit *= 10) {
        size_t n = limit / step * step;
        char *src = malloc(n + 1);
        CHECK(src);
        for (size_t i = 0; i < n; i += step) memcpy(src + i, sample, step);
        src[n] = 0;
        for (int local = 0; local <= 1; local++) {
            Page p = {0};
            Edit doc;
            CHECK(!edit_init(&doc, src, n));
            edit_move(&doc, n / step / 2 * step + 3, 0);
            clock_t start = clock();
            CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 100, 25, 88, 1, 1));
            clock_t ready = clock();
            for (int i = 0; i < 8; i++) {
                int rebuild = !local;
                CHECK(!page_type(&p, &doc, i % 2 ? NULL : "字", 0, i + 1, &rebuild));
                CHECK(rebuild == !local);
                CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 100, 25, 88, 1, rebuild));
                CHECK(page_render(&p, &doc, "test", 100));
            }
            printf("%zu bytes %s initial layout %.2f ms, edit+layout+render %.2f ms/key\n", n,
                   local ? "local" : "full", (ready - start) * 1000.0 / CLOCKS_PER_SEC,
                   (clock() - ready) * 1000.0 / CLOCKS_PER_SEC / 8);
            CHECK(doc.text.len == n && !memcmp(doc.text.data, src, n));
            ready = clock();
            for (int i = 0; i < 8; i++) {
                int rebuild = !local;
                edit_move(&doc, doc.caret - (i % 2 ? 9 : 3), 1);
                CHECK(!page_type(&p, &doc, i % 2 ? "中" : "新文字", 0, 20 + i, &rebuild));
                CHECK(rebuild == !local);
                CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 100, 25, 88, 1, rebuild));
                CHECK(page_render(&p, &doc, "test", 100));
            }
            printf("%zu bytes %s selection replacement %.2f ms/edit\n", n, local ? "local" : "full",
                   (clock() - ready) * 1000.0 / CLOCKS_PER_SEC / 8);
            CHECK(doc.text.len == n && !memcmp(doc.text.data, src, n));
            page_free(&p);
            edit_free(&doc);
        }
        free(src);
    }
    return 0;
}

static int typing_fallback(void)
{
    const char *src = "abc\nnew";
    const char *actions[] = {"# ", "|", "x", NULL, "x"};
    for (int i = 0; i < 5; i++) {
        Edit doc;
        Page p = {0};
        CHECK(!edit_init(&doc, src, strlen(src)));
        edit_move(&doc, i == 0 ? 0 : i == 3 ? 4 : 1, 0);
        if (i == 2) edit_move(&doc, 5, 1);
        ViewMode mode = i == 4 ? VIEW_PREVIEW : VIEW_HYBRID;
        CHECK(page_layout(&p, &doc, mode, doc.caret, 21, 30, 12, 1, 1));
        int rebuild = 0;
        int rc = page_type(&p, &doc, actions[i], 0, 1, &rebuild);
        if (i == 4) {
            CHECK(rc && !strcmp(src, doc.text.data));
        } else {
            CHECK(!rc && rebuild);
            CHECK(page_layout(&p, &doc, mode, doc.caret, 21, 30, 12, 1, rebuild));
            if (!i) CHECK(p.view.count && p.view.lines[0].kind == XIE_BLOCK_HEADING);
            if (i == 3) CHECK(p.view.count == 1 && !strcmp(doc.text.data, "abcnew"));
        }
        page_free(&p);
        edit_free(&doc);
    }
    return 0;
}

static int compare_layout(Page *p, Edit *doc, ViewMode mode, int cols, int rows)
{
    CHECK(p->cursor >= p->first && p->cursor - p->first < (size_t)p->height);
    /* A view switch may preserve the cursor's screen row by scrolling. */
    Page ref = {.first = p->first};
    CHECK(page_layout(&ref, doc, mode, doc->caret, cols, rows, 12, 1, 1));
    CHECK(p->view.count == ref.view.count && p->view.count > 0);
    for (size_t j = 0; j < ref.view.count; j++) {
        ViewLine *a = &p->view.lines[j], *b = &ref.view.lines[j];
        CHECK(a->start == b->start && a->end == b->end && a->base == b->base);
        CHECK(a->range_start == b->range_start && a->range_end == b->range_end);
        CHECK(a->expanded == b->expanded && a->length == b->length);
        CHECK(!a->length || !memcmp(a->data, b->data, a->length));
    }
    CHECK(p->count == ref.count && p->count && p->cursor == ref.cursor && p->column == ref.column);
    for (size_t j = 0; j < ref.count; j++)
        CHECK(p->rows[j].line == ref.rows[j].line && p->rows[j].start == ref.rows[j].start &&
              p->rows[j].end == ref.rows[j].end);
    CHECK(page_render(p, doc, "test", cols) && page_render(&ref, doc, "test", cols));
    if (p->output.len != ref.output.len || memcmp(p->output.data, ref.output.data, p->output.len)) {
        size_t off = 0;
        while (off < p->output.len && off < ref.output.len &&
               p->output.data[off] == ref.output.data[off])
            off++;
        fprintf(stderr, "offset=%zu first=%zu/%zu pan=%zu/%zu caret=%zu lengths=%zu/%zu\n", off,
                p->first, ref.first, p->pan, ref.pan, doc->caret, p->output.len, ref.output.len);
        return 1;
    }
    CHECK(p->output.len);
    page_free(&ref);
    return 0;
}

static unsigned typing_random(unsigned *state)
{
    unsigned x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *state = x;
}

static int typing_trial(unsigned seed, size_t *patched)
{
    static const char original[] = "# title\n\n中文 mixed text\nsecond line\n\n- task\n\n"
                                   "|a|b|\n|---|---|\n|one|two|\n\nend";
    const char *parts[] = {"a",   "中文",   "é",  "🚀",  " ",  "**bold**", "\n", "\n# new\n", "|",
                           "$x$", "[a](b)", "字", "abc", "\t", NULL,       NULL, NULL};
    unsigned state = seed;
    Edit doc;
    Page p = {0};
    CHECK(!edit_init(&doc, original, sizeof original - 1));
    ViewMode mode = VIEW_SOURCE;
    int cols = 0;
    for (unsigned i = 0; i < 48; i++) {
        if (i % 4 == 0) {
            mode = typing_random(&state) % 2 ? VIEW_HYBRID : VIEW_SOURCE;
            cols = 9 + (int)(typing_random(&state) % 48);
            edit_move(&doc, typing_random(&state) % (doc.text.len + 1), 0);
            if (typing_random(&state) % 4 == 0)
                edit_move(&doc, typing_random(&state) % (doc.text.len + 1), 1);
            CHECK(page_layout(&p, &doc, mode, doc.caret, cols, 128, 12, 1, i == 0));
        }
        const char *part = parts[typing_random(&state) % (sizeof parts / sizeof *parts)];
        int rebuild = 0;
        CHECK(!page_type(&p, &doc, part, typing_random(&state) % 2, i + 1, &rebuild));
        *patched += !rebuild;
        CHECK(page_layout(&p, &doc, mode, doc.caret, cols, 128, 12, 1, rebuild));
        if (compare_layout(&p, &doc, mode, cols, 128)) {
            fprintf(stderr, "seed=%u step=%u rebuild=%d mode=%d cols=%d text=[%s]\n", seed, i,
                    rebuild, mode, cols, doc.text.data);
            return 1;
        }
    }
    unsigned undone = 0;
    while (!edit_history(&doc, 0)) CHECK(++undone <= 48);
    CHECK(undone && doc.text.len == sizeof original - 1 &&
          !memcmp(doc.text.data, original, doc.text.len));
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int cancel_index(void *owner)
{
    return ++*(int *)owner >= 3;
}

static void release_projection(Relations *r)
{
    /* Snapshots and cache belong to the fixture across scans. */
    r->open = NULL;
    r->opened = 0;
    Picker p = {.links = *r};
    picker_free(&p);
}

static int index_trial(unsigned seed)
{
    const char *names[] = {"home.md", "a.md", "b.md", "sub/topic.md", "other/topic.md"};
    char *texts[] = {"[[a]]\n[[topic]]", "甲 [[home]]", "[go](home.md#h)", "[[home|回去]]",
                     "[[a]]"};
    char *edits[] = {"甲 [[home]]",
                     "乙 [[home]]",
                     "[[a]]\n[[home]] [[home]]",
                     "~~~\n[[home]]\n~~~",
                     "[go](home.md#x)",
                     "[[topic]]",
                     "[[sub/topic]]",
                     "",
                     "新\n\n[[b]]"};
    Snapshot notes[5];
    XieLinkCache cache = {0};
    char *root = note_absolute(".");
    CHECK(root);
    for (size_t i = 0; i < 5; i++) {
        notes[i] = (Snapshot){note_join(root, strlen(root), names[i]), texts[i]};
        CHECK(notes[i].path);
    }
    unsigned state = seed;
    for (unsigned step = 0; step < 32; step++) {
        size_t count = step < 4 ? 4 + (step == 2) : 4 + typing_random(&state) % 2;
        size_t focus = step < 4 ? 0 : typing_random(&state) % count;
        if (step == 1) notes[1].text = edits[1];
        if (step >= 4) {
            size_t changed = typing_random(&state) % count;
            notes[changed].text = edits[typing_random(&state) % (sizeof edits / sizeof *edits)];
        }
        Relations cold = {.root = root,
                          .focus = notes[focus].path,
                          .open = notes,
                          .opened = count,
                          .both = step < 4 || typing_random(&state) % 2};
        Relations warm = cold;
        warm.cache = &cache;
        if (step == 2) {
            Relations interrupted = warm;
            int calls = 0;
            interrupted.cancelled = cancel_index;
            interrupted.owner = &calls;
            IndexedNote **before = cache.notes;
            CHECK(before && !relations_inventory(&interrupted));
            CHECK(relations_scan(&interrupted) && calls >= 3);
            CHECK(cache.notes == before && cache.count == 4);
            release_projection(&interrupted);
        }
        CHECK(!relations_inventory(&warm) && !relations_inventory(&cold));
        CHECK(!relations_scan(&warm) && !relations_scan(&cold));
        CHECK(cache.count == count - !cold.both && cache.parsed + cache.reused == cache.count);
        if (step < 4) {
            CHECK(cache.reused == (step == 0 ? 0u : step == 1 ? 3u : 4u));
            CHECK(cold.references == (step == 2 ? 4u : 5u));
        }
        CHECK(warm.references == cold.references);
        for (size_t i = 0; i < cold.references; i++) {
            Reference a = warm.refs[i], b = cold.refs[i];
            CHECK(a.path && b.path && !strcmp(a.path, b.path));
            CHECK(a.context && b.context && !strcmp(a.context, b.context));
            CHECK(a.offset == b.offset && a.begin == b.begin && a.line == b.line &&
                  a.outgoing == b.outgoing);
        }
        release_projection(&warm);
        release_projection(&cold);
    }
    relations_cache_free(&cache);
    for (size_t i = 0; i < 5; i++) free(notes[i].path);
    free(root);
    return 0;
}

static uint64_t fuzz_ms(void)
{
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) abort();
    return (uint64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
#endif
}

#if defined(_WIN32) || defined(__linux__)
typedef struct {
    unsigned long long bytes, handles;
} Usage;

static int fuzz_usage(Usage *out)
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX mem = {0};
    DWORD count;
    HANDLE self = GetCurrentProcess();
    if (!GetProcessMemoryInfo(self, (PROCESS_MEMORY_COUNTERS *)&mem, sizeof mem) ||
        !GetProcessHandleCount(self, &count))
        return 0;
    *out = (Usage){mem.PrivateUsage, count};
#else
    FILE *f = fopen("/proc/self/smaps_rollup", "r");
    if (!f) return 0;
    char line[256];
    unsigned long long kb, clean = 0, dirty = 0;
    int seen = 0;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "Private_Clean: %llu kB", &kb) == 1) {
            clean = kb;
            seen |= 1;
        }
        if (sscanf(line, "Private_Dirty: %llu kB", &kb) == 1) {
            dirty = kb;
            seen |= 2;
        }
    }
    int valid = !ferror(f) && seen == 3;
    fclose(f);
    if (!valid) return 0;
    DIR *dir = opendir("/proc/self/fd");
    if (!dir) return 0;
    unsigned count = 0;
    struct dirent *entry;
    errno = 0;
    while ((entry = readdir(dir)))
        if (entry->d_name[0] != '.') count++;
    valid = !errno && count > 1;
    closedir(dir);
    if (!valid) return 0;
    *out = (Usage){(clean + dirty) * 1024, count - 1}; /* exclude opendir */
#endif
    return out->bytes && out->handles;
}

static int within_budget(Usage base, Usage peak)
{
    return peak.bytes <= base.bytes + 8ull * 1024 * 1024 && peak.handles <= base.handles + 4;
}

static int usage_test(void)
{
    Usage sample;
    CHECK(fuzz_usage(&sample));
    Usage base = {4096, 10}, peak = {4096 + 8 * 1024 * 1024, 14};
    CHECK(within_budget(base, peak));
    peak.bytes++;
    CHECK(!within_budget(base, peak));
    peak.bytes--;
    peak.handles++;
    CHECK(!within_budget(base, peak));
    return 0;
}
#endif

static int typing_fuzz(unsigned seconds, unsigned seed)
{
    uint64_t start = fuzz_ms(), elapsed, duration = (uint64_t)seconds * 1000;
    size_t patched = 0, trials = 0;
#if defined(_WIN32) || defined(__linux__)
    Usage base = {0}, peak = {0}, last = {0};
    unsigned samples = 0;
    uint64_t next = 3000;
#endif
    do {
        if (!(trials % 128)) CHECK(!index_trial(seed));
        CHECK(!typing_trial(seed, &patched));
        if (!++seed) seed = 1;
        trials++;
        elapsed = fuzz_ms() - start;
#if defined(_WIN32) || defined(__linux__)
        if (seconds >= 5 && (elapsed >= next || elapsed >= duration)) {
            CHECK(fuzz_usage(&last));
            if (!samples++) base = last;
            if (last.bytes > peak.bytes) peak.bytes = last.bytes;
            if (last.handles > peak.handles) peak.handles = last.handles;
            next = elapsed + 1000;
        }
#endif
    } while (elapsed < duration);
    CHECK(patched && patched < trials * 48);
    printf("%zu edits, %zu local reflows, %zu undo round trips, %zu index comparisons\n",
           trials * 48, patched, trials, ((trials + 127) / 128) * 32);
#if defined(_WIN32) || defined(__linux__)
    if (seconds >= 5) {
        printf(
            "%u samples, baseline/peak/final private bytes %llu/%llu/%llu, handles or fds %llu/%llu/%llu\n",
            samples, base.bytes, peak.bytes, last.bytes, base.handles, peak.handles, last.handles);
        CHECK(samples >= 2 && within_budget(base, peak));
    }
#else
    if (seconds >= 5) puts("resource sampling unavailable on this platform");
#endif
    return 0;
}

static int tab_layout_test(void)
{
    Tabs tabs = {0};
    Page p = {0};
    CHECK(tabs_open(&tabs, NULL, VIEW_PREVIEW));
    Buffer *a = tabs.active;
    CHECK(!edit_replace(&a->doc, "**alpha** 文字 multiline paragraph", 1));
    CHECK(page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1) && p.count == 1);
    TuiRow *rows = p.rows;
    uint64_t revision = p.charts.revision;
    CHECK(tabs_open(&tabs, NULL, VIEW_HYBRID));
    Buffer *b = tabs.active;
    CHECK(!edit_replace(&b->doc, "second", 2));
    CHECK(page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1) && p.previous.rows == rows);
    CHECK(p.previous.id == a->layout_id && p.charts.revision > revision);
    revision = p.charts.revision;
    CHECK(tabs_visit(&tabs, a) && page_buffer_layout(&p, &tabs, 0, 14, 14, 0, 0, 1));
    CHECK(p.count > 1 && p.charts.revision == revision && p.view.mode == VIEW_PREVIEW);
    CHECK(tabs_visit(&tabs, b) && page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    CHECK(p.count == 1 && p.charts.revision == revision);
    /* Same byte length and buffer address, different parsed display. */
    edit_move(&a->doc, 2, 0);
    edit_move(&a->doc, 7, 1);
    CHECK(!edit_replace(&a->doc, "bravo", 3));
    CHECK(tabs_visit(&tabs, a) && page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    CHECK(p.charts.revision > revision && p.view.lines[0].length >= 5 &&
          !memcmp(p.view.lines[0].data, "bravo", 5));
    b->mode = VIEW_SOURCE;
    CHECK(tabs_visit(&tabs, b) && page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    CHECK(p.view.mode == VIEW_SOURCE);
    tabs_close(&tabs);
    CHECK(tabs.active == a && page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    CHECK(!p.previous.rows && !p.previous.id);
    CHECK(tabs_open(&tabs, NULL, VIEW_HYBRID) && page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    CHECK(p.view.count == 1 && !p.view.lines[0].length);
    b = tabs.active;
    b->mode = VIEW_PREVIEW;
    CHECK(!edit_replace(&b->doc, "| A | B |\n|---|---|\n| abc | def |", 4));
    CHECK(page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1) && p.table_count == 1);
    TuiTable *table = p.tables;
    CHECK(tabs_visit(&tabs, a) && page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    CHECK(!p.table_count && p.previous.tables == table);
    revision = p.charts.revision;
    CHECK(tabs_visit(&tabs, b) && page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    CHECK(p.charts.revision == revision && p.table_count == 1 && p.tables == table);
    CHECK(!table->compact && table->last == 2);
    CHECK(tabs_visit(&tabs, a) && page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    p.compact_tables = 1;
    CHECK(tabs_visit(&tabs, b) && page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    CHECK(p.charts.revision > revision && p.table_count == 1 && p.tables[0].compact);
    CHECK(tabs_visit(&tabs, a) && page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    revision = p.charts.revision;
    p.charts.graphics = 1;
    CHECK(tabs_visit(&tabs, b) && page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    CHECK(p.charts.revision > revision && p.table_count == 1);
    page_free(&p);
    tabs_free(&tabs);
    return 0;
}

static int wrapped_edit_test(void)
{
    const char *src = "a# heading--abcdefghijk中ab\nnext";
    const size_t wide = (size_t)(strstr(src, "中") - src);
    Edit doc;
    Page p = {0};
    CHECK(!edit_init(&doc, src, strlen(src)));
    edit_move(&doc, wide, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 21, 30, 12, 1, 1));
    CHECK(p.count == 4 && p.rows[2].start == wide);
    const char *actions[] = {"x", "\xcc\x81", NULL, NULL, "!"};
    for (size_t i = 0; i < sizeof actions / sizeof *actions; i++) {
        int rebuild = 0;
        CHECK(!page_type(&p, &doc, actions[i], 0, i + 1, &rebuild) && !rebuild);
        CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 21, 30, 12, 1, rebuild));
        CHECK(!compare_layout(&p, &doc, VIEW_HYBRID, 21, 30));
    }
    /* A cached plain line can become a heading when the first byte is removed. */
    edit_move(&doc, 1, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 21, 30, 12, 1, 0));
    int rebuild = 0;
    CHECK(!page_type(&p, &doc, NULL, 0, 6, &rebuild) && rebuild);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 21, 30, 12, 1, rebuild));
    CHECK(p.view.count && p.view.lines[0].kind == XIE_BLOCK_HEADING);
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int typing_test(ViewMode mode)
{
    const char *src =
        "# title\n\nfirst\n中文段落 abc\nnext\n\n- [ ] [link](a)\n\n| a | b |\n|---|---|\n| x | y |\n";
    const char *actions[] = {"长长长长长长长长长长长长", NULL, NULL, "字", "\n"};
    Edit doc;
    Page p = {0};
    CHECK(!edit_init(&doc, src, strlen(src)));
    edit_move(&doc, strstr(src, "中文") - src + 3, 0);
    CHECK(page_layout(&p, &doc, mode, doc.caret, 21, 30, 12, 1, 1));
    for (int i = 0; i < 5; i++) {
        int rebuild = 0;
        if (i == 1 || i == 3) {
            edit_move(&doc, doc.caret + (i == 1 ? -30 : 3), 1);
            CHECK(page_layout(&p, &doc, mode, doc.caret, 21, 30, 12, 1, 1));
        }
        CHECK(!page_type(&p, &doc, actions[i], i == 2, i + 1, &rebuild));
        CHECK(rebuild == (i == 4));
        CHECK(page_layout(&p, &doc, mode, doc.caret, 21, 30, 12, 1, rebuild));
        CHECK(p.view.count > 6 && !compare_layout(&p, &doc, mode, 21, 30));
    }
    page_free(&p);
    edit_free(&doc);
    return 0;
}

static int drag_scroll_test(void)
{
    Page p = {.offset = 8, .side = 8};
    Edit e;
    const char *src = "a\nb\nc\nd\ne\nf\ng";
    CHECK(!edit_init(&e, src, strlen(src)));
    CHECK(page_layout(&p, &e, VIEW_PREVIEW, 0, 24, 5, 0, 0, 1));
    CHECK(p.count == 7 && p.first == 0 && p.cursor == 0);
    page_wheel(&p, &e, 1);
    CHECK(page_layout(&p, &e, VIEW_PREVIEW, e.caret, 24, 5, 0, 0, 0));
    CHECK(p.first == 3 && p.cursor == 3 && e.caret == 6);
    page_wheel(&p, &e, 1);
    CHECK(page_layout(&p, &e, VIEW_PREVIEW, e.caret, 24, 5, 0, 0, 0));
    CHECK(p.first == 3 && p.cursor == 6 && e.caret == e.text.len - 1);
    page_wheel(&p, &e, 0);
    CHECK(page_layout(&p, &e, VIEW_PREVIEW, e.caret, 24, 5, 0, 0, 0));
    CHECK(!p.first && p.cursor == 3 && e.caret == 6);
    page_wheel(&p, &e, 0);
    CHECK(!p.first && !e.caret && !e.anchor && !e.history.count);
    page_free(&p);
    Edit wrapped;
    const char *long_line = "中文中文中文中文中文中文中文中文";
    CHECK(!edit_init(&wrapped, long_line, strlen(long_line)));
    CHECK(page_layout(&p, &wrapped, VIEW_SOURCE, 0, 24, 5, 4, 0, 1));
    CHECK(p.count == 8 && p.rows[3].line == 0);
    page_wheel(&p, &wrapped, 1);
    CHECK(page_layout(&p, &wrapped, VIEW_SOURCE, wrapped.caret, 24, 5, 4, 0, 0));
    CHECK(p.first == 3 && p.cursor == 3 && wrapped.caret == 18);
    page_free(&p);
    edit_free(&wrapped);
    p = (Page){.offset = 8, .side = 8};
    Drag drag = {.active = 1};
    CHECK(page_layout(&p, &e, VIEW_HYBRID, 0, 24, 4, 0, 0, 1));
    CHECK(p.height == 3 && p.count == 7 && p.margin == 2);
    page_drag(&drag, &p, &e, 10, 2, 100);
    CHECK(e.caret == 4 && !e.anchor && drag.deadline == 350);
    page_drag(&drag, &p, &e, 11, 3, 300);
    page_drag_tick(&drag, &p, &e, 349);
    CHECK(e.caret == 5 && drag.deadline == 350);
    page_drag_tick(&drag, &p, &e, 350);
    CHECK(e.caret == 7 && !e.anchor && drag.deadline == 420);
    CHECK(page_layout(&p, &e, VIEW_HYBRID, e.caret, 24, 4, 0, 0, 0) && p.first == 1);
    page_drag_tick(&drag, &p, &e, 420);
    CHECK(e.caret == 9 && drag.deadline == 490);
    CHECK(page_layout(&p, &e, VIEW_HYBRID, e.caret, 24, 4, 0, 0, 0) && p.first == 2);
    page_drag(&drag, &p, &e, 7, 2, 450);
    page_drag_tick(&drag, &p, &e, 500);
    CHECK(!drag.deadline && e.caret == 9);
    page_drag(&drag, &p, &e, 10, 0, 510);
    CHECK(drag.deadline == 760 && e.caret == 4);
    page_drag(&drag, &p, &e, 10, 1, 520);
    CHECK(!drag.deadline && e.caret == 6);
    page_drag(&drag, &p, &e, 10, 0, 530);
    page_drag_tick(&drag, &p, &e, 780);
    CHECK(e.caret == 2 && drag.deadline == 850);
    CHECK(page_layout(&p, &e, VIEW_HYBRID, e.caret, 24, 4, 0, 0, 0) && p.first == 1);
    page_drag_tick(&drag, &p, &e, 850);
    CHECK(!e.caret && !e.anchor && !drag.deadline && !e.history.count);
    CHECK(!strcmp(e.text.data, src));
    page_free(&p);
    edit_free(&e);
    return 0;
}

static int fit_boundaries(void)
{
    const char *parts[] = {"\n", "\t", "\x1b", "\x7f", "中", "😀", "\xcc\x81"};
    for (size_t at = 0; at < 17; at++) {
        for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) {
            char s[48];
            memset(s, 'x', sizeof s);
            memcpy(s + 1 + at, parts[i], strlen(parts[i]));
            for (int limit = 0; limit <= 24; limit++) {
                size_t end = 1;
                int col = 0, actual = -1;
                while (end < sizeof s && s[end] != '\n') {
                    size_t n;
                    int w = abs(text_cells(s + end, &n, col));
                    if (col + w > limit) break;
                    end += n;
                    col += w;
                }
                CHECK(text_fit(s, 1, sizeof s, limit, &actual) == end && actual == col);
            }
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    CHECK(!fit_boundaries());
#ifdef XIE_TEST_MODULES
    if (argc == 2 && !strcmp(argv[1], "--lazy")) {
        CHECK(!GetModuleHandleW(L"xie-project-1.dll"));
        CHECK(!GetModuleHandleW(L"xie-render-1.dll"));
        const SyntaxLanguage *lang = syntax_language("c", 1);
        CHECK(lang && GetModuleHandleW(L"xie-project-1.dll"));
        unsigned char *roles = syntax_parse(lang, "int x;", 6);
        CHECK(roles);
        free(roles);
        CHECK(!GetModuleHandleW(L"xie-render-1.dll"));
        CHECK(!formula_test(0));
        CHECK(GetModuleHandleW(L"xie-render-1.dll"));
        return 0;
    }
#endif
#ifdef XIE_RATEX
    CHECK(!formula_overflow_test());
    CHECK(!formula_table_test());
    if (argc == 2 && !strcmp(argv[1], "--formula")) return formula_test(0);
    if (argc == 2 && !strcmp(argv[1], "--formula-bench")) return formula_test(1);
#endif
#if defined(_WIN32) || defined(__linux__)
    if (argc == 2 && !strcmp(argv[1], "--usage")) return usage_test();
#endif
    if (argc >= 3 && !strcmp(argv[1], "--typing-fuzz"))
        return typing_fuzz((unsigned)atoi(argv[2]),
                           argc > 3 ? (unsigned)strtoul(argv[3], NULL, 10) : 1);
    if (argc == 2 && !strcmp(argv[1], "--heading-bench")) return heading_test(1);
    if (argc == 2 && !strcmp(argv[1], "--typing-bench")) return typing_bench();
    if (argc == 2 && !strcmp(argv[1], "--strip-bench")) return tab_strip_test(1);
    if (argc == 2 && !strcmp(argv[1], "--tree-bench")) return sidebar_test(1);
    if (argc == 2 && !strcmp(argv[1], "--table-bench")) return table_viewer_test(1);
    if (argc == 2 && !strcmp(argv[1], "--math-bench")) return math_test(1);
    if (argc == 2 && !strcmp(argv[1], "--grid-bench")) return grid_test(1);
    if (argc == 2 && !strcmp(argv[1], "--code-bench")) return code_test(1);
#ifdef XIE_TUI_MERMAN
    if (argc >= 2 && !strcmp(argv[1], "--chart-png"))
        return argc == 2 ? png_test() : png_files(argc - 2, argv + 2);
    if (argc == 2 && !strcmp(argv[1], "--chart-bench")) return chart_test(1);
    CHECK(!chart_families());
    if (argc == 2 && !strcmp(argv[1], "--chart-gallery")) return chart_gallery();
#endif
    if (argc == 2 && !strcmp(argv[1], "--folds-bench")) return folds_test(1);
    if (argc == 2 && !strcmp(argv[1], "--html-bench")) return html_test(1);
    CHECK(!html_table_test());
    CHECK(!folds_test(0));
    CHECK(!html_test(0));
    if (argc == 2 && !strcmp(argv[1], "--image-bench")) return image_test(1);
    CHECK(!image_test(0));
    CHECK(!chart_test(0));
#ifdef XIE_TUI_MERMAN
    CHECK(!chart_edit_test());
    CHECK(!chart_cache_test());
#endif
    CHECK(!code_test(0));
    CHECK(!ams_test());
    CHECK(!nested_grid_test());
    CHECK(!inline_grid_test());
    CHECK(!index_trial(4));
    CHECK(!tab_layout_test());
    CHECK(!typing_fallback());
    CHECK(!wrapped_edit_test());
    CHECK(!typing_test(VIEW_HYBRID));
    CHECK(!typing_test(VIEW_SOURCE));
    CHECK(!drag_scroll_test());
    CHECK(!grid_test(0));
    {
        Page task = {.offset = 12, .side = 12};
        Edit note;
        const char *src = "here\n- [ ] 跨行内容很长很长";
        CHECK(!edit_init(&note, src, strlen(src)));
        CHECK(page_layout(&task, &note, VIEW_HYBRID, 0, 32, 10, 10, 1, 1));
        CHECK(task.count >= 3 && task.rows[1].indent == 4 && task.rows[2].start);
        int x = task.offset + task.gutter + task.margin;
        CHECK(!page_task_hit(&task, 1, x - 1) && page_task_hit(&task, 1, x));
        CHECK(page_task_hit(&task, 1, x + 1) && page_task_hit(&task, 1, x + 2));
        CHECK(!page_task_hit(&task, 1, x + 3) && !page_task_hit(&task, 2, x));
        CHECK(!page_task_hit(&task, 0, x) && !page_task_hit(&task, task.count, x));
        CHECK(page_layout(&task, &note, VIEW_PREVIEW, 0, 32, 10, 10, 1, 0));
        CHECK(!page_task_hit(&task, 1, x));
        CHECK(page_layout(&task, &note, VIEW_HYBRID, 0, 5, 10, 0, 0, 0));
        CHECK(task.rows[1].indent == 0 && !page_task_hit(&task, 1, task.offset));
        page_free(&task);
        edit_free(&note);
    }
    CHECK(!search_position_test());
    CHECK(!find_marks_test());
    CHECK(!preview_return_test());
    CHECK(!background_close_test());
    CHECK(!alphabet_test());
    CHECK(!macro_test());
    CHECK(!math_test(0));
    CHECK(!cell_structure_test());
    CHECK(!cell_edit_test());
    {
        Page p = {0};
        Edit doc;
        const char *src = "intro\n- root\n  + child\n    * leaf\n    - [ ] 中文中文中文";
        CHECK(!edit_init(&doc, src, strlen(src)));
        CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 16, 10, 0, 0, 1) && p.width == 12 &&
              p.count >= 7);
        CHECK(p.rows[1].indent == 2 && p.rows[2].indent == 4 && p.rows[3].indent == 6);
        CHECK(p.rows[4].indent == 8 && p.rows[5].indent == 8 && p.rows[5].start == 6);
        int x = p.margin + 4;
        CHECK(!page_task_hit(&p, 4, x - 1) && page_task_hit(&p, 4, x) &&
              page_task_hit(&p, 4, x + 2));
        CHECK(!page_task_hit(&p, 4, x + 3) && !page_task_hit(&p, 5, x));
        CHECK(page_render(&p, &doc, "test", 16) && !xie_buf_insert(&p.output, p.output.len, "", 1));
        CHECK(strstr(p.output.data, "• ") && strstr(p.output.data, "◦ ") &&
              strstr(p.output.data, "▪ "));
        CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 6, 10, 0, 0, 0) && p.rows[4].indent == 4);
        page_free(&p);
        edit_free(&doc);
    }
    {
        Page p = {0};
        Edit doc;
        const char *src = "intro\n001. root\n  12) [ ] 中文中文中文";
        CHECK(!edit_init(&doc, src, strlen(src)));
        CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 18, 10, 0, 0, 1) && p.count == 5);
        CHECK(p.rows[2].indent == 2 && p.rows[3].indent == 10 && p.rows[4].indent == 10);
        CHECK(page_hit(&p, 3, 10) == (size_t)(strstr(src, "中文") - src) + 6);
        int x = p.margin + 6;
        CHECK(!page_task_hit(&p, 2, x - 1) && page_task_hit(&p, 2, x) &&
              page_task_hit(&p, 2, x + 2));
        CHECK(!page_task_hit(&p, 2, x + 3) && !page_task_hit(&p, 3, x));
        CHECK(page_render(&p, &doc, "test", 18) && !xie_buf_insert(&p.output, p.output.len, "", 1));
        CHECK(strstr(p.output.data, "\033[36m001.") && strstr(p.output.data, "\033[36m12)"));
        CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 6, 10, 0, 0, 0) && p.rows[3].indent == 2);
        page_free(&p);
        edit_free(&doc);
    }
    CHECK(!heading_test(0));
    CHECK(!tall_header_test());
    CHECK(!compact_table_test());
    CHECK(!table_columns_test());
    CHECK(!table_viewer_test(0));
    CHECK(!tab_strip_test(0));
    CHECK(!sidebar_test(0));
    CHECK(!wiki_test());
    Edit doc = {0};
    Page p = {0};
    const char *text = "甲乙abc\n# 中文\n- [x] done\n[link](hidden)\n\033]52;payload\a\n";
    CHECK(!edit_init(&doc, text, strlen(text)));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 32, 14, 4, 0, 1));
    CHECK(p.count > 6 && p.rows[0].end == 6 && p.rows[1].start == 6);
    CHECK(page_hit(&p, 0, 2) == 3 && page_hit(&p, 1, 2) == 8);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 6, 100, 14, 88, 1, 0));
    CHECK(p.cursor == 0 && p.column == 4 && p.gutter == 2 && p.margin == 5);
    CHECK(page_render(&p, &doc, "status", 100));
    CHECK(strstr(p.output.data, "中文") && strstr(p.output.data, "[x] ") &&
          strstr(p.output.data, "link"));
    CHECK(!strstr(p.output.data, "hidden") && !strstr(p.output.data, "\033]52") &&
          !strchr(p.output.data, 7));
    CHECK(edit_find(&doc, "hidden", 0));
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, doc.caret, 80, 12, 0, 0, 0));
    CHECK(p.view.lines[3].expanded && !p.view.lines[1].expanded && p.width == 76);
    CHECK(page_render(&p, &doc, "ok", 80) && strstr(p.output.data, "hidden"));
    CHECK(!strcmp(doc.text.data, text));
    edit_free(&doc);
    const char *code = "~~~\n0123456789abcdef\n~~~\nend";
    CHECK(!edit_init(&doc, code, strlen(code)));
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, 18, 12, 3, 0, 0, 1));
    CHECK(p.count == 4 && p.cursor == 1 && p.pan && page_render(&p, &doc, "ok", 12));
    CHECK(strstr(p.output.data, "789abcde"));
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, doc.text.len, 12, 3, 0, 0, 0));
    CHECK(p.first == 2 && !p.pan && page_render(&p, &doc, "ok", 12) &&
          strstr(p.output.data, "end"));
    edit_free(&doc);
    const char *table = "lead\n\n|任务|状态|费用|\n|:---|:---:|---:|\n"
                        "|[[计划|周末]]|甲\\|乙丙丁|32|\n\nend";
    p.first = 0;
    CHECK(!edit_init(&doc, table, strlen(table)));
    size_t alias = (size_t)(strstr(table, "周末") - table);
    size_t next = (size_t)(strstr(table, "丙") - table);
    size_t price = (size_t)(strstr(table, "32") - table);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, next, 24, 14, 8, 0, 1));
    CHECK(p.table_count == 1 && p.tables[0].count == 3 && p.tables[0].width == 24);
    CHECK(p.tables[0].cols[1].width == 6 && p.tables[0].lines[2].height == 2);
    CHECK(p.cursor == 5 && p.column == 10 && p.rows[5].part == 1);
    CHECK(page_hit(&p, 4, 2) == alias && page_hit(&p, 5, 10) == next);
    size_t clicked;
    CHECK(page_text_hit(&p, 0, p.margin + 3, &clicked) && clicked == 3);
    CHECK(!page_text_hit(&p, 0, p.margin + 4, &clicked));
    CHECK(page_text_hit(&p, 4, 3, &clicked) && clicked == alias);
    CHECK(!page_text_hit(&p, 4, 6, &clicked) && !page_text_hit(&p, 5, 3, &clicked));
    CHECK(!page_text_hit(&p, 3, 3, &clicked) && page_text_hit(&p, 5, 10, &clicked) &&
          clicked == next);
    CHECK(page_hit(&p, 4, 20) == price && page_hit(&p, 5, 20) >= next);
    CHECK(page_render(&p, &doc, "ok", 24) && strstr(p.output.data, "┼") &&
          strstr(p.output.data, "周末"));
    CHECK(!strstr(p.output.data, "计划") && strstr(p.output.data, "丙丁"));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, price, 24, 14, 8, 0, 0) && p.cursor == 4 &&
          p.column == 20);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, price, 15, 14, 8, 0, 0) && p.pan > 0);
    CHECK(page_render(&p, &doc, "ok", 15) && strstr(p.output.data, "32") &&
          strstr(p.output.data, "lead"));
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, price, 50, 14, 8, 0, 0) && !p.pan);
    CHECK(p.tables[0].lines[2].height == 1 && p.width == 8 && p.count == 7);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 24, 14, 8, 0, 0) && p.table_count == 1);
    size_t enter = page_hit(&p, 2, 0);
    edit_move(&doc, enter, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, enter, 24, 14, 8, 0, 0) && p.cursor == 2 &&
          p.first == 0);
    CHECK(!p.table_count && p.view.lines[4].expanded && p.rows[4].end == p.view.lines[4].length);
    edit_move(&doc, alias, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, alias, 24, 14, 8, 0, 0) && !p.table_count);
    CHECK(p.view.lines[2].expanded && p.view.lines[4].expanded && !strcmp(doc.text.data, table));
    edit_move(&doc, price, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, price, 13, 14, 8, 0, 0) && p.pan && p.cursor == 4);
    CHECK(page_render(&p, &doc, "ok", 13) && strstr(p.output.data, "lead"));
    edit_move(&doc, 0, 0);
    CHECK(page_layout(&p, &doc, VIEW_HYBRID, 0, 24, 14, 8, 0, 0) && p.table_count && !p.pan);
    CHECK(page_layout(&p, &doc, VIEW_SOURCE, 0, 24, 14, 8, 0, 0) && !p.table_count &&
          p.view.lines[2].expanded);
    edit_free(&doc);
    page_free(&p);
    const char *reading_text = "甲乙丙丁\n[名](hidden)\n末尾";
    CHECK(!edit_init(&doc, reading_text, strlen(reading_text)));
    Reading reading = {0};
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, 0, 40, 6, 4, 0, 1) && p.count == 4);
    reading_lines(&reading, &doc);
    CHECK(reading.lines && !doc.anchor && doc.caret == 13 && !reading.cursor);
    reading_scroll(&reading, &doc, &p, 1, 1);
    CHECK(reading.cursor == 6 && !doc.anchor && doc.caret == 13);
    CHECK(page_layout(&p, &doc, VIEW_PREVIEW, reading.cursor, 40, 6, 4, 0, 0) && p.cursor == 1);
    reading_scroll(&reading, &doc, &p, 1, 1);
    CHECK(doc.caret == strlen("甲乙丙丁\n[名](hidden)\n") && !doc.anchor);
    reading_position(&reading, &doc, doc.text.len);
    CHECK(doc.caret == doc.text.len && !doc.anchor);
    reading_lines(&reading, &doc);
    CHECK(!reading.lines && doc.anchor == doc.text.len && doc.caret == doc.anchor);
    reading_lines(&reading, &doc);
    CHECK(doc.anchor == strlen("甲乙丙丁\n[名](hidden)\n") && doc.caret == doc.text.len);
    reading_position(&reading, &doc, 6);
    CHECK(doc.anchor == doc.text.len && !doc.caret && reading.cursor == 6);
    reading_lines(&reading, &doc);
    CHECK(doc.caret == 6 && doc.anchor == 6 && xie_undo_clean(&doc.history));
    CHECK(!strcmp(doc.text.data, reading_text) && edit_history(&doc, 0));
    edit_free(&doc);
    page_free(&p);
    Storage file = {.path = "tui-check-fixture.md"};
    FILE *fp = note_create(file.path);
    CHECK(fp);
    const char raw[] = "\xef\xbb\xbf"
                       "A\r\n";
    CHECK(fwrite(raw, 1, sizeof raw - 1, fp) == sizeof raw - 1 && !fclose(fp));
    CHECK(storage_load(&file, &doc) && doc.bom && doc.eol == XIE_EOL_CRLF);
    FILE *reader = note_open(file.path);
    NoteStamp original, opened, replaced;
    CHECK(reader && note_stamp(file.path, &original) && note_stream_stamp(reader, &opened));
    CHECK(!memcmp(&opened, &original, sizeof opened));
    CHECK(!edit_replace(&doc, "中", 1) && storage_save(&file, &doc, NULL) == 1 &&
          xie_undo_clean(&doc.history));
    CHECK(note_stamp(file.path, &replaced) && note_stream_stamp(reader, &opened));
    CHECK(opened.device == original.device && opened.file == original.file &&
          opened.size == original.size && replaced.size == original.size + 3);
    char previous[32] = {0};
    CHECK(fread(previous, 1, sizeof previous, reader) == sizeof raw - 1 &&
          !memcmp(previous, raw, sizeof raw - 1));
    CHECK(!fclose(reader));
    CHECK(file.disk.len == sizeof raw + 2 &&
          !memcmp(file.disk.data, "\xef\xbb\xbf中A\r\n", file.disk.len));
    CHECK(!edit_replace(&doc, "B", 2));
    fp = fopen(file.path, "ab");
    CHECK(fp && fputc('!', fp) != EOF && !fclose(fp));
    CHECK(storage_save(&file, &doc, NULL) < 0 && !xie_undo_clean(&doc.history));
    CHECK(!strcmp(doc.text.data, "中BA\n") && storage_load(&file, &doc) &&
          !strcmp(doc.text.data, "中A\n!"));
    CHECK(!remove(file.path));
    CHECK(!storage_reload(&file, &doc) && !strcmp(doc.text.data, "中A\n!"));
    /* A missing file and a newly created empty file both contain zero bytes. */
    StorageConflict removed = {0};
    CHECK(!edit_replace(&doc, "local", 3));
    CHECK(storage_save(&file, &doc, &removed) == -1 && removed.owner == &file && !removed.exists);
    fp = fopen(file.path, "wbx");
    CHECK(fp && !fclose(fp));
    CHECK(storage_confirm(&file, &doc, &removed) == -1 && !removed.owner);
    CHECK(!xie_undo_clean(&doc.history) && !strcmp(doc.text.data, "local中A\n!"));
    fp = note_open(file.path);
    CHECK(fp && fgetc(fp) == EOF && feof(fp) && !fclose(fp));
    CHECK(storage_save(&file, &doc, &removed) == -1 && removed.exists && !removed.bytes.len);
    storage_cancel(&removed);
    CHECK(!storage_confirm(&file, &doc, &removed) && !xie_undo_clean(&doc.history));
    CHECK(storage_save(&file, &doc, &removed) == -1 && removed.exists);
    CHECK(!remove(file.path) && storage_confirm(&file, &doc, &removed) == -1);
    CHECK(!note_exists(file.path) && !xie_undo_clean(&doc.history));
    xie_buf_free(&file.disk);
    edit_free(&doc);
    Tabs tabs = {0};
    CHECK(tabs_open(&tabs, NULL, VIEW_SOURCE));
    Buffer *one = tabs.active;
    CHECK(!edit_replace(
        &one->doc,
        "[[tui-target#&#x76EE;标|跳转]]\n[label](tui-target.md?view=raw#%E7%9B%AE%E6%A0%87)\nA[^n]\n[^n]: B",
        1));
    edit_move(&one->doc, 0, 0);
    edit_move(&one->doc, 3, 1);
    View view = {0};
    CHECK(!view_build(&view, &one->doc, one->mode) && view.count == 4);
    one->first = 1;
    CHECK(!tabs_follow(&tabs, &view.lines[2], view.lines[2].start + 2, NULL));
    CHECK(one->doc.caret == view.lines[3].start);
    one->first = 3;
    CHECK(tabs_history(&tabs, 0) && tabs.active == one && one->first == 1);
    CHECK(one->doc.anchor == 0 && one->doc.caret == 3 && !tabs_history(&tabs, 0));
    CHECK(tabs_history(&tabs, 1) && one->doc.caret == view.lines[3].start && one->first == 3);
    CHECK(tabs_jump(&tabs, one->doc.caret) && tabs.visits == 2);
    CHECK(!tabs_follow(&tabs, &view.lines[3], one->doc.caret, NULL));
    CHECK(one->doc.caret == view.lines[2].start + 1);
    CHECK(tabs_history(&tabs, 0) && one->doc.caret == view.lines[3].start);
    CHECK(tabs_jump(&tabs, 0) && !tabs_history(&tabs, 1));
    one->first = 0;
    edit_move(&one->doc, 0, 0);
    edit_move(&one->doc, 3, 1);
    CHECK(tabs_open(&tabs, "tui-target.md", VIEW_HYBRID));
    Buffer *two = tabs.active;
    CHECK(two != one && !two->file.exists && !edit_replace(&two->doc, "intro\n# 目标", 2));
    CHECK(tabs_history(&tabs, 0) && tabs.active == one);
    CHECK(!tabs_follow(&tabs, &view.lines[0], 3, NULL));
    CHECK(tabs.count == 2 && tabs.active == two && two->doc.caret == 6);
    CHECK(tabs_history(&tabs, 0) && tabs.active == one && one->doc.anchor == 0 &&
          one->doc.caret == 3);
    edit_move(&two->doc, 0, 0);
    CHECK(!tabs_follow(&tabs, &view.lines[1], view.lines[1].start + 2, NULL) && tabs.active == two);
    CHECK(two->doc.caret == 6 && tabs.count == 2);
    CHECK(tabs_history(&tabs, 0) && tabs_history(&tabs, 1) && tabs.active == two);
    CHECK(tabs_history(&tabs, 0) && tabs_open(&tabs, NULL, VIEW_PREVIEW));
    CHECK(!tabs_history(&tabs, 1));
    tabs_close(&tabs);
    CHECK(tabs.active == one && one->mode == VIEW_SOURCE);
    view_free(&view);
    CHECK(!edit_history(&one->doc, 0) && !one->doc.text.len);
    tabs_close(&tabs);
    CHECK(tabs.active == two && !tabs_history(&tabs, 0) &&
          !strcmp(two->doc.text.data, "intro\n# 目标"));
    CHECK(tabs_reference(&tabs, two->file.path, 0, "wrong", 0) == -1 && tabs.active == two);
    Picker list = {0};
    CHECK(picker_open(&list, &tabs, HEADINGS, NULL) && list.visible == 1);
    CHECK(!strcmp(picker_label(&list, 0), "目标"));
    edit_move(&two->doc, 0, 0);
    CHECK(picker_enter(&list, &tabs) == 1 && two->doc.caret == 6);
    Scans scans = {0};
    CHECK(scan_event(&scans) == -1);
    CHECK(scan_start(&scans, &list, &tabs, QUICK, "."));
    CHECK(list.loading && list.visible == 1 && list.items[0].tab == two &&
          scan_event(&scans) != -1);
    scan_cancel(&scans);
    CHECK(picker_open(&list, &tabs, HEADINGS, NULL));
    CHECK(scan_finish(&scans, &list, &tabs, "") && list.kind == HEADINGS && !list.loading);
    CHECK(!make_dir("tui-picker") && !make_dir("tui-picker/sub"));
    fp = note_create("tui-picker/sub/Alpha.md");
    CHECK(fp && fputs("# A\n# A\n# \033]52;bad\a\n", fp) >= 0 && !fclose(fp));
    Tabs project = {0};
    Sidebar sidebar = {0};
    {
        const char *target = "tui-picker/sub/Alpha.md";
        Tabs tree_tabs = {0};
        CHECK(tabs_open(&tree_tabs, NULL, VIEW_PREVIEW));
        Buffer *first = tree_tabs.active;
        CHECK(tabs_open(&tree_tabs, NULL, VIEW_SOURCE));
        Buffer *other = tree_tabs.active;
        CHECK(tabs_visit(&tree_tabs, first));
        CHECK(!tabs_tree_open(&tree_tabs, "tui-picker/missing.md", 0));
        CHECK(tree_tabs.active == first && tree_tabs.visits == 3 && tree_tabs.count == 2);
        CHECK(tabs_tree_open(&tree_tabs, target, 0));
        Buffer *loaded = tree_tabs.active;
        CHECK(tree_tabs.alternate == other);
        CHECK(tree_tabs.count == 2 && tree_tabs.items[0] == loaded && tree_tabs.items[1] == other);
        CHECK(loaded->mode == VIEW_PREVIEW && loaded->file.exists && loaded->doc.text.len);
        CHECK(tabs_history(&tree_tabs, 0) && tree_tabs.active == other &&
              !tabs_history(&tree_tabs, 0));
        CHECK(tree_tabs.alternate == loaded);
        CHECK(tabs_tree_open(&tree_tabs, target, 0) && tree_tabs.active == loaded &&
              tree_tabs.count == 2);
        CHECK(tabs_history(&tree_tabs, 0) && tree_tabs.active == other);
        tabs_free(&tree_tabs);
        for (int reason = 0; reason < 5; reason++) {
            CHECK(tabs_open(&tree_tabs, NULL, VIEW_SOURCE));
            Buffer *draft = tree_tabs.active;
            if (reason == 1) draft->from_stdin = 1;
            if (reason == 2) draft->file.external = 1;
            if (reason >= 3) CHECK(!edit_replace(&draft->doc, "保留", 1));
            if (reason == 4) {
                draft->preview_edit = 1;
                buffer_checkpoint(draft);
                CHECK(!edit_history(&draft->doc, 0) && xie_undo_clean(&draft->doc.history));
            }
            CHECK(tabs_tree_open(&tree_tabs, target, reason == 0));
            CHECK(tree_tabs.count == 2 && tree_tabs.items[1] == tree_tabs.active);
            CHECK(tabs_history(&tree_tabs, 0) && tree_tabs.active == draft);
            if (reason == 4) CHECK(buffer_return(draft, 1) == 1);
            if (reason >= 3) CHECK(!strcmp(draft->doc.text.data, "保留"));
            tabs_free(&tree_tabs);
        }
    }
    CHECK(tabs_set_root(&project, "tui-picker") && tabs_open(&project, NULL, VIEW_SOURCE));
    sidebar_sync(&sidebar, &project, 0);
    CHECK(sidebar.job && sidebar_event(&sidebar) != -1);
    CHECK(tabs_set_root(&project, "tui-picker/sub"));
    sidebar_sync(&sidebar, &project, 1);
    sidebar_finish(&sidebar, &project);
    CHECK(sidebar.job && !sidebar.tree.ready);
    sidebar_finish(&sidebar, &project);
    CHECK(!sidebar.job && sidebar.tree.ready && sidebar.tree.visible == 1);
    TreeNode *item = tree_selection(&sidebar.tree);
    CHECK(item && !item->folder && !strcmp(item->name, "Alpha.md"));
    CHECK(tabs_set_root(&project, "tui-picker"));
    sidebar_sync(&sidebar, &project, 1);
    CHECK(sidebar.job && !sidebar.tree.ready);
    sidebar_finish(&sidebar, &project);
    item = tree_selection(&sidebar.tree);
    CHECK(item && item->folder && item->length == 3 && !memcmp(item->name, "sub", 3));
    tree_toggle(&sidebar.tree);
    tree_move(&sidebar.tree, 1);
    sidebar_sync(&sidebar, &project, 1);
    CHECK(sidebar.job);
    sidebar_finish(&sidebar, &project);
    item = tree_selection(&sidebar.tree);
    CHECK(sidebar.tree.visible == 2 && item && !strcmp(item->name, "Alpha.md"));
    tree_move(&sidebar.tree, -1);
    tree_toggle(&sidebar.tree);
    CHECK(sidebar.tree.visible == 1);
    CHECK(!make_dir("tui-picker/sub/inner"));
    sidebar_sync(&sidebar, &project, 1);
    CHECK(sidebar.job && tabs_open(&project, "tui-picker/sub/Alpha.md", VIEW_SOURCE));
    sidebar_sync(&sidebar, &project, 0);
    sidebar_finish(&sidebar, &project);
    item = tree_selection(&sidebar.tree);
    CHECK(sidebar.tree.visible == 2 && item && !item->folder && !strcmp(item->name, "Alpha.md"));
    /* Opening the tab can publish session metadata during the rescan.
       Consume that notification before testing the next independent write. */
    if (sidebar.watch && event_ready(sidebar_event(&sidebar), 0)) {
        sidebar_finish(&sidebar, &project);
        CHECK(sidebar.job);
        sidebar_finish(&sidebar, &project);
    }
    CHECK(sidebar.watch && !event_ready(sidebar_event(&sidebar), 0));
    fp = note_create("tui-picker/sub/inner/watch.md");
    CHECK(fp && !fclose(fp));
    CHECK(changes_partial(sidebar.watch) || event_ready(sidebar_event(&sidebar), 3000));
    sidebar_finish(&sidebar, &project);
    CHECK(sidebar.job && !sidebar.watch);
    sidebar_hide(&sidebar);
    CHECK(!sidebar.tree.ready && !sidebar.watch);
    sidebar_close(&sidebar);
    CHECK(!remove("tui-picker/sub/inner/watch.md") && !drop_dir("tui-picker/sub/inner"));
#ifdef _WIN32
    /* Alternate retiring a published watch and cancelling a completed scan
       before publication. A leaked issuer retains both events and a thread. */
    DWORD handles = 0, after = 0;
    for (int round = 0; round < 18; round++) {
        if (round == 2) CHECK(GetProcessHandleCount(GetCurrentProcess(), &handles) && handles);
        Picker menu = {0};
        CHECK(scan_start(&scans, &menu, &project, FILES, project.root));
        CHECK(event_ready(scan_event(&scans), 3000));
        if (round & 1) scan_cancel(&scans);
        CHECK(scan_finish(&scans, &menu, &project, ""));
        if (round & 1)
            CHECK(!menu.changes);
        else
            CHECK(menu.changes && !changes_partial(menu.changes));
        picker_free(&menu);
    }
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &after) && after <= handles + 4);
#endif
    tabs_free(&project);
    char *root = note_absolute("tui-picker");
    CHECK(root && picker_open(&list, &tabs, FILES, root) && list.visible == 1);
    CHECK(list.items[0].folder && !strcmp(picker_label(&list, 0), "sub"));
    CHECK(scan_directory(&scans, &list, &tabs, 0) == 1 && list.loading);
#ifdef __linux__
    CHECK(scans.closing && event_ready(worker_event(scans.closing), 3000));
#endif
    CHECK(scan_finish(&scans, &list, &tabs, "") && list.visible == 1 &&
          !strcmp(picker_label(&list, 0), "Alpha.md"));
    CHECK(scan_directory(&scans, &list, &tabs, 1) == 1 && list.loading);
    CHECK(scan_finish(&scans, &list, &tabs, "") && !strcmp(list.root, root) && list.visible == 1);
    CHECK(list.changes && !event_ready(changes_event(list.changes), 0));
    fp = note_create("tui-picker/new.md");
    CHECK(fp && !fclose(fp));
    CHECK(changes_partial(list.changes) || event_ready(changes_event(list.changes), 3000));
    CHECK(scan_refresh(&scans, &list, &tabs, "new") && list.loading && !list.changes);
    CHECK(scan_finish(&scans, &list, &tabs, "new") && list.visible == 1 &&
          !strcmp(picker_label(&list, 0), "new.md"));
    CHECK(list.changes && !event_ready(changes_event(list.changes), 0));
    CHECK(!remove("tui-picker/new.md"));
    CHECK(changes_partial(list.changes) || event_ready(changes_event(list.changes), 3000));
    CHECK(scan_refresh(&scans, &list, &tabs, "new") && list.loading && list.visible == 1);
    CHECK(scan_finish(&scans, &list, &tabs, "new") && !list.visible);
    CHECK(scan_start(&scans, &list, &tabs, QUICK, root));
    CHECK(scan_start(&scans, &list, &tabs, LINKS, root));
    CHECK(scan_start(&scans, &list, &tabs, QUICK, root));
    CHECK(scan_finish(&scans, &list, &tabs, "zzz") && list.loading && list.kind == QUICK);
    CHECK(scan_finish(&scans, &list, &tabs, "sApM") && !list.loading && list.visible == 1);
    CHECK(!strcmp(picker_label(&list, 0), "sub/Alpha.md") && scan_event(&scans) == -1);
    fp = note_create("tui-picker/sub/Aap.md");
    CHECK(fp && !fclose(fp));
    CHECK(scan_refresh(&scans, &list, &tabs, "sApM") && list.loading && list.visible == 1);
    CHECK(scan_finish(&scans, &list, &tabs, "sApM") && list.visible == 2);
    int kept_path =
        list.selected == 1 && !strcmp(picker_label(&list, list.selected), "sub/Alpha.md");
    CHECK(!remove("tui-picker/sub/Aap.md"));
    CHECK(picker_open(&list, &tabs, SHORTCUTS, NULL) && list.visible > 20);
    picker_filter(&list, "Backlinks");
    CHECK(list.visible == 1 && strstr(picker_label(&list, 0), "Ctrl+B"));
    CHECK(!picker_enter(&list, &tabs) && tabs.active == two);
    CHECK(picker_open(&list, &tabs, OPEN_TABS, root) && list.visible == 1 && list.selected == 0);
    CHECK(list.items[0].tab == two);
    CHECK(page_picker(&p, &list, "", NULL, 60, 6) &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "Tabs [1/1]") && strstr(p.output.data, "Ctrl+W Close"));
    CHECK(picker_open(&list, &tabs, QUICK, root) && list.visible == 2 && list.items[0].tab == two);
    /* The external tab's absolute path can contain any short test query. */
    size_t miss_len = strlen(two->file.path) + sizeof "sub/Alpha.md";
    char *miss = malloc(miss_len + 1);
    CHECK(miss);
    memset(miss, 'z', miss_len);
    miss[miss_len] = 0;
    picker_filter(&list, miss);
    free(miss);
    CHECK(!list.visible && !picker_enter(&list, &tabs) && tabs.active == two);
    picker_filter(&list, "sApM");
    CHECK(list.visible == 1 && !strcmp(picker_label(&list, 0), "sub/Alpha.md"));
    CHECK(picker_enter(&list, &tabs) == 1 && tabs.active != two && tabs.count == 2);
    CHECK(picker_open(&list, &tabs, OPEN_TABS, root) && list.visible == 2 && list.selected == 1);
    CHECK(list.items[0].tab == two && list.items[1].tab == tabs.active);
    picker_filter(&list, "Alpha");
    CHECK(list.visible == 1 && list.items[list.rows[0]].tab == tabs.active);
    CHECK(picker_open(&list, &tabs, ANCHORS, NULL) && list.visible == 3);
    CHECK(strcmp(picker_label(&list, 0), picker_label(&list, 1)));
    list.selected = 1;
    CHECK(picker_enter(&list, &tabs) == 1 && tabs.active->doc.caret == 4);
    CHECK(picker_open(&list, &tabs, HEADINGS, NULL) && page_picker(&p, &list, "", NULL, 50, 6));
    CHECK(!xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "?]52;bad?") && !strstr(p.output.data, "\033]52;bad"));
    CHECK(page_picker(&p, &list, "", "Session unavailable", 50, 6));
    CHECK(!xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "Session unavailable"));
    Buffer *alpha = tabs.active;
    edit_move(&alpha->doc, 0, 0);
    CHECK(!edit_replace(&alpha->doc,
                        "intro\nsee [[tui-target]] and [[tui-target]]\n"
                        "`[[tui-target]]`\n```\n[[tui-target]]\n```\n",
                        3));
    edit_move(&two->doc, 0, 0);
    CHECK(!edit_replace(&two->doc, "[ref](tui-picker/sub/Alpha.md)\n", 4));
    CHECK(tabs_visit(&tabs, two));
    Picker many = {0};
    CHECK(picker_prepare(&many, &tabs, PROJECT, root));
    many.query = note_join("", 0, "aab");
    many.links.open = calloc(501, sizeof *many.links.open);
    CHECK(many.links.open && many.query);
    for (size_t i = 0; i < 501; i++) {
        char leaf[32];
        snprintf(leaf, sizeof leaf, "virtual-%zu.md", i);
        Snapshot *snap = &many.links.open[many.links.opened++];
        snap->path = note_join(root, strlen(root), leaf);
        snap->text = note_join("", 0, "aaaBaaB");
        CHECK(snap->path && snap->text);
    }
    CHECK(picker_scan(&many, NULL, NULL) && many.truncated && many.visible == 500);
    CHECK(many.matches == 1000 && many.items[0].offset == 1);
    picker_free(&many);
    CHECK(scan_start(&scans, &list, &tabs, PROJECT, root));
    CHECK(scan_refresh(&scans, &list, &tabs, "intro"));
    CHECK(scan_refresh(&scans, &list, &tabs, "TUI-target"));
    CHECK(scan_finish(&scans, &list, &tabs, "TUI-target") && list.loading && !list.visible);
    CHECK(scan_finish(&scans, &list, &tabs, "TUI-target") && !list.loading && !list.visible);
    CHECK(scan_refresh(&scans, &list, &tabs, "tui-target"));
    CHECK(scan_finish(&scans, &list, &tabs, "tui-target") && list.visible == 1 &&
          list.matches == 4);
    CHECK(strstr(picker_label(&list, 0), "sub/Alpha.md  x4  L2  see [["));
    CHECK(picker_enter(&list, &tabs) == 1 && tabs.active == alpha);
    CHECK(alpha->doc.anchor == 12 && alpha->doc.caret == 22);
    CHECK(tabs_history(&tabs, 0) && tabs.active == two);
    list.kind = PATHS;
    CHECK(scan_refresh(&scans, &list, &tabs, "alpha"));
    CHECK(scan_finish(&scans, &list, &tabs, "alpha") && list.visible == 1 && list.matches == 1);
    CHECK(!strcmp(picker_label(&list, 0), "sub/Alpha.md  x1"));
    CHECK(scan_refresh(&scans, &list, &tabs, "") && !list.visible && !list.loading);
    fp = note_create("tui-picker/old.md");
    CHECK(fp && fputs("中文短语短语", fp) >= 0 && !fclose(fp));
    list.kind = PROJECT;
    CHECK(scan_refresh(&scans, &list, &tabs, "短语"));
    CHECK(scan_finish(&scans, &list, &tabs, "短语") && list.visible == 1 && list.matches == 2);
    CHECK(list.items[0].offset == strlen("中文"));
    CHECK(!remove("tui-picker/old.md"));
    CHECK(picker_enter(&list, &tabs) == -2 && tabs.active == two && tabs.count == 2);
    fp = note_create("tui-picker/old.md");
    CHECK(fp && fputs("0123456789中文中文中文中文中文中文中文中文中文短语", fp) >= 0 &&
          !fclose(fp));
    CHECK(scan_refresh(&scans, &list, &tabs, "短语"));
    CHECK(scan_finish(&scans, &list, &tabs, "短语") && list.visible == 1 && list.matches == 1);
    CHECK(list.items[0].begin && !strcmp(list.items[0].excerpt, "中文中文中文中文短语"));
    CHECK(!strstr(picker_label(&list, 0), "0123456789"));
    CHECK(strstr(picker_label(&list, 0), "L1  中文中文中文中文中文中文短语"));
    CHECK(page_picker(&p, &list, "短语", NULL, 16, 6) &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "old.md…短语") && list.items[0].pan == list.items[0].hit);
    CHECK(page_picker(&p, &list, "短语", NULL, 80, 6) &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(!list.items[0].pan && strstr(p.output.data, "old.md  x1  L1  中文"));
    list.full_line = 1;
    CHECK(scan_refresh(&scans, &list, &tabs, "短语"));
    CHECK(scan_finish(&scans, &list, &tabs, "短语") && list.visible == 1 && list.full_line);
    CHECK(strstr(picker_label(&list, 0), "0123456789中文中文中文中文中文中文中文中文中文短语"));
    CHECK(page_picker(&p, &list, "短语", NULL, 7, 6) &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "   短语") && list.items[0].pan == list.items[0].hit);
    list.items[0].manual_pan = 1;
    list.items[0].pan = 0;
    CHECK(page_picker(&p, &list, "短语", NULL, 7, 6) &&
          !xie_buf_insert(&p.output, p.output.len, "", 1));
    CHECK(strstr(p.output.data, "   old.") && !list.items[0].pan);
    CHECK(list.items[0].begin && !strcmp(list.items[0].excerpt, "中文中文中文中文短语"));
    CHECK(picker_enter(&list, &tabs) == 1 && tabs.count == 3);
    CHECK(tabs.active->doc.anchor == 64 && tabs.active->doc.caret == 70);
    tabs_close(&tabs);
    CHECK(tabs.active == two && !remove("tui-picker/old.md"));
    fp = note_create("tui-picker/old.md");
    CHECK(fp && fputs("first\n短语", fp) >= 0);
    for (int i = 0; i < 78; i++) CHECK(fputs("界", fp) >= 0);
    CHECK(fputs("尾\n", fp) >= 0 && !fclose(fp));
    list.full_line = 0;
    CHECK(scan_refresh(&scans, &list, &tabs, "短语"));
    CHECK(scan_finish(&scans, &list, &tabs, "短语") && list.visible == 1);
    const char *snippet = strstr(picker_label(&list, 0), "L2  短语");
    CHECK(snippet && strlen(snippet + 4) == 80 * strlen("界") && !strstr(snippet, "尾"));
    CHECK(!remove("tui-picker/old.md"));
    CHECK(picker_open(&list, &tabs, BACKLINKS, root) && list.visible == 2);
    CHECK(strstr(picker_label(&list, 0), "L2") && strstr(picker_label(&list, 0), "see [["));
    picker_filter(&list, "see");
    CHECK(list.visible == 2);
    list.selected = 1;
    CHECK(picker_enter(&list, &tabs) == 1 && tabs.active == alpha && alpha->doc.caret > 20);
    CHECK(tabs_history(&tabs, 0) && tabs.active == two);
    CHECK(scan_start(&scans, &list, &tabs, BACKLINKS, root));
    list.kind = LINKS;
    CHECK(scan_finish(&scans, &list, &tabs, "") && list.kind == LINKS && list.visible == 3);
    CHECK(scans.cache.count == 2 && scans.cache.parsed == 2 && !scans.cache.reads);
    for (size_t i = 0; i < list.visible; i++) CHECK(list.items[list.rows[i]].tab == alpha);
    list.kind = GRAPH;
    picker_filter(&list, "");
    CHECK(list.visible == 1);
    CHECK(strstr(picker_label(&list, 0), "<-2 ->1") &&
          strstr(picker_label(&list, 0), "sub/Alpha.md"));
    CHECK(list.items[list.rows[0]].tab == alpha);
    CHECK(scan_start(&scans, &list, &tabs, BACKLINKS, root));
    CHECK(!edit_history(&alpha->doc, 0));
    CHECK(scan_finish(&scans, &list, &tabs, "see") && list.visible == 2);
    CHECK(picker_enter(&list, &tabs) == -2 && tabs.active == two);
    int reused_snapshot = scans.cache.reused == 2 && !scans.cache.parsed && !scans.cache.reads;
    CHECK(scan_start(&scans, &list, &tabs, BACKLINKS, root));
    CHECK(scan_finish(&scans, &list, &tabs, "") && !list.visible);
    CHECK(scans.cache.parsed == 1 && scans.cache.reused == 1 && !scans.cache.reads);
    fp = note_create("tui-picker/source.md");
    CHECK(fp && fputs("external [[tui-target]]", fp) >= 0 && !fclose(fp));
    CHECK(scan_start(&scans, &list, &tabs, BACKLINKS, root));
    CHECK(scan_finish(&scans, &list, &tabs, "") && list.visible == 1);
    CHECK(scans.cache.parsed == 1 && scans.cache.reused == 2 && scans.cache.reads == 1);
    CHECK(!list.items[list.rows[0]].open_match && !list.items[list.rows[0]].tab);
    CHECK(scan_start(&scans, &list, &tabs, BACKLINKS, root));
    CHECK(scan_finish(&scans, &list, &tabs, "") && list.visible == 1);
    CHECK(scans.cache.reused == 3 && !scans.cache.parsed && !scans.cache.reads);

    /* An added namesake invalidates a resolution, not the original source parse. */
    fp = note_create("tui-picker/sub/tui-target.md");
    CHECK(fp && !fclose(fp));
    CHECK(scan_start(&scans, &list, &tabs, BACKLINKS, root));
    CHECK(scan_finish(&scans, &list, &tabs, "") && !list.visible);
    CHECK(scans.cache.parsed == 1 && scans.cache.reused == 3 && scans.cache.reads == 1);
    CHECK(!remove("tui-picker/sub/tui-target.md"));
    CHECK(scan_start(&scans, &list, &tabs, BACKLINKS, root));
    CHECK(scan_finish(&scans, &list, &tabs, "") && list.visible == 1);
    CHECK(scans.cache.count == 3 && scans.cache.reused == 3 && !scans.cache.reads);
    fp = fopen("tui-picker/source.md", "ab");
    CHECK(fp && fputs("\nagain [[tui-target]]", fp) >= 0 && !fclose(fp));
    CHECK(scan_start(&scans, &list, &tabs, BACKLINKS, root));
    CHECK(scan_finish(&scans, &list, &tabs, "") && list.visible == 2);
    CHECK(scans.cache.parsed == 1 && scans.cache.reused == 2 && scans.cache.reads == 1);
    CHECK(!remove("tui-picker/source.md"));
    CHECK(picker_enter(&list, &tabs) == -2 && tabs.active == two && tabs.count == 2);
    CHECK(scan_start(&scans, &list, &tabs, BACKLINKS, root));
    CHECK(scan_finish(&scans, &list, &tabs, "") && !list.visible);
    CHECK(scans.cache.count == 2 && scans.cache.reused == 2 && !scans.cache.reads);
    CHECK(list.changes);
    scan_close(&scans, &list);
    CHECK(!list.changes && !list.items && !list.root);
#ifdef __linux__
    CHECK(scans.closing && event_ready(worker_event(scans.closing), 3000));
#endif
    scan_free(&scans);
    CHECK(!scans.closing);
    page_free(&p);
    free(root);
    tabs_free(&tabs);
    Reload reload = {0};
    CHECK(tabs_open(&tabs, "tui-picker/sub/Alpha.md", VIEW_HYBRID));
    Buffer *background = tabs.active;
    CHECK(page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1) && background->layout_id);
    background->first = 3;
    edit_move(&background->doc, 1, 0);
    edit_move(&background->doc, 9, 1);
    CHECK(tabs_open(&tabs, "tui-picker/beta.md", VIEW_SOURCE));
    CHECK(page_buffer_layout(&p, &tabs, 0, 80, 14, 0, 0, 1));
    CHECK(p.previous.id == background->layout_id);
    fp = note_create("tui-picker/beta.md");
    CHECK(fp && fputs("beta", fp) >= 0 && !fclose(fp));
    fp = fopen("tui-picker/sub/Alpha.md", "wb");
    CHECK(fp && fputs("中文", fp) >= 0 && !fclose(fp));
    CHECK(reload_start(&reload, &tabs, 0));
    CHECK(!edit_replace(&tabs.active->doc, "local", 10));
    CHECK(!reload_finish(&reload, &tabs));
    CHECK(!background->layout_id);
    page_free(&p);
    CHECK(background->first == 3 && background->doc.anchor == 0 && background->doc.caret == 6 &&
          !strcmp(background->doc.text.data, "中文") && !background->doc.history.count);
    CHECK(tabs.active->file.external && !strcmp(tabs.active->doc.text.data, "local"));
    StorageConflict conflict = {0};
    CHECK(storage_save(&tabs.active->file, &tabs.active->doc, &conflict) == -1);
    CHECK(conflict.owner && conflict.exists && conflict.bytes.len == 4);
    CHECK(storage_confirm(&tabs.active->file, &tabs.active->doc, &conflict) == 1);
    CHECK(!conflict.owner && !conflict.bytes.data);
    tabs.revision++;
    CHECK(reload_start(&reload, &tabs, 1) && !reload_finish(&reload, &tabs));
    CHECK(!tabs.active->file.external && tabs.active->doc.history.count);
    /* Publish two successive groups. A notification must outlive the read
       even if it arrives before the UI starts polling the group. */
    for (int round = 0; round < 2; round++) {
        CHECK(!reload.worker && reload.changes && reload_event(&reload) != -1);
#ifdef _WIN32
        CHECK(!changes_partial(reload.changes));
#endif
        CHECK(!event_ready(reload_event(&reload), 0));
        const char *next = round ? "中文" : "测试";
        fp = fopen("tui-picker/sub/Alpha.md", "wb");
        CHECK(fp && fputs(next, fp) >= 0 && !fclose(fp));
        CHECK(changes_partial(reload.changes) || event_ready(reload_event(&reload), 3000));
        CHECK(reload_start(&reload, &tabs, 1) && event_ready(reload_event(&reload), 3000));
        CHECK(!reload_finish(&reload, &tabs) && !strcmp(background->doc.text.data, next));
        CHECK(background->first == 3 && !background->file.external &&
              tabs.active->doc.history.count);
    }
    fp = fopen("tui-picker/sub/Alpha.md", "wb");
    CHECK(fp && fputc(255, fp) != EOF && !fclose(fp));
    CHECK(reload_start(&reload, &tabs, 1) && !reload_finish(&reload, &tabs));
    CHECK(background->file.external && !strcmp(background->doc.text.data, "中文"));
    CHECK(reload_start(&reload, &tabs, 1));
    tabs_close(&tabs);
    CHECK(tabs_open(&tabs, NULL, VIEW_SOURCE));
    int ignored_stale = !reload_finish(&reload, &tabs) && !tabs.active->file.path &&
                        !tabs.active->doc.text.len && !tabs.active->file.external;
    CHECK(reload_start(&reload, &tabs, 1));
    reload_free(&reload); /* exit before collecting the new subscription */
    CHECK(!reload.worker && !reload.changes && !reload.next && !reload.files);
    tabs_free(&tabs);
    CHECK(!remove("tui-picker/beta.md"));
    CHECK(!remove("tui-picker/sub/Alpha.md") && !drop_dir("tui-picker/sub") &&
          !drop_dir("tui-picker"));
    CHECK(ignored_stale);
    CHECK(kept_path);
    CHECK(reused_snapshot);
    return 0;
}
