#include "tui/scan.h"
#include "tui/page.h"
#include "platform/notes.h"
#include <git2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#define make_dir(path) _mkdir(path)
#else
#include <sys/stat.h>
#include <poll.h>
#include <unistd.h>
#include <time.h>
#define make_dir(path) mkdir(path, 0700)
#endif

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                     \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static int write_note(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    int ok = fputs(text, f) >= 0;
    return !fclose(f) && ok;
}

static Choice *row(Picker *p, const char *label)
{
    for (size_t i = 0; i < p->visible; i++)
        if (!strcmp(picker_label(p, i), label)) return &p->items[p->rows[i]];
    return NULL;
}

static double milliseconds(void)
{
#ifdef _WIN32
    LARGE_INTEGER ticks, frequency;
    QueryPerformanceCounter(&ticks);
    QueryPerformanceFrequency(&frequency);
    return 1000.0 * ticks.QuadPart / frequency.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
#endif
}

static int ready(Scans *q)
{
    intptr_t event = scan_event(q);
    if (event == -1) return 0;
#ifdef _WIN32
    return WaitForSingleObject((HANDLE)event, 60000) == WAIT_OBJECT_0;
#else
    struct pollfd fd = {(int)event, POLLIN, 0};
    return poll(&fd, 1, 60000) == 1 && (fd.revents & POLLIN);
#endif
}

static int draw_note(Page *page, Tabs *tabs)
{
    Buffer *b = tabs->active;
    page->first = b->first;
    page->top = tabs->count > 1;
    if (!page_buffer_layout(page, tabs, b->doc.caret, 100, 25 - page->top, 88, 1, 1) ||
        !page_render(page, &b->doc, "test", 100) || !page_tabs(page, tabs, 100))
        return 0;
    b->first = page->first;
    return page->output.len != 0;
}

static int switch_bench(void)
{
    for (int sample = 0; sample < 3; sample++) {
        int mb = sample == 1 ? 10 : 1, table = sample == 2;
        Tabs tabs = {0};
        Page page = {0};
        char row[100];
        memset(row, 'a', sizeof row);
        row[99] = '\n';
        for (int i = 0; i < 2; i++) {
            const char *path = i ? "right.md" : "left.md";
            FILE *fp = fopen(path, "wb");
            CHECK(fp);
            if (table) {
                CHECK(fputs("|name|value|\n|---|---|\n", fp) >= 0);
                row[20] = row[98] = '|';
            }
            memcpy(row, i ? "right" : "left ", 5);
            for (int j = 0; j < 10000 * mb; j++)
                CHECK(fwrite(row, 1, sizeof row, fp) == sizeof row);
            CHECK(!fclose(fp) && tabs_open(&tabs, path, table ? VIEW_PREVIEW : VIEW_HYBRID));
            CHECK(draw_note(&page, &tabs));
            if (table) CHECK(page.table_count == 1);
        }
        double start = milliseconds();
        for (int i = 0; i < 10; i++) {
            CHECK(tabs_visit(&tabs, tabs.items[i % 2]) && draw_note(&page, &tabs));
            CHECK(!xie_buf_insert(&page.output, page.output.len, "", 1));
            CHECK(strstr(page.output.data, i % 2 ? "rightaaa" : "left aaa"));
        }
        printf("two %d MB %s: %.3f ms/switch\n", mb, table ? "tables" : "buffers",
               (milliseconds() - start) / 10);
        page_free(&page);
        tabs_free(&tabs);
    }
    return 0;
}

static int index_bench(void)
{
    Tabs tabs = {0};
    Scans q = {0};
    Picker p = {0};
    CHECK(!make_dir("notes") && write_note("notes/home.md", "# Home\n"));
    for (int i = 1; i < 10000; i++) {
        char path[64], text[128];
        snprintf(path, sizeof path, "notes/n%04d.md", i);
        snprintf(text, sizeof text, "# Note %04d\n\n中文 [[home]] and [next](n%04d.md)\n", i,
                 i % 9999 + 1);
        CHECK(write_note(path, text));
    }
    CHECK(tabs_set_root(&tabs, "notes") && tabs_open(&tabs, "notes/home.md", VIEW_HYBRID));
    for (int pass = 0; pass < 4; pass++) {
        if (pass == 2) CHECK(write_note("notes/n9999.md", "# Changed\n"));
        int kind = pass == 3 ? QUICK : BACKLINKS;
        double start = milliseconds();
        CHECK(scan_start(&q, &p, &tabs, kind, NULL) && p.loading);
        double queued = milliseconds();
        CHECK(ready(&q));
        double notified = milliseconds();
        CHECK(scan_finish(&q, &p, &tabs, "") && !p.incomplete);
        double end = milliseconds();
        printf("pass %d: queue %.2f worker %.2f publish %.2f total %.2f ms, %zu visible\n", pass,
               queued - start, notified - queued, end - notified, end - start, p.visible);
        if (kind == QUICK) break;
        size_t parsed = pass == 0 ? 10000 : pass == 1 ? 0 : 1;
        CHECK(q.cache.count == 10000 && q.cache.parsed == parsed &&
              q.cache.reused == 10000 - parsed);
        CHECK(q.cache.reads == (pass ? parsed : 9999));
        CHECK(p.visible == (pass == 2 ? 9998 : 9999));
        size_t last = 0;
        for (size_t i = 0; i < p.visible; i++) {
            const char *path = p.items[p.rows[i]].path;
            CHECK(path);
            const char *base = strrchr(path, '/');
            if (base && !strcmp(base + 1, "n9999.md")) last++;
        }
        CHECK(last == (pass == 2 ? 0 : 1));
        if (pass == 2) {
            Page page = {0};
            Buffer *home = tabs.active;
            CHECK(draw_note(&page, &tabs));
            p.selected = p.visible - 1;
            const Choice *choice = &p.items[p.rows[p.selected]];
            const Reference *ref = &p.links.refs[choice->heading];
            size_t offset = ref->offset;
            CHECK(offset && strstr(choice->path, "n9998.md"));
            double jump = milliseconds();
            CHECK(picker_enter(&p, &tabs) == 1 && draw_note(&page, &tabs));
            double arrived = milliseconds();
            CHECK(tabs.count == 2 && tabs.active != home && tabs.active->doc.caret == offset);
            CHECK(strstr(tabs.active->doc.text.data, "Note 9998"));
            CHECK(tabs_history(&tabs, 0) && tabs.active == home && draw_note(&page, &tabs));
            CHECK(tabs_history(&tabs, 1) && tabs.active->doc.caret == offset &&
                  draw_note(&page, &tabs));
            printf("indexed jump %.3f ms, history pair %.3f ms\n", arrived - jump,
                   milliseconds() - arrived);
            page_free(&page);
            tabs_close(&tabs);
            CHECK(tabs.active == home && tabs.count == 1);
        }
    }
    CHECK(p.visible == 10000);
    double start = milliseconds();
    for (int i = 0; i < 100; i++) {
        char query[32];
        snprintf(query, sizeof query, "n%04d.md", 9999 - i);
        picker_filter(&p, query);
        CHECK(p.visible == 1 && !strcmp(picker_label(&p, 0), query));
    }
    printf("100 exact quick filters: %.3f ms/query\n", (milliseconds() - start) / 100);
    /* Measure subscription teardown separately from the inventory. */
    CHECK(p.changes && changes_event(p.changes) != -1);
    start = milliseconds();
    changes_close(p.changes);
    p.changes = NULL;
    double closed = milliseconds();
    picker_free(&p);
    printf("quick watch close %.2f ms, remaining cleanup %.2f ms\n", closed - start,
           milliseconds() - closed);
    scan_free(&q);
    tabs_free(&tabs);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--index-bench")) return index_bench() || switch_bench();
    CHECK(!note_exists(".git") && !note_exists("notes"));
    CHECK(git_libgit2_init() > 0);
    git_repository *repo = NULL;
    git_index *index = NULL;
    git_tree *tree = NULL;
    git_signature *author = NULL;
    git_oid id, commit;
    CHECK(!git_repository_init(&repo, ".", 0));
    CHECK(!make_dir("notes") && !make_dir("notes/.plans") && !make_dir("notes/cache"));
    CHECK(write_note("notes/home.md", "home") && write_note("notes/.plans/doc.md", "old"));
    CHECK(!git_repository_index(&index, repo));
    CHECK(!git_index_add_bypath(index, "notes/home.md"));
    CHECK(!git_index_add_bypath(index, "notes/.plans/doc.md"));
    CHECK(!git_index_write_tree(&id, index) && !git_tree_lookup(&tree, repo, &id));
    CHECK(!git_signature_new(&author, "Test", "fixture@example.invalid", 1000, 0));
    CHECK(!git_commit_create(&commit, repo, "HEAD", author, author, NULL, "base", tree, 0, NULL));
    CHECK(write_note("notes/added.md", "new") && !git_index_add_bypath(index, "notes/added.md"));
    CHECK(!git_index_write(index));
    git_signature_free(author);
    git_tree_free(tree);
    git_index_free(index);
    git_repository_free(repo);
    git_libgit2_shutdown();

    CHECK(write_note(".gitignore", "cache/\nprivate.md\n"));
    CHECK(write_note("notes/.plans/.gitignore", "*.md\n!keep.md\n"));
    CHECK(write_note("notes/.plans/doc.md", "changed"));
    CHECK(write_note("notes/.plans/keep.md", "needle [[home]]"));
    CHECK(write_note("notes/.plans/skip.md", "needle [[home]]"));
    CHECK(write_note("notes/cache/hidden.md", "needle [[home]]"));
    CHECK(write_note("notes/private.md", "needle [[home]]"));
    Tabs tabs = {0};
    Picker p = {0};
    Scans q = {0};
    Page page = {0};
    CHECK(tabs_set_root(&tabs, "notes/") && !tabs_set_root(&tabs, "notes/missing"));
    CHECK(tabs_open(&tabs, "notes/home.md", VIEW_HYBRID));
    char *resolved = tabs_path(&tabs, "home.md");
    CHECK(resolved && !strcmp(resolved, tabs.active->file.path));
    free(resolved);
    CHECK(tabs_open(&tabs, "notes/.plans/doc.md", VIEW_HYBRID));
    char *root = tabs_root(&tabs);
    CHECK(root && !strcmp(root, tabs.root) && note_same(root, "notes"));
    free(root);
    tabs_close(&tabs);
    Repository *probe = repository_probe(tabs.root);
    char *ignored = tabs_path(&tabs, "cache"), *tracked = tabs_path(&tabs, ".plans");
    CHECK(probe && ignored && tracked && repository_prune(probe, ignored, 1) &&
          !repository_prune(probe, tracked, 1));
    free(ignored);
    free(tracked);
    repository_free(probe);
    const char *targets[] = {"doc.md", "keep.md", "skip.md", "hidden.md"};
    const char *labels[] = {".plans/doc.md", ".plans/keep.md", "skip.md", "hidden.md"};
    for (size_t i = 0; i < 4; i++) {
        WikiLookup lookup = {.path = tabs_path(&tabs, targets[i])};
        CHECK(lookup.path && scan_targets(&q, &p, &tabs, lookup) && scan_finish(&q, &p, &tabs, ""));
        CHECK(p.visible == 1 && row(&p, labels[i]));
        if (i >= 2) CHECK(!p.links.count);
    }
    CHECK(write_note("notes/doc.md", "another"));
    WikiLookup duplicate = {.path = tabs_path(&tabs, "doc.md")};
    CHECK(duplicate.path && scan_targets(&q, &p, &tabs, duplicate) &&
          scan_finish(&q, &p, &tabs, ""));
    CHECK(p.visible == 2 && row(&p, ".plans/doc.md") && row(&p, "doc.md"));
    CHECK(row(&p, ".plans/doc.md")->state == NOTE_MODIFIED &&
          row(&p, "doc.md")->state == NOTE_ADDED);
    CHECK(!remove("notes/doc.md"));
    CHECK(scan_start(&q, &p, &tabs, FILES, NULL) && p.loading && !p.visible);
    CHECK(scan_finish(&q, &p, &tabs, "") && p.repo && p.visible == 3);
    CHECK(!row(&p, "cache") && !row(&p, "private.md"));
    CHECK(row(&p, ".plans") && row(&p, ".plans")->state == NOTE_MODIFIED);
    CHECK(row(&p, "added.md") && row(&p, "added.md")->state == NOTE_ADDED);
    CHECK(row(&p, "home.md") && row(&p, "home.md")->state == NOTE_CLEAN);
    CHECK(page_picker(&page, &p, "", NULL, 60, 7) &&
          !xie_buf_insert(&page.output, page.output.len, "", 1));
    CHECK(strstr(page.output.data, "\033[33m + .plans") &&
          strstr(page.output.data, "\033[32m   added.md"));
    CHECK(scan_directory(&q, &p, &tabs, 0) == 1 && p.loading);
    CHECK(scan_finish(&q, &p, &tabs, "") && p.visible == 2);
    CHECK(row(&p, "doc.md") && row(&p, "keep.md") && !row(&p, "skip.md"));
    CHECK(scan_directory(&q, &p, &tabs, 1) == 1 && scan_finish(&q, &p, &tabs, ""));
    CHECK(p.visible && !strcmp(picker_label(&p, p.selected), ".plans"));
#ifndef _WIN32
    CHECK(!symlink("home.md", "notes/alias.md") && !symlink(".plans", "notes/alias-dir"));
#endif
    CHECK(scan_start(&q, &p, &tabs, QUICK, NULL) && scan_finish(&q, &p, &tabs, ""));
    CHECK(p.visible == 4 && row(&p, ".plans/keep.md") && !row(&p, ".plans/skip.md"));
#ifndef _WIN32
    CHECK(!row(&p, "alias.md") && !row(&p, "alias-dir/keep.md"));
    CHECK(!unlink("notes/alias.md") && !unlink("notes/alias-dir"));
#endif
    CHECK(scan_start(&q, &p, &tabs, PROJECT, NULL) && scan_refresh(&q, &p, &tabs, "needle"));
    CHECK(scan_finish(&q, &p, &tabs, "needle") && p.visible == 1 && p.matches == 1);
    CHECK(strstr(picker_label(&p, 0), ".plans/keep.md"));
    CHECK(scan_start(&q, &p, &tabs, BACKLINKS, NULL) && scan_finish(&q, &p, &tabs, ""));
    CHECK(p.visible == 1 && strstr(picker_label(&p, 0), ".plans/keep.md"));
    CHECK(!edit_replace(&tabs.active->doc, "[[", 1));
    CHECK(scan_complete(&q, &p, &tabs, 0) && scan_finish(&q, &p, &tabs, ""));
    CHECK(scan_complete(&q, &p, &tabs, 0) && p.completion.count == 4);
    for (size_t i = 0; i < p.completion.count; i++) {
        const char *name = p.completion.items[i].value;
        CHECK(strcmp(name, "hidden") && strcmp(name, "skip") && strcmp(name, "private"));
    }
    scan_dismiss(&q, &p);
    CHECK(scan_start(&q, &p, &tabs, FILES, "notes/cache") && scan_finish(&q, &p, &tabs, ""));
    CHECK(p.visible == 1 && row(&p, "hidden.md"));
    CHECK(write_note("notes/.plans/doc.md", "old") && write_note("notes/.plans/.gitignore", ""));
    CHECK(scan_start(&q, &p, &tabs, FILES, NULL) && scan_finish(&q, &p, &tabs, ""));
    CHECK(row(&p, ".plans") && row(&p, ".plans")->state == NOTE_ADDED);
    CHECK(scan_start(&q, &p, &tabs, QUICK, NULL) && scan_finish(&q, &p, &tabs, ""));
    CHECK(row(&p, ".plans/skip.md") && p.visible == 5);
    scan_free(&q);
    picker_free(&p);
    page_free(&page);
    tabs_free(&tabs);
    return 0;
}
