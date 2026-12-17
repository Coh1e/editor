#include "app/tree.h"
#include "platform/notes.h"
#include <git2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(expr)                                                                              \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d failed: %s\n", __LINE__, #expr);                              \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static int write_file(const char *path, const char *text)
{
    return SDL_SaveFile(path, text, strlen(text));
}

static TreeNode *find(Tree *tree, const char *relative)
{
    size_t root = strlen(tree->files.root) + 1;
    size_t n = strlen(relative);
    for (size_t i = 0; i < tree->count; i++) {
        TreeNode *node = tree->nodes + i;
        if ((size_t)(node->name - node->path) + node->length == root + n &&
            !memcmp(node->path + root, relative, n))
            return node;
    }
    return NULL;
}

static int read_tree(Tree *tree, const char *dir)
{
    if (!tree_scan(tree, NULL, dir) || !tree->files.worker) return 0;
    SDL_WaitThread(tree->files.worker, NULL);
    tree->files.worker = NULL;
    return tree->files.repository && !tree->files.status && tree_build(tree, NULL);
}

static int finish(Catalog *c)
{
    if (!catalog_busy(c)) return 0;
    while (!catalog_poll(c)) SDL_Delay(1);
    return !c->status;
}

static int benchmark(void)
{
    Catalog c = {0};
    REQUIRE(SDL_CreateDirectory("vault/sub"));
    REQUIRE(write_file("vault/sub/目标.md", "found"));
    for (int i = 0; i < 9999; i++) {
        char path[64];
        snprintf(path, sizeof path, "vault/sub/note-%04d.md", i);
        REQUIRE(write_file(path, "unrelated"));
    }
    for (int i = 0; i < 3; i++) {
        Uint64 start = SDL_GetTicksNS();
        REQUIRE(catalog_start(&c, NULL, "vault", NULL, 0, false) && finish(&c));
        Uint64 full = SDL_GetTicksNS();
        REQUIRE(c.count == 10000 && c.repository);
        catalog_free(&c);
        Uint64 begin = SDL_GetTicksNS();
        REQUIRE(catalog_lookup(&c, NULL, "vault", "目标.md") && finish(&c));
        Uint64 end = SDL_GetTicksNS();
        REQUIRE(c.count == 1 && note_same(c.items[0], "vault/sub/目标.md"));
        catalog_free(&c);
        printf("10000 notes, catalog %.3f ms, Wiki %.3f ms\n", (full - start) / 1e6,
               (end - begin) / 1e6);
    }
    return 0;
}

int main(int argc, char **argv)
{
    REQUIRE(SDL_Init(0));
    REQUIRE(git_libgit2_init() > 0);
    git_repository *repo = NULL;
    git_signature *author = NULL;
    git_index *index = NULL;
    git_tree *baseline = NULL;
    git_oid tree_id, commit;
    REQUIRE(!note_exists(".git") && !note_exists("notes"));
    REQUIRE(!git_repository_init(&repo, ".", 0));
    REQUIRE(SDL_CreateDirectory("notes/.planning/深层"));
    REQUIRE(SDL_CreateDirectory("notes/tmp"));
    REQUIRE(SDL_CreateDirectory("notes/drafts"));
    REQUIRE(write_file("notes/.planning/深层/文档.md", "old"));
    REQUIRE(write_file("notes/unchanged.md", "stable"));
    REQUIRE(!git_repository_index(&index, repo));
    REQUIRE(!git_index_add_bypath(index, "notes/.planning/深层/文档.md"));
    REQUIRE(!git_index_add_bypath(index, "notes/unchanged.md"));
    REQUIRE(!git_index_write_tree(&tree_id, index));
    REQUIRE(!git_tree_lookup(&baseline, repo, &tree_id));
    REQUIRE(!git_signature_new(&author, "Test", "fixture@example.invalid", 1000, 0));
    REQUIRE(!git_commit_create(&commit, repo, "HEAD", author, author, NULL, "fixture", baseline, 0,
                               NULL));
    REQUIRE(write_file("notes/staged.md", "new"));
    REQUIRE(!git_index_add_bypath(index, "notes/staged.md"));
    REQUIRE(!git_index_write(index));
    git_tree_free(baseline);
    git_signature_free(author);
    git_index_free(index);
    git_repository_free(repo);
    git_libgit2_shutdown();

    REQUIRE(write_file(".gitignore", "tmp/\n*.bak.md\n"));
    REQUIRE(write_file("notes/drafts/.gitignore", "*.md\n!keep.md\n"));
    REQUIRE(write_file("notes/drafts/keep.md", "a"));
    REQUIRE(write_file("notes/drafts/skip.md", "b"));
    REQUIRE(write_file("notes/tmp/hidden.md", "c"));
    REQUIRE(write_file("notes/private.bak.md", "d"));
    REQUIRE(write_file("notes/.planning/深层/文档.md", "changed"));
    REQUIRE(write_file("notes/.planning/extra.md", "x"));
    if (argc == 2 && !strcmp(argv[1], "--index-bench")) {
        int result = benchmark();
        SDL_Quit();
        return result;
    }
    Catalog c = {0};
    REQUIRE(catalog_lookup(&c, NULL, "notes", "hidden.md") && finish(&c) && !c.count);
    REQUIRE(catalog_lookup(&c, NULL, "notes", "skip.md") && finish(&c) && !c.count);
    REQUIRE(catalog_lookup(&c, NULL, "notes", "KEEP.md") && finish(&c) && c.count == 1);
    REQUIRE(note_same(c.items[0], "notes/drafts/keep.md"));
    REQUIRE(write_file("notes/文档.md", "other"));
    REQUIRE(catalog_lookup(&c, NULL, "notes", "文档.md") && finish(&c) && c.count == 2);
    REQUIRE(!note_same(c.items[0], c.items[1]));
    REQUIRE(SDL_RemovePath("notes/文档.md"));
    REQUIRE(catalog_lookup(&c, NULL, "notes", "文档.md") && finish(&c) && c.count == 1);
    REQUIRE(note_same(c.items[0], "notes/.planning/深层/文档.md"));
    catalog_free(&c);
    Tree tree = {0};
    REQUIRE(read_tree(&tree, "notes"));
    REQUIRE(find(&tree, ".planning") && find(&tree, ".planning")->state == NOTE_MODIFIED);
    REQUIRE(find(&tree, ".planning/深层") && find(&tree, ".planning/深层")->state == NOTE_MODIFIED);
    REQUIRE(find(&tree, ".planning/深层/文档.md") &&
            find(&tree, ".planning/深层/文档.md")->state == NOTE_MODIFIED);
    REQUIRE(find(&tree, ".planning/extra.md") &&
            find(&tree, ".planning/extra.md")->state == NOTE_ADDED);
    REQUIRE(find(&tree, "staged.md") && find(&tree, "staged.md")->state == NOTE_ADDED);
    REQUIRE(find(&tree, "unchanged.md") && find(&tree, "unchanged.md")->state == NOTE_CLEAN);
    REQUIRE(find(&tree, "drafts") && find(&tree, "drafts")->state == NOTE_ADDED);
    REQUIRE(find(&tree, "drafts/keep.md") && !find(&tree, "drafts/skip.md"));
    REQUIRE(!find(&tree, "tmp") && !find(&tree, "private.bak.md") && tree.files.count == 5);
    REQUIRE(write_file("notes/.planning/深层/文档.md", "old"));
    REQUIRE(write_file("notes/drafts/.gitignore", ""));
    REQUIRE(read_tree(&tree, "."));
    REQUIRE(find(&tree, "notes/drafts/skip.md") && tree.files.count == 6);
    REQUIRE(find(&tree, "notes/.planning") && find(&tree, "notes/.planning")->state == NOTE_ADDED);
    tree_free(&tree);
    SDL_Quit();
    return 0;
}
