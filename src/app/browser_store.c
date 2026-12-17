#include "browser_store.h"
#ifdef XIE_WEB_LOCKS
#include "browser_lock.h"
static BrowserLock writer;
#endif

#include <emscripten/emscripten.h>
#include <SDL3/SDL.h>
#include <limits.h>
#include <string.h>
#include "platform/notes.h"
#include "core/edit.h"
#include "core/reader.h"
#include "picture.h"
#include <dirent.h>
#include <stdlib.h>
#include <unistd.h>

#ifdef XIE_STORE_PROBE
#define DB "xie-store-probe"
#else
#define DB "xie-notes"
#endif
#define KEY "workspace-1"

static BrowserReady on_ready;

static bool valid_name(const char *s)
{
    return s && *s && !strpbrk(s, "/\\:") && edit_valid_text(s, strlen(s)) &&
           (note_markdown(s) || picture_supported(s));
}

typedef struct Import {
    struct Import *next;
    void *owner;
    bool selected;
    char name[];
} Import;

/* One workspace and at most one IndexedDB write per browser instance. */
static Import *imports;
static bool publishing;
/* IndexedDB replaces the entire workspace, including other tabs' files. */
static void *baseline;
static int baseline_size;

bool browser_import_image(void *owner, const char *source, const char *name)
{
    SDL_PathInfo info;
    if (!owner || !valid_name(name) || !picture_supported(name) || strlen(name) > 4091 ||
        strpbrk(name, "[]|?#\r\n") || note_exists(name) || !SDL_GetPathInfo(source, &info) ||
        info.type != SDL_PATHTYPE_FILE || info.size > 32 * 1024 * 1024)
        return false;
    Import *item = calloc(1, sizeof *item + strlen(name) + 1);
    if (!item) return false;
    if (!SDL_CopyFile(source, name)) {
        unlink(name);
        free(item);
        return false;
    }
    strcpy(item->name, name);
    item->owner = owner;
    item->next = imports;
    imports = item;
    return true;
}

static void finish_images(bool saved)
{
    Import **slot = &imports;
    while (*slot) {
        Import *item = *slot;
        bool keep = saved && item->selected;
        item->selected = false;
        if (keep || !item->owner) {
            if (!keep) unlink(item->name);
            *slot = item->next;
            free(item);
        } else
            slot = &item->next;
    }
    publishing = false;
}

void browser_discard_image(void *owner, const char *name)
{
    Import **slot = &imports;
    while (*slot) {
        Import *item = *slot;
        if (item->owner == owner && (!name || !strcmp(name, item->name))) {
            /* Another tab may currently be saving a reference to this file. */
            if (!item->selected) {
                unlink(item->name);
                *slot = item->next;
                free(item);
                continue;
            }
            item->owner = NULL;
        }
        slot = &item->next;
    }
}

typedef struct {
    void *owner, *draft;
} Transfer;

static int select_image(const char *s, size_t n, void *context)
{
    Transfer *transfer = context;
    while (n >= 2 && s[0] == '.' && s[1] == '/') {
        s += 2;
        n -= 2;
    }
    for (Import *item = imports; item; item = item->next) {
        if (n != strlen(item->name) || memcmp(s, item->name, n)) continue;
        /* Ownership can change during an async write. Its selected set is
           frozen at submission and must survive both transfer and rollback. */
        if (!transfer)
            item->selected = true;
        else if (item->owner == transfer->owner)
            item->owner = transfer->draft;
        break;
    }
    return 0;
}

void browser_retain_images(void *owner, void *draft, const char *text, size_t len)
{
    if (!owner || !draft || owner == draft || !text || !len) return;
    for (Import *item = imports; item; item = item->next) {
        if (item->owner != owner) continue;
        Transfer transfer = {owner, draft};
        reader_images(text, len, select_image, &transfer);
        break;
    }
}

static bool write_name(SDL_IOStream *io, const char *name)
{
    size_t n = strlen(name);
    return valid_name(name) && n <= 4096 && SDL_WriteU32LE(io, (Uint32)n) &&
           SDL_WriteIO(io, name, n) == n;
}

typedef struct {
    SDL_IOStream *io;
    const char *active;
} Archive;

static SDL_EnumerationResult SDLCALL append_file(void *context, const char *dir, const char *name)
{
    Archive *archive = context;
    if (!valid_name(name) || !strcmp(name, archive->active)) return SDL_ENUM_CONTINUE;
    for (Import *item = imports; item; item = item->next)
        if (!item->selected && !strcmp(name, item->name)) return SDL_ENUM_CONTINUE;
    SDL_IOStream *io = archive->io;
    size_t len = 0;
    char *path = NULL;
    if (SDL_asprintf(&path, "%s%s", dir, name) < 0) return SDL_ENUM_FAILURE;
    char *data = SDL_LoadFile(path, &len);
    SDL_free(path);
    bool ok = data && len <= INT_MAX && write_name(io, name) && SDL_WriteU32LE(io, (Uint32)len) &&
              SDL_WriteIO(io, data, len) == len;
    SDL_free(data);
    return ok ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
}

typedef struct {
    char temp[64];
    char *path;
    BrowserDone done;
    void *archive;
    int size;
    void *context;
} Pending;

static void release_write(Pending *p)
{
    if (p->temp[0]) unlink(p->temp);
    SDL_free(p->archive);
    free(p->path);
    free(p);
}

static void committed(void *arg)
{
    Pending *p = arg;
    SDL_free(baseline);
    baseline = p->archive;
    baseline_size = p->size;
    p->archive = NULL;
    bool installed = !rename(p->temp, p->path);
    if (installed) p->temp[0] = 0;
#ifdef XIE_WEB_LOCKS
    browser_unlock(&writer);
#endif
    finish_images(true);
    p->done(p->context, installed ? STORE_SAVED : STORE_RELOAD);
    release_write(p);
}

static void abort_write(void *arg, BrowserResult status)
{
    Pending *p = arg;
#ifdef XIE_WEB_LOCKS
    browser_unlock(&writer);
#endif
    finish_images(false);
    p->done(p->context, status);
    release_write(p);
}

static void rejected(void *arg)
{
    abort_write(arg, STORE_FAILED);
}

static void checked_archive(void *arg, void *bytes, int size)
{
    Pending *p = arg;
    if (size != baseline_size || (baseline && (!bytes || memcmp(bytes, baseline, (size_t)size)))) {
        abort_write(p, STORE_STALE);
        return;
    }
    /* The exclusive lock spans the baseline read and this separate IDB request. */
    emscripten_idb_async_store(DB, KEY, p->archive, p->size, p, committed, rejected);
}

static void check_presence(void *arg, int present)
{
    if (!!present != !!baseline)
        abort_write(arg, STORE_STALE);
    else if (present)
        emscripten_idb_async_load(DB, KEY, arg, checked_archive, rejected);
    else
        checked_archive(arg, NULL, 0);
}

static void check_workspace(void *arg)
{
    emscripten_idb_async_exists(DB, KEY, arg, check_presence, rejected);
}

bool browser_store(const char *active, const void *bytes, size_t length, void *context,
                   BrowserDone done)
{
    if (publishing || !valid_name(active) || !note_markdown(active) || length > INT_MAX || !bytes ||
        !edit_valid_text(bytes, length))
        return false;
    Pending *p = calloc(1, sizeof *p);
    if (!p) return false;
    p->context = context;
    p->done = done;
    p->path = note_join("/notes", 6, active);
    if (!p->path) {
        free(p);
        return false;
    }
    /* Keep unpublished bytes out of the directory enumerated by later saves. */
    strcpy(p->temp, "/tmp/xie-save-XXXXXX");
    int fd = mkstemp(p->temp);
    if (fd < 0) {
        p->temp[0] = 0;
        release_write(p);
        return false;
    }
    bool ok = write(fd, bytes, length) == (ssize_t)length;
    if (close(fd) || !ok) {
        release_write(p);
        return false;
    }
    SDL_IOStream *io = SDL_IOFromDynamicMem();
    if (!io) {
        release_write(p);
        return false;
    }
    Archive archive = {io, active};
    publishing = true;
    ok = (!imports || !reader_images(bytes, length, select_image, NULL)) &&
         write_name(io, active) && write_name(io, active) && SDL_WriteU32LE(io, (Uint32)length) &&
         SDL_WriteIO(io, bytes, length) == length &&
         SDL_EnumerateDirectory("/notes", append_file, &archive) && SDL_WriteU32LE(io, 0);
    Sint64 size = SDL_TellIO(io);
    void *data = SDL_GetPointerProperty(SDL_GetIOProperties(io),
                                        SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, NULL);
    ok = ok && size > 0 && size <= INT_MAX && data;
    if (ok) {
        p->size = (int)size;
        p->archive = data;
        ok = SDL_SetPointerProperty(SDL_GetIOProperties(io),
                                    SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, NULL);
        if (!ok) p->archive = NULL;
    }
    SDL_CloseIO(io);
    if (ok) {
#ifdef XIE_WEB_LOCKS
        writer = (BrowserLock){p, check_workspace, rejected, 0};
        if (browser_lock(&writer, DB)) return true;
#endif
        check_workspace(p);
    } else {
        finish_images(false);
        release_write(p);
    }
    return ok;
}

static void start_workspace(void *context, const char *active, bool ok)
{
    /* The bundled example lives outside the restore destination. */
    if (!active &&
        (!note_make_directory("/notes") ||
         (!note_exists("/notes/welcome.md") && !SDL_CopyFile("/welcome.md", "/notes/welcome.md"))))
        ok = false;
    if (chdir("/notes")) ok = false;
    on_ready(context, ok ? active : NULL, ok);
}

static void unavailable(void *context)
{
    start_workspace(context, NULL, false);
}

static bool read_name(SDL_IOStream *io, char *name, Uint32 n)
{
    if (!n || n > 4096 || SDL_ReadIO(io, name, n) != n || memchr(name, 0, n)) return false;
    name[n] = 0;
    return valid_name(name);
}

static void discard_stage(const char *stage)
{
    DIR *dir = opendir(stage);
    if (dir) {
        struct dirent *entry;
        while ((entry = readdir(dir))) {
            if (!valid_name(entry->d_name)) continue;
            char *path = note_join(stage, strlen(stage), entry->d_name);
            if (path) unlink(path);
            free(path);
        }
        closedir(dir);
    }
    rmdir(stage);
}

static bool stage_file(const char *stage, const char *name, const char *data, size_t size)
{
    if (note_markdown(name) && !edit_valid_text(data, size)) return false;
    char *path = note_join(stage, strlen(stage), name);
    if (!path) return false;
    FILE *file = note_create(path); /* Exclusive creation rejects repeated names. */
    free(path);
    if (!file) return false;
    bool ok = fwrite(data, 1, size, file) == size;
    return !fclose(file) && ok;
}

static void loaded(void *context, void *bytes, int size)
{
    char active[4097], name[4097];
    Uint32 n, len;
    char stage[] = "/tmp/xie-restore-XXXXXX";
    SDL_IOStream *io = size > 0 ? SDL_IOFromConstMem(bytes, (size_t)size) : NULL;
    if (!io || !mkdtemp(stage)) {
        if (io) SDL_CloseIO(io);
        unavailable(context);
        return;
    }
    bool ok = SDL_ReadU32LE(io, &n) && read_name(io, active, n) && note_markdown(active);
    bool found = false;
    while (ok) {
        ok = SDL_ReadU32LE(io, &n);
        if (!ok || !n) break;
        ok = read_name(io, name, n) && SDL_ReadU32LE(io, &len);
        Sint64 pos = SDL_TellIO(io);
        if (!ok || pos < 0 || len > size - pos) {
            ok = false;
            break;
        }
        ok = stage_file(stage, name, (char *)bytes + pos, len) &&
             SDL_SeekIO(io, len, SDL_IO_SEEK_CUR) == pos + len;
        if (!strcmp(active, name)) found = true;
    }
    ok = ok && found && SDL_TellIO(io) == size;
    SDL_CloseIO(io);
    if (ok) {
        baseline = SDL_malloc((size_t)size);
        ok = baseline != NULL;
        if (ok) {
            memcpy(baseline, bytes, (size_t)size);
            baseline_size = size;
        }
    }
    ok = ok && !note_exists("/notes") && !rename(stage, "/notes");
    if (!ok) discard_stage(stage);
    start_workspace(context, ok ? active : NULL, ok);
}

static void exists(void *context, int present)
{
    if (present)
        emscripten_idb_async_load(DB, KEY, context, loaded, unavailable);
    else
        start_workspace(context, NULL, true);
}

void browser_restore(BrowserReady ready, void *context)
{
    SDL_free(baseline);
    baseline = NULL;
    baseline_size = 0;
    on_ready = ready;
    emscripten_idb_async_exists(DB, KEY, context, exists, unavailable);
}
