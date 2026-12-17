#include "repository.h"
#include "notes.h"
#include "core/grow.h"

#include <stdlib.h>
#include <string.h>

#ifndef __EMSCRIPTEN__
#include <git2.h>

typedef struct {
    char *path;
    NoteState state;
} Change;

struct Repository {
    char *base;
    git_repository *probe;
    git_index *index;
    Change *changes;
    size_t count, capacity;
};

static int ordering(const void *left, const void *right)
{
    const Change *a = left, *b = right;
#ifdef _WIN32
    return _stricmp(a->path, b->path);
#else
    return strcmp(a->path, b->path);
#endif
}

static int record_change(const char *relative, unsigned status, void *context)
{
    Repository *r = context;
    NoteState state = status & GIT_STATUS_IGNORED                           ? NOTE_IGNORED
                      : status & (GIT_STATUS_INDEX_NEW | GIT_STATUS_WT_NEW) ? NOTE_ADDED
                                                                            : NOTE_MODIFIED;
    if (state != NOTE_IGNORED && !note_markdown(relative)) return 0;
    if (xie_grow((void **)&r->changes, &r->capacity, r->count + 1, sizeof(Change))) return -1;
    char *path = note_join(r->base, strlen(r->base), relative);
    if (!path) return -1;
    size_t len = strlen(path);
    if (len && path[len - 1] == '/') path[len - 1] = 0;
    r->changes[r->count++] = (Change){path, state};
    return 0;
}

void repository_free(Repository *r)
{
    if (!r) return;
    for (size_t i = 0; i < r->count; i++) free(r->changes[i].path);
    free(r->changes);
    if (r->probe) {
        git_index_free(r->index);
        git_repository_free(r->probe);
        git_libgit2_shutdown();
    }
    free(r->base);
    free(r);
}

static Repository *read_changes(const char *root, int probe)
{
    if (git_libgit2_init() < 0) return NULL;
    Repository *r = NULL;
    git_repository *repo = NULL;
    git_status_options opts;
    if (git_status_options_init(&opts, GIT_STATUS_OPTIONS_VERSION)) goto done;
    if (git_repository_open_ext(&repo, root, 0, NULL) || !git_repository_workdir(repo)) goto done;
    r = calloc(1, sizeof(*r));
    if (!r || !(r->base = note_absolute(git_repository_workdir(repo)))) goto fail;
    size_t n = strlen(r->base);
    while (n > 1 && r->base[n - 1] == '/') r->base[--n] = 0;
#ifdef _WIN32
    if (_strnicmp(root, r->base, n)) goto fail;
#else
    if (strncmp(root, r->base, n)) goto fail;
#endif
    char *prefix = (char *)root + n;
    if (*prefix == '/') prefix++;
    if (*prefix) {
        /* Explicitly opening an ignored directory still permits browsing it. */
        int ignored = 0;
        if (git_ignore_path_is_ignored(&ignored, repo, prefix) || ignored) goto fail;
        opts.pathspec.strings = &prefix;
        opts.pathspec.count = 1;
    }
    opts.flags = GIT_STATUS_OPT_INCLUDE_IGNORED | GIT_STATUS_OPT_INCLUDE_UNTRACKED |
                 GIT_STATUS_OPT_RECURSE_UNTRACKED_DIRS | GIT_STATUS_OPT_EXCLUDE_SUBMODULES |
                 GIT_STATUS_OPT_DISABLE_PATHSPEC_MATCH;
    if (probe) {
        if (git_repository_index(&r->index, repo)) goto fail;
        r->probe = repo;
        return r;
    }
    if (git_status_foreach_ext(repo, &opts, record_change, r)) goto fail;
    if (r->count) qsort(r->changes, r->count, sizeof(Change), ordering);
    goto done;
fail:
    repository_free(r);
    r = NULL;
done:
    git_repository_free(repo);
    git_libgit2_shutdown();
    return r;
}

Repository *repository_read(const char *root)
{
    return read_changes(root, 0);
}

Repository *repository_probe(const char *root)
{
    return read_changes(root, 1);
}

static const char *relative_path(const Repository *r, const char *path)
{
    size_t n = strlen(r->base);
    if (strlen(path) <= n) return NULL;
    return path + n + (path[n] == '/');
}

int repository_prune(const Repository *r, const char *path, int directory)
{
    if (!r || !r->probe) return 0;
    const char *relative = relative_path(r, path);
    int ignored = 0;
    if (!relative || git_ignore_path_is_ignored(&ignored, r->probe, relative) || !ignored) return 0;
    size_t pos;
    if (!directory) return git_index_find(&pos, r->index, relative) == GIT_ENOTFOUND;
    /* A directory ignored today can still contain previously tracked files. */
    char *prefix = note_join(relative, strlen(relative), "");
    int skip = prefix && git_index_find_prefix(&pos, r->index, prefix) == GIT_ENOTFOUND;
    free(prefix);
    return skip;
}

NoteState repository_state(const Repository *r, const char *path)
{
    if (r && r->probe) {
        const char *relative = relative_path(r, path);
        unsigned status = 0;
        if (!relative) return NOTE_CLEAN;
        if (git_status_file(&status, r->probe, relative)) {
            int ignored = 0;
            return !git_ignore_path_is_ignored(&ignored, r->probe, relative) && ignored
                       ? NOTE_IGNORED
                       : NOTE_CLEAN;
        }
        if (status & GIT_STATUS_IGNORED) return NOTE_IGNORED;
        if (status & (GIT_STATUS_INDEX_NEW | GIT_STATUS_WT_NEW)) return NOTE_ADDED;
        return status ? NOTE_MODIFIED : NOTE_CLEAN;
    }
    if (!r || !r->count) return NOTE_CLEAN;
    Change key = {(char *)path, NOTE_CLEAN};
    const Change *found = bsearch(&key, r->changes, r->count, sizeof(Change), ordering);
    return found ? found->state : NOTE_CLEAN;
}
NoteState repository_folder(const Repository *r, const char *path)
{
    NoteState state = repository_state(r, path);
    if (!r || !r->count || state == NOTE_IGNORED) return state;
    size_t n = strlen(path);
    char *prefix = note_join(path, n, "");
    if (!prefix) return state;
    n = strlen(prefix);
    Change key = {prefix, NOTE_CLEAN};
    size_t lo = 0, hi = r->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (ordering(&r->changes[mid], &key) < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    for (size_t i = lo; i < r->count; i++) {
        Change *c = &r->changes[i];
#ifdef _WIN32
        if (_strnicmp(c->path, prefix, n)) break;
#else
        if (strncmp(c->path, prefix, n)) break;
#endif
        if (c->state == NOTE_MODIFIED) {
            state = NOTE_MODIFIED;
            break;
        }
        if (c->state == NOTE_ADDED) state = NOTE_ADDED;
    }
    free(prefix);
    return state;
}
#else
Repository *repository_read(const char *root)
{
    (void)root;
    return NULL;
}
Repository *repository_probe(const char *root)
{
    (void)root;
    return NULL;
}
int repository_prune(const Repository *r, const char *path, int directory)
{
    (void)r;
    (void)path;
    (void)directory;
    return 0;
}
void repository_free(Repository *r)
{
    (void)r;
}
NoteState repository_folder(const Repository *r, const char *path)
{
    return repository_state(r, path);
}
NoteState repository_state(const Repository *r, const char *path)
{
    (void)r;
    (void)path;
    return NOTE_CLEAN;
}
#endif
