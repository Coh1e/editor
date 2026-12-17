#include "reload.h"
#include <stdlib.h>
#include <string.h>

struct ReloadFile {
    Storage file;
    Edit doc;
    int loaded, unchanged;
};

static void subscribe_files(Reload *r)
{
    r->next = changes_group();
    for (size_t i = 0; i < r->count; i++) {
        char *path = r->files[i].file.path;
        if (!path) continue;
        char *leaf = strrchr(path, '/');
        if (!leaf) continue;
        size_t n = (size_t)(leaf - path) + 1;
        size_t j = 0;
        for (; j < i; j++) {
            char *other = r->files[j].file.path;
            if (other && !strncmp(other, path, n) && !strchr(other + n, '/')) break;
        }
        if (j == i) {
            char keep = path[n];
            path[n] = 0;
            changes_include(r->next, path, 1);
            path[n] = keep;
        }
        changes_include(r->next, path, 0);
    }
}

static void retire(Reload *r)
{
    changes_close(r->changes);
    r->changes = NULL;
}

static void read_files(void *context)
{
    Reload *r = context;
    /* Subscribe before taking stamps. Even a write during retirement of
       the old group must either appear in this read or signal the next. */
    subscribe_files(r);
    retire(r);

    for (size_t i = 0; i < r->count; i++) {
        ReloadFile *entry = &r->files[i];
        Storage *s = &entry->file;
        if (!s->path) continue;
        NoteStamp before = {0}, after = {0};
        int stamped = note_stamp(s->path, &before);
        if (stamped && s->stamped && !memcmp(&s->stamp, &before, sizeof before)) {
            entry->unchanged = 1;
            continue;
        }
        entry->loaded = storage_load(s, &entry->doc);
        if (entry->loaded && stamped) {
            if (!note_stamp(s->path, &after) || memcmp(&before, &after, sizeof before))
                entry->loaded = 0;
            else {
                s->stamp = after;
                s->stamped = 1;
            }
        }
    }
}

static void discard_files(Reload *r)
{
    for (size_t i = 0; i < r->count; i++) {
        free(r->files[i].file.path);
        xie_buf_free(&r->files[i].file.disk);
        edit_free(&r->files[i].doc);
    }
    free(r->files);
    r->files = NULL;
    r->count = 0;
}

void reload_free(Reload *r)
{
    worker_join(r->worker);
    changes_close(r->next);
    retire(r);
    discard_files(r);
    *r = (Reload){0};
}

int reload_start(Reload *r, const Tabs *tabs, int force)
{
    if (r->worker) return 0;
    r->revision = tabs->revision;
    size_t paths = 0;
    for (size_t i = 0; i < tabs->count; i++) paths += tabs->items[i]->file.path != NULL;
    if (!paths) {
        retire(r);
        return 1;
    }
    r->files = calloc(tabs->count, sizeof *r->files);
    if (!r->files) {
        retire(r);
        return 0;
    }
    r->count = tabs->count;
    for (size_t i = 0; i < tabs->count; i++) {
        const Storage *src = &tabs->items[i]->file;
        if (!src->path) continue;
        Storage *dst = &r->files[i].file;
        dst->path = note_join("", 0, src->path);
        if (!dst->path) {
            discard_files(r);
            retire(r);
            return 0;
        }
        dst->stamped = !force && src->stamped && !src->external;
        dst->stamp = src->stamp;
    }
    r->worker = worker_start_watch(read_files, r);
    if (!r->worker) {
        discard_files(r);
        retire(r);
    }
    return r->worker != NULL;
}

intptr_t reload_event(const Reload *r)
{
    return r->worker ? worker_event(r->worker) : changes_event(r->changes);
}

static int apply(Buffer *b, ReloadFile *entry)
{
    Storage *src = &entry->file, *dst = &b->file;
    if (!src->path || entry->unchanged) return 0;
    if (entry->loaded && src->exists == dst->exists && src->disk.len == dst->disk.len &&
        (!src->disk.len || !memcmp(src->disk.data, dst->disk.data, src->disk.len))) {
        dst->external = 0;
        dst->stamped = src->stamped;
        dst->stamp = src->stamp;
        return 0;
    }
    if (!entry->loaded || !src->exists || !xie_undo_clean(&b->doc.history)) {
        dst->external = 1;
        return 0;
    }
    edit_move(&entry->doc, b->doc.anchor, 0);
    edit_move(&entry->doc, b->doc.caret, 1);
    folds_free(&b->folds);
    edit_free(&b->doc);
    b->doc = entry->doc;
    b->layout_id = 0;
    entry->doc = (Edit){0};
    xie_buf_free(&dst->disk);
    free(dst->path);
    *dst = *src;
    *src = (Storage){0};
    if (b->preview_edit) buffer_checkpoint(b);
    return 1;
}

int reload_finish(Reload *r, Tabs *tabs)
{
    changes_collect(r->worker, &r->next);
    r->worker = NULL;
    r->changes = r->next;
    r->next = NULL;
    int replaced = 0;
    if (r->revision == tabs->revision && r->count == tabs->count) {
        for (size_t i = 0; i < tabs->count; i++)
            if (apply(tabs->items[i], &r->files[i]) && tabs->items[i] == tabs->active) replaced = 1;
    }
    discard_files(r);
    return replaced;
}
