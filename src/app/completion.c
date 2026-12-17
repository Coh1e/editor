#include "completion.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/grow.h"
#include "core/reader.h"
#include "platform/notes.h"

static unsigned char fold(unsigned char c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* Compare complete UTF-8 sequences. A partial byte match across two Chinese
 * characters must not count as a hit. Prefer contiguous runs and prefixes. */
int catalog_match(const char *path, const char *query)
{
    const char *p = path;
    int cost = 0;
    while (*query) {
        if (!*p) return -1;
        size_t n = 1;
        while (((unsigned char)p[n] & 0xc0) == 0x80) n++;
        if (fold(*p) == fold(*query) && (n == 1 || !strncmp(p, query, n))) {
            query += n;
        } else {
            if (cost < 1000000) cost += 2;
        }
        p += n;
    }
    return cost;
}

static void clear_titles(Completion *c)
{
    reader_outline_free(&c->outline);
    free(c->target);
    c->target = NULL;
}

void completion_clear(Completion *c)
{
    clear_titles(c);
    for (size_t i = 0; i < c->note_count; i++) free(c->names[i]);
    free(c->names);
    free(c->items);
    *c = (Completion){0};
}

bool completion_prefix(const Edit *e, size_t *start)
{
    if (e->anchor != e->caret) return false;
    const char *s = e->text.data;
    size_t p = e->caret;
    while (p && !strchr("[]|\n", s[p - 1])) p--;
    if (p < 2 || s[p - 1] != '[' || s[p - 2] != '[') return false;
    size_t line = p - 2;
    while (line && s[line - 1] != '\n') line--;
    size_t ticks = 0;
    for (size_t i = line; i < p - 2;) {
        if (s[i] == '\\' && !ticks) {
            if (i + 1 == p - 2) return false;
            i += 2;
        } else if (s[i] == 96) {
            size_t j = i;
            while (s[i] == 96) i++;
            if (!ticks)
                ticks = i - j;
            else if (ticks == i - j)
                ticks = 0;
        } else
            i++;
    }
    *start = p;
    return !ticks;
}

static const char *base(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static int compare_name(const void *a, const void *b)
{
    const char *x = base(*(char *const *)a), *y = base(*(char *const *)b);
    return note_compare_name(x, y);
}

static char *directory(const char *file, const char *root)
{
    if (!file && root) return note_join(root, strlen(root), "");
    char *path = note_absolute(file ? file : ".");
    if (file && path) path[base(path) - path] = 0;
    return path;
}

static char *relative_name(const char *dir, const char *path)
{
    size_t common = 0;
    for (size_t i = 0; dir[i] && dir[i] == path[i]; i++)
        if (dir[i] == '/') common = i + 1;
    if (!common) return NULL;
    size_t depth = 0;
    for (const char *p = dir + common; *p; p++) depth += *p == '/';
    size_t prefix = depth ? 3 * depth : 2;
    char *out = malloc(prefix + strlen(path + common) + 1);
    if (!out) return NULL;
    if (!depth) memcpy(out, "./", 2);
    for (size_t j = 0; j < depth; j++) memcpy(out + j * 3, "../", 3);
    strcpy(out + prefix, path + common);
    return out;
}

bool completion_prepare(Completion *c, CompletionFiles *files, const char *source)
{
    if (c->prepared) return true;
    if (!files->root) return false;
    if (files->count) {
        c->names = calloc(files->count, sizeof(char *));
        if (!c->names) return false;
        qsort(files->items, files->count, sizeof(char *), compare_name);
    }
    char *dir = directory(source, files->root);
    if (!dir) return false;
    size_t root = strlen(files->root);
    for (size_t i = 0; i < files->count; i++) {
        const char *path = files->items[i], *name = base(path);
        bool unique =
            (!i || compare_name(files->items + i, files->items + i - 1)) &&
            (i + 1 == files->count || compare_name(files->items + i, files->items + i + 1));
        const char *value = name;
        char *relative = NULL;
        if (!unique) {
            char *local = note_join(dir, strlen(dir), name);
            bool nearby = local && note_same(local, path);
            free(local);
            if (!nearby) {
                value = path + root;
                if (*value == '/') value++;
                if (source) relative = relative_name(dir, path);
                if (relative && (!strchr(value, '/') || strlen(relative) < strlen(value)))
                    value = relative;
                else if (!strchr(value, '/'))
                    continue;
            }
        }
        size_t n = strlen(value);
        if (n > 3 && !strcmp(value + n - 3, ".md")) n -= 3;
        char *copy = malloc(n + 1);
        if (copy) {
            memcpy(copy, value, n);
            copy[n] = 0;
        }
        if (copy && note_markdown(copy) && value[n]) {
            free(copy);
            copy = note_join("", 0, value);
        }
        free(relative);
        if (!copy) goto fail;
        if (!*copy || strpbrk(copy, "[]#|%\r\n")) {
            free(copy);
            continue;
        }
        c->names[c->note_count++] = copy;
    }
    free(dir);
    c->prepared = true;
    return true;
fail:
    free(dir);
    return false;
}

const char *completion_target(const CompletionFiles *files, const char *source, char *query)
{
    if (!*query) return "";
    if (!note_markdown(query)) strcat(query, ".md");
    bool rooted = strchr(query, '/') && strncmp(query, "./", 2) && strncmp(query, "../", 3);
    char *dir = directory(source, files->root);
    if (!dir) return NULL;
    const char *folder = rooted ? files->root : dir;
    char *direct = note_join(folder, strlen(folder), query);
    free(dir);
    if (!direct) return NULL;
    const char *found = NULL;
    size_t count = 0;
    for (size_t i = 0; i < files->count; i++) {
        const char *path = files->items[i];
        if (note_compare_name(base(query), base(path))) continue;
        if (note_same(direct, path)) {
            found = path;
            count = 1;
            break;
        }
        if (!strchr(query, '/')) {
            found = path;
            count++;
        }
    }
    free(direct);
    return count == 1 ? found : NULL;
}

size_t heading_offset(const Edit *e, const char *name)
{
    ReaderOutline outline = {0};
    size_t offset = SIZE_MAX;
    if (reader_outline(&outline, e->text.data, e->text.len)) return offset;
    for (size_t i = 0; i < outline.count; i++) {
        if (strcmp(outline.items[i].id, name)) continue;
        offset = outline.items[i].offset;
        break;
    }
    reader_outline_free(&outline);
    return offset;
}

bool completion_headings(Completion *c, const char *target, const char *buffer, size_t len)
{
    if (c->target && !strcmp(target, c->target)) return true;
    clear_titles(c);
    if (buffer && !reader_outline(&c->outline, buffer, len)) c->target = note_join("", 0, target);
    return c->target != NULL;
}

static int compare_score(const void *a, const void *b)
{
    const Suggestion *x = a, *y = b;
    return x->score != y->score ? x->score - y->score : strcmp(x->value, y->value);
}

bool completion_filter(Completion *c, const char *query, bool headings)
{
    c->count = c->selected = 0;
    size_t total = headings ? c->outline.count : c->note_count;
    if (total && xie_grow((void **)&c->items, &c->capacity, total, sizeof(Suggestion)))
        return false;
    for (size_t i = 0; i < total; i++) {
        const char *value = headings ? c->outline.items[i].id : c->names[i];
        int score = catalog_match(value, query);
        if (*value && score >= 0) c->items[c->count++] = (Suggestion){value, score};
    }
    if (c->count) qsort(c->items, c->count, sizeof(Suggestion), compare_score);
    return true;
}

bool completion_insert(Completion *c, Edit *e, unsigned long long now)
{
    if (c->selected >= c->count || e->caret < c->start) return false;
    const char *value = c->items[c->selected].value;
    size_t end = e->caret;
    const char *s = e->text.data;
    bool close = s[end] != '|' && s[end] != '#';
    if (close) {
        if (s[end] == ']') end++;
        if (s[end] == ']') end++;
    }
    size_t len = strlen(value);
    char *insert = malloc(len + 3);
    if (!insert) return false;
    memcpy(insert, value, len);
    strcpy(insert + len, close ? "]]" : "");
    size_t caret = e->caret;
    edit_move(e, c->start, 0);
    edit_move(e, end, 1);
    int failed = edit_replace(e, insert, now);
    free(insert);
    if (failed) edit_move(e, caret, 0);
    xie_undo_break(&e->history);
    return !failed;
}
