#include "app/browser_store.h"
#include "platform/notes.h"
#include <SDL3/SDL.h>
#include <emscripten/emscripten.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                     \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static unsigned char record[1024];
static int length, result, writes;
static unsigned char pending[1024];
static int pending_size;
static bool defer_read;
static em_idb_onload_func resume_read;
static void *read_context;
static void *owner;
static em_arg_callback_func commit, reject;
static const char *file = "计划.md";

void emscripten_idb_async_exists(const char *db, const char *key, void *arg, em_idb_exists_func yes,
                                 em_arg_callback_func no)
{
    if (strcmp(db, "xie-notes") || strcmp(key, "workspace-1"))
        no(arg);
    else
        yes(arg, length > 0);
}

void emscripten_idb_async_load(const char *db, const char *key, void *arg, em_idb_onload_func yes,
                               em_arg_callback_func no)
{
    if (strcmp(db, "xie-notes") || strcmp(key, "workspace-1"))
        no(arg);
    else if (defer_read) {
        read_context = arg;
        resume_read = yes;
    } else
        yes(arg, record, length);
}

void emscripten_idb_async_store(const char *db, const char *key, void *data, int n, void *arg,
                                em_arg_callback_func yes, em_arg_callback_func no)
{
    if (strcmp(db, "xie-notes") || strcmp(key, "workspace-1") || n <= 0 ||
        n >= (int)sizeof record) {
        no(arg);
        return;
    }
    memcpy(pending, data, (size_t)n);
    pending_size = n;
    owner = arg;
    commit = yes;
    reject = no;
}

static void accept(void)
{
    memcpy(record, pending, (size_t)pending_size);
    length = pending_size;
    writes++;
    commit(owner);
}

static void done(void *arg, BrowserResult status)
{
    *(int *)arg = status == STORE_SAVED    ? 1
                  : status == STORE_RELOAD ? 2
                  : status == STORE_STALE  ? -2
                                           : -1;
}

static void ready(void *arg, const char *active, bool ok)
{
    *(int *)arg = !ok ? (active ? -2 : -1) : !active ? 1 : !strcmp(active, file) ? 2 : 3;
}

static int content(const char *name, const char *expected, size_t len)
{
    size_t n;
    char *bytes = SDL_LoadFile(name, &n);
    int ok = bytes && n == len && !memcmp(bytes, expected, len);
    SDL_free(bytes);
    return ok;
}

static int packed(const char *data)
{
    size_t n = strlen(data);
    for (size_t i = 0; i + n <= (size_t)length; i++)
        if (!memcmp(record + i, data, n)) return 1;
    return 0;
}

static int image_test(void)
{
    int first, second;
    CHECK(SDL_SaveFile("/drop.png", "image-ONE", 9) && SDL_SaveFile("/other.png", "image-TWO", 9));
    CHECK(browser_import_image(&first, "/drop.png", "插图.png"));
    CHECK(!browser_import_image(&second, "/other.png", "插图.png"));
    CHECK(browser_import_image(&second, "/other.png", "other.png"));
    const char *example = "~~~\n![[插图.png]]\n~~~\n[[other.png]]";
    CHECK(browser_store("copy.md", example, strlen(example), &result, done));
    accept();
    CHECK(result == 1 && !packed("image-ONE") && !packed("image-TWO"));
    const char *embed = "![[插图.png]]";
    CHECK(browser_store("copy.md", embed, strlen(embed), &result, done));
    CHECK(!browser_store("busy.md", "x", 1, &result, done));
    reject(owner);
    CHECK(result == -1 && content("插图.png", "image-ONE", 9));
    CHECK(browser_store("copy.md", "undo", 4, &result, done));
    accept();
    CHECK(!packed("image-ONE") && !packed("image-TWO"));
    CHECK(browser_store("copy.md", embed, strlen(embed), &result, done));
    browser_discard_image(&first, NULL);
    CHECK(note_exists("插图.png"));
    accept();
    CHECK(packed("image-ONE") && !packed("image-TWO") && note_exists("插图.png"));
    browser_discard_image(&second, NULL);
    CHECK(!note_exists("other.png"));
    CHECK(browser_import_image(&first, "/other.png", "other.png"));
    const char *standard = "before ![alt](./%6Fth&#101;r.png) after";
    CHECK(browser_store("copy.md", standard, strlen(standard), &result, done));
    browser_discard_image(&first, NULL);
    reject(owner);
    CHECK(!note_exists("other.png"));
    CHECK(browser_import_image(&second, "/other.png", "other.png"));
    CHECK(browser_store("copy.md", standard, strlen(standard), &result, done));
    accept();
    browser_discard_image(&second, NULL);
    CHECK(packed("image-ONE") && packed("image-TWO") && note_exists("other.png"));
    return 0;
}

static int shared_drafts(void)
{
    int original, other, last;
    const char *wiki = "![[共享.png|80]]";
    const char *standard = "![说明](./共享.png)";
    const char *example = "---\ncover: ![[unused.png]]\n---\n"
                          "~~~\n![[unused.png]]\n~~~\n[link](unused.png)";
    CHECK(SDL_SaveFile("/shared.png", "draft-bytes", 11));
    CHECK(browser_import_image(&original, "/shared.png", "共享.png"));
    CHECK(browser_import_image(&original, "/shared.png", "unused.png"));
    browser_retain_images(&original, &last, example, strlen(example));
    browser_retain_images(&original, &other, wiki, strlen(wiki));
    browser_discard_image(&original, NULL);
    CHECK(!note_exists("unused.png") && content("共享.png", "draft-bytes", 11));
    CHECK(browser_store("unrelated.md", example, strlen(example), &result, done));
    /* A successful unrelated write must not commit an adopted image. */
    browser_retain_images(&other, &last, standard, strlen(standard));
    browser_discard_image(&other, NULL);
    accept();
    CHECK(result == 1 && !packed("draft-bytes") && note_exists("共享.png"));
    CHECK(browser_store("shared.md", standard, strlen(standard), &result, done));
    browser_retain_images(&last, &other, wiki, strlen(wiki));
    browser_discard_image(&last, NULL);
    reject(owner);
    CHECK(result == -1 && content("共享.png", "draft-bytes", 11));
    CHECK(browser_store("retry.md", wiki, strlen(wiki), &result, done));
    accept();
    browser_discard_image(&other, NULL);
    CHECK(result == 1 && packed("draft-bytes") && content("共享.png", "draft-bytes", 11));
    CHECK(browser_import_image(&original, "/shared.png", "temp.png"));
    const char *html = "<img src=\"temp.png\">";
    browser_retain_images(&original, &other, html, strlen(html));
    browser_discard_image(&original, NULL);
    CHECK(note_exists("temp.png"));
    browser_discard_image(&other, NULL);
    CHECK(!note_exists("temp.png"));
    return 0;
}

static int rejected(void)
{
    result = 0;
    browser_restore(ready, &result);
    CHECK(result == -1 && writes == 1 && content("welcome.md", "initial", 7));
    CHECK(!note_exists(file) && !note_exists("image.png") && !note_exists("empty.md"));
    DIR *tmp = opendir("/tmp");
    CHECK(tmp);
    struct dirent *entry;
    while ((entry = readdir(tmp))) CHECK(strncmp(entry->d_name, "xie-restore-", 12));
    closedir(tmp);
    CHECK(!remove("welcome.md") && !chdir("/") && !rmdir("/notes"));
    return 0;
}

int main(void)
{
    CHECK(SDL_SaveFile("/welcome.md", "initial", 7));
    browser_restore(ready, &result);
    CHECK(result == 1 && content("welcome.md", "initial", 7));
    CHECK(SDL_SaveFile("welcome.md", "custom", 6) && SDL_SaveFile(file, "old", 3));
    CHECK(SDL_SaveFile("image.png", "\0\xff", 2) && SDL_SaveFile("empty.md", "", 0));
    result = 0;
    CHECK(!browser_store("../bad.md", "x", 1, &result, done) && !pending_size);
    CHECK(!browser_store("image.png", "x", 1, &result, done) && !pending_size);
    length = 1; /* A different page created a record after our empty restore. */
    CHECK(browser_store("welcome.md", "draft", 5, &result, done));
    CHECK(result == -2 && !commit && !writes && content("welcome.md", "custom", 6));
    length = result = 0;
    CHECK(browser_store("welcome.md", "leaked", 6, &result, done) && reject && !result);
    CHECK(content("welcome.md", "custom", 6));
    reject(owner);
    CHECK(result == -1 && !writes && content("welcome.md", "custom", 6));
    result = 0;
    CHECK(browser_store("failed.md", "draft", 5, &result, done) && !result &&
          !note_exists("failed.md"));
    reject(owner);
    CHECK(result == -1 && !writes && !note_exists("failed.md"));
    result = 0;
    char draft[] = "正文";
    CHECK(browser_store(file, draft, 6, &result, done) && !result && commit);
    CHECK(content(file, "old", 3));
    memcpy(draft, "edited", 6);
    accept();
    CHECK(result == 1 && writes == 1 && length > 20 && content(file, "正文", 6));
    CHECK(!chdir("/") && !rename("/notes", "/original"));
    int total = length;
    length--;
    CHECK(!rejected());
    length = total + 1;
    CHECK(!rejected());
    length = total;
    unsigned char *body = NULL;
    for (int i = 0; i <= length - 6; i++)
        if (!memcmp(record + i, "正文", 6)) body = record + i;
    CHECK(body);
    unsigned char saved = *body;
    *body = 0xff;
    CHECK(!rejected());
    *body = saved;
    /* Replace the terminator with a duplicate empty note and a new terminator. */
    const char extra[] = "\x08\0\0\0"
                         "empty.md"
                         "\0\0\0\0\0\0\0\0";
    CHECK((size_t)total + sizeof extra < sizeof record);
    memcpy(record + total - 4, extra, sizeof extra - 1);
    length = total - 4 + sizeof extra - 1;
    CHECK(!rejected());
    memset(record + total - 4, 0, 4);
    length = total;
    /* A valid but absent active name must not publish the other files. */
    memcpy(record + 4, "absent.md", 9);
    CHECK(!rejected());
    memcpy(record + 4, file, strlen(file));
    record[4] = '/';
    CHECK(!rejected());
    record[4] = (unsigned char)file[0];
    browser_restore(ready, &result);
    CHECK(result == 2 && writes == 1 && content("welcome.md", "custom", 6));
    CHECK(!note_exists("failed.md"));
    /* A second page edits another file without changing the archive length. */
    CHECK(body && !memcmp(body, "正文", 6));
    commit = NULL;
    result = 0;
    defer_read = true;
    CHECK(browser_store("welcome.md", "draft", 5, &result, done));
    CHECK(!commit && !result && resume_read && read_context);
    CHECK(!browser_store(file, "second", 6, &result, done));
    memcpy(body, "异页", 6);
    defer_read = false;
    resume_read(read_context, record, length);
    CHECK(result == -2 && !commit && writes == 1 && content("welcome.md", "custom", 6));
    CHECK(!memcmp(body, "异页", 6));
    memcpy(body, "正文", 6);
    length = 0;
    result = 0;
    CHECK(browser_store("failed.md", "draft", 5, &result, done));
    CHECK(result == -2 && !commit && !note_exists("failed.md"));
    length = total;
    result = 0;
    CHECK(browser_store("failed.md", "retry", 5, &result, done) && !result &&
          !note_exists("failed.md"));
    accept();
    CHECK(result == 1 && writes == 2 && content("failed.md", "retry", 5));
    CHECK(content(file, "正文", 6) && content("image.png", "\0\xff", 2) &&
          content("empty.md", "", 0));
    result = 0;
    CHECK(browser_store("blank.md", "", 0, &result, done) && !result);
    accept();
    CHECK(result == 1 && content("blank.md", "", 0));
    CHECK(!image_test());
    CHECK(!shared_drafts());
    result = 0;
    CHECK(browser_store("blocked.md", "safe", 4, &result, done) && !result);
    CHECK(note_make_directory("blocked.md"));
    accept();
    CHECK(result == 2 && note_directory("blocked.md"));
    DIR *tmp = opendir("/tmp");
    CHECK(tmp);
    struct dirent *entry;
    while ((entry = readdir(tmp))) CHECK(strncmp(entry->d_name, "xie-save-", 9));
    closedir(tmp);
    return 0;
}
