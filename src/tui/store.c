#include "store.h"
#include "platform/atomic_file.h"
#include <stdlib.h>
#include <string.h>

static int read_bytes(const char *path, xie_buffer *b)
{
    FILE *fp = note_open(path);
    if (!fp) return note_exists(path) ? -1 : 0;
    char block[16384];
    size_t n;
    int result = 1;
    while ((n = fread(block, 1, sizeof block, fp))) {
        if (xie_buf_insert(b, b->len, block, n)) {
            result = -1;
            break;
        }
    }
    if (ferror(fp)) result = -1;
    fclose(fp);
    return result;
}

static int load(Storage *s, Edit *e, int require_file)
{
    xie_buffer disk = {0};
    int exists = s->path ? read_bytes(s->path, &disk) : 0;
    Edit next;
    if (exists < require_file || edit_init(&next, disk.data ? disk.data : "", disk.len)) {
        xie_buf_free(&disk);
        return 0;
    }
    edit_free(e);
    *e = next;
    xie_buf_free(&s->disk);
    s->disk = disk;
    s->exists = exists;
    s->external = s->stamped = 0;
    return 1;
}

int storage_load(Storage *s, Edit *e)
{
    return load(s, e, 0);
}
int storage_reload(Storage *s, Edit *e)
{
    return load(s, e, 1);
}

static int save_against(Storage *s, Edit *e, const xie_buffer *expected, int present,
                        StorageConflict *conflict)
{
    if (!s->path) return 0;
    xie_buffer out = {0}, current = {0};
    int result = 0;
    size_t size = strlen(s->path) + 48;
    char *tmp = malloc(size);
    if (!tmp || edit_encode(e, &out)) goto done;
    FILE *f = NULL;
    for (int i = 0; i < 32 && !f; i++) {
        snprintf(tmp, size, "%s.xie-%d.tmp", s->path, i);
        f = note_create(tmp);
    }
    if (!f) goto done;
    int ok = !out.len || fwrite(out.data, 1, out.len, f) == out.len;
    if (fclose(f)) ok = 0;
    NoteStamp written = {0};
    int stamped = ok && note_stamp(tmp, &written);
    int exists = read_bytes(s->path, &current);
    if (ok && exists >= 0) {
        if (exists != present || current.len != expected->len ||
            (current.len && memcmp(current.data, expected->data, current.len))) {
            if (conflict) {
                *conflict = (StorageConflict){s, current, exists};
                current = (xie_buffer){0};
            }
            result = -1;
        } else if (atomic_replace_file(tmp, s->path, exists)) {
            result = 1;
            xie_buf_free(&s->disk);
            s->disk = out;
            out = (xie_buffer){0};
            s->exists = 1;
            s->external = 0;
            s->stamped = stamped && note_stamp(s->path, &s->stamp) &&
                         s->stamp.device == written.device && s->stamp.file == written.file &&
                         s->stamp.size == written.size && s->stamp.modified == written.modified &&
                         s->stamp.msec_part == written.msec_part;
            xie_undo_mark_saved(&e->history);
            xie_undo_break(&e->history);
        }
    }
    if (result != 1) atomic_discard_temp(tmp);
done:
    xie_buf_free(&current);
    xie_buf_free(&out);
    free(tmp);
    return result;
}

void storage_cancel(StorageConflict *conflict)
{
    xie_buf_free(&conflict->bytes);
    *conflict = (StorageConflict){0};
}

int storage_save(Storage *s, Edit *e, StorageConflict *conflict)
{
    if (conflict) storage_cancel(conflict);
    return save_against(s, e, &s->disk, s->exists, conflict);
}

int storage_confirm(Storage *s, Edit *e, StorageConflict *conflict)
{
    if (!conflict || conflict->owner != s) return 0;
    int result = save_against(s, e, &conflict->bytes, conflict->exists, NULL);
    storage_cancel(conflict);
    return result;
}
