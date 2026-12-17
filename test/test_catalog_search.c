#include "app/catalog.h"
#include "platform/notes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                     \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static int finish(Catalog *c)
{
    if (!catalog_busy(c)) return 0;
    while (!catalog_poll(c)) SDL_Delay(1);
    return !catalog_busy(c);
}

int main(void)
{
    /* The graph stores absolute paths even for an unsaved Wiki draft. */
    const char *draft = "未落盘-图谱测试.md";
    char *absolute = note_absolute(draft);
    CHECK(absolute && !note_exists(draft));
    CHECK(note_same(draft, absolute) && note_same(absolute, "./未落盘-图谱测试.md"));
    CHECK(!note_same(draft, "未落盘-另一篇.md"));
#ifdef __EMSCRIPTEN__
    /* Node starts in the MEMFS root, where ".." is the same directory. */
    CHECK(!note_same(absolute, "/tmp/未落盘-图谱测试.md"));
    Catalog lookup = {0};
    CHECK(SDL_CreateDirectory("/vault/sub") && SDL_SaveFile("/vault/sub/目标.md", "a", 1) &&
          SDL_SaveFile("/vault/其他.md", "b", 1));
    CHECK(catalog_lookup(&lookup, NULL, "/vault", "其他.md") && catalog_busy(&lookup));
    char name[] = "目标.md";
    CHECK(catalog_lookup(&lookup, NULL, "/vault", name) && catalog_busy(&lookup));
    name[0] = 0; /* The deferred scan must own its target after the event returns. */
    CHECK(finish(&lookup) && lookup.count == 1 && note_same(lookup.items[0], "/vault/sub/目标.md"));
    CHECK(catalog_start(&lookup, NULL, "/vault", NULL, 0, false) && finish(&lookup) &&
          lookup.count == 2);
    /* MEMFS timestamps may collide even when another document replaces
       a link with one of the same size. Reuse only identical content. */
    const char *linked = "[[目标]]", *changed = "[[无关]]";
    CHECK(strlen(linked) == strlen(changed));
    for (int pass = 0; pass < 3; pass++) {
        if (pass != 1)
            CHECK(SDL_SaveFile("/vault/其他.md", pass ? changed : linked, strlen(linked)));
        Snapshot *focus = calloc(1, sizeof *focus);
        CHECK(focus);
        focus->path = note_absolute("/vault/sub/目标.md");
        focus->text = SDL_strdup("a");
        CHECK(focus->path && focus->text);
        CHECK(catalog_start(&lookup, focus->path, "/vault", focus, 1, false) && finish(&lookup) &&
              !lookup.status && lookup.count == 2 && lookup.focus);
        CHECK(lookup.cache.count == 1 && lookup.cache.reads == 1 &&
              lookup.cache.reused == (pass == 1) && lookup.cache.parsed == (pass != 1));
        CHECK(lookup.references == (pass == 2 ? 0 : 1));
        if (pass != 2) CHECK(note_same(lookup.refs[0].path, "/vault/其他.md"));
    }
    catalog_free(&lookup);
#else
    CHECK(!note_same(absolute, "../未落盘-图谱测试.md"));
#endif
    free(absolute);
    /* Two lines fit exactly. The third still needs its complete UTF-8 hit. */
    size_t span = 8 * 1024 * 1024;
    char *line = malloc(span + 1);
    CHECK(line);
    memset(line, 'x', span);
    memcpy(line + span - 3, "HIT", 3);
    line[span] = 0;
    char tail[512];
    memset(tail, 'z', 128);
    strcpy(tail + 128, "中文HIT末尾");
    Snapshot open[] = {{"vault/a.md", line},
                       {"vault/b.md", line},
                       {"vault/第三.md", tail},
                       {"vault/d.md", "标题\nhit Hit\n"}};
    char *paths[] = {open[0].path, open[1].path, open[2].path, open[3].path};
    Catalog c = {.root = "vault", .items = paths, .count = 4, .open = open, .opened = 4};
    Search *s = &c.search;
    CHECK(search_update(&c, "HIT", false) && finish(&c));
    CHECK(s->sensitive && s->count == 3 && s->matches == 3 && s->shortened);
    CHECK(s->preview_bytes == 2 * span && !s->hits[0].shortened && !s->hits[1].shortened);
    CHECK(s->hits[0].preview && strlen(s->hits[0].preview) == span);
    SearchHit h = s->hits[2];
    CHECK(h.shortened && h.preview && h.begin == 98 && h.offset == 128 + strlen("中文"));
    CHECK(!strcmp(h.preview + 30, "中文HIT末尾") &&
          !strcmp(h.preview + h.offset - h.begin, "HIT末尾"));
    /* Replace a scheduled query before accepting its results. On WASM this
       exercises the deferred callback executed by the next frame. */
    CHECK(search_update(&c, "第三", true) && catalog_busy(&c));
    CHECK(search_update(&c, "a.md", true) && finish(&c));
    CHECK(search_update(&c, "a.md", true) && finish(&c));
    CHECK(s->paths && s->count == 1 && !strcmp(s->hits[0].path, paths[0]));
    CHECK(!s->preview_bytes && !s->shortened);
    c.items = paths + 3;
    c.count = 1;
    CHECK(search_update(&c, "hit", false) && finish(&c));
    CHECK(!s->sensitive && s->count == 1 && s->matches == 2 && s->hits[0].line == 2);
    CHECK(s->hits[0].offset == strlen("标题\n") && !strcmp(s->hits[0].preview, "hit Hit"));
    /* Smart case folds ASCII only. Folding the Kelvin sign to k would
       leave the selection end two bytes inside the original scalar. */
    open[3].text = "K\nK k\n";
    CHECK(search_update(&c, "k", false) && finish(&c));
    CHECK(s->count == 1 && s->matches == 2 && s->hits[0].offset == strlen("K\n") &&
          s->hits[0].line == 2 && !strcmp(s->hits[0].preview, "K k"));
    CHECK(search_update(&c, "K", false) && finish(&c));
    CHECK(s->count == 1 && s->matches == 1 && s->hits[0].offset == 0);
    /* Keep the 64 KiB fixture off the standalone WASM test stack. */
    static char repeated[65538];
    char pattern[257];
    memset(repeated, 'a', sizeof repeated);
    repeated[sizeof repeated - 2] = 'B';
    repeated[sizeof repeated - 1] = 0;
    memset(pattern, 'a', sizeof pattern);
    pattern[sizeof pattern - 2] = 'b';
    pattern[sizeof pattern - 1] = 0;
    open[3].text = repeated;
    Uint64 start = SDL_GetTicksNS();
    CHECK(search_update(&c, pattern, false) && finish(&c));
    CHECK(s->count == 1 && s->matches == 1 &&
          s->hits[0].offset == sizeof repeated - sizeof pattern);
    printf("repeated prefix %.3f ms\n", (SDL_GetTicksNS() - start) / 1000000.0);
    memcpy(repeated + 4094, "ABABABC", 7);
    CHECK(search_update(&c, "ABABC", false) && finish(&c));
    CHECK(s->count == 1 && s->matches == 1 && s->hits[0].offset == 4096);
    CHECK(search_update(&c, "ABABABC", false) && finish(&c));
    CHECK(s->count == 1 && s->matches == 1 && s->hits[0].offset == 4094);
    open[3].text = "Äß\nä ss\n";
    CHECK(search_update(&c, "ä", false) && finish(&c));
    CHECK(s->count == 1 && s->matches == 1 && s->hits[0].offset == strlen("Äß\n"));
    CHECK(search_update(&c, "ss", false) && finish(&c));
    CHECK(s->count == 1 && s->matches == 1 && s->hits[0].offset == strlen("Äß\nä "));
    open[3].text = "aaaaabaaaab";
    CHECK(search_update(&c, "aaaab", false) && finish(&c));
    CHECK(s->count == 1 && s->matches == 2 && s->hits[0].offset == 1);
    char names[90][32], *files[90];
    for (int i = 0; i < 90; i++) {
        snprintf(names[i], sizeof names[i], "vault/project-%d.md", i);
        files[i] = names[i];
    }
    c.items = files;
    c.count = 90;
    CHECK(search_update(&c, "project", true));
#ifdef __EMSCRIPTEN__
    CHECK(!catalog_poll(&c) && catalog_busy(&c) && !SDL_GetAtomicInt(&c.done));
    CHECK(s->count > 0 && s->count <= 32 && s->next_file == s->count);
#endif
    CHECK(finish(&c) && s->count == 90 && s->matches == 90);
    for (size_t i = 0; i < s->count; i++) CHECK(!strcmp(s->hits[i].path, files[i]));
    CHECK(search_update(&c, ".md", true));
#ifdef __EMSCRIPTEN__
    CHECK(!catalog_poll(&c) && catalog_busy(&c));
#endif
    CHECK(search_update(&c, "project-88", true) && finish(&c));
    CHECK(search_update(&c, "project-88", true) && finish(&c));
    CHECK(s->count == 1 && s->matches == 1 && !strcmp(s->hits[0].path, files[88]));
    search_free(s);
    free(line);
    return 0;
}
