#include "tree.h"

#include <stdlib.h>
#include <string.h>

#include "core/grow.h"
#include "platform/notes.h"

static size_t smaller(size_t a, size_t b)
{
    return a < b ? a : b;
}

void tree_free(Tree *t)
{
#ifdef XIE_TUI
    for (size_t i = 0; i < t->files.count; i++) free(t->files.items[i]);
    free(t->files.items);
    free(t->files.root);
    repository_free(t->files.repository);
#else
    catalog_free(&t->files);
#endif
    free(t->nodes);
    free(t->rows);
    *t = (Tree){0};
}

#ifndef XIE_TUI
bool tree_scan(Tree *t, const char *file, const char *root)
{
    t->ready = false;
    t->count = t->visible = t->selected = t->first = 0;
    t->current = SIZE_MAX;
    t->pending_g = false;
    return catalog_start(&t->files, file, root, NULL, 0, false);
}

#endif

/* Sort by component, with directories before leaf notes at each level. */
static int compare(const void *a, const void *b)
{
    const char *x = *(char *const *)a, *y = *(char *const *)b;
    for (;;) {
        const char *p = strchr(x, '/'), *q = strchr(y, '/');
        if (!p || !q) return p ? -1 : q ? 1 : strcmp(x, y);
        size_t nx = (size_t)(p - x), ny = (size_t)(q - y);
        int order = memcmp(x, y, nx < ny ? nx : ny);
        if (order) return order;
        if (nx != ny) return nx < ny ? -1 : 1;
        x = p + 1;
        y = q + 1;
    }
}

static void project(Tree *t, size_t selected)
{
    t->visible = t->selected = 0;
    for (size_t i = 0; i < t->count; i++) {
        TreeNode *n = &t->nodes[i];
        n->visible =
            n->parent == SIZE_MAX || (t->nodes[n->parent].visible && t->nodes[n->parent].expanded);
        if (!n->visible) continue;
        if (i == selected) t->selected = t->visible;
        t->rows[t->visible++] = i;
    }
}

void tree_reveal(Tree *t, const char *file)
{
    t->current = SIZE_MAX;
    if (!t->ready || !file) return;
    char *full = note_absolute(file);
    if (!full) return;
    for (size_t i = 0; i < t->count; i++) {
        TreeNode *n = &t->nodes[i];
        if (n->folder || note_compare_name(n->path, full) || !note_same(n->path, full)) continue;
        t->current = i;
        for (size_t p = n->parent; p != SIZE_MAX; p = t->nodes[p].parent)
            t->nodes[p].expanded = true;
        project(t, i);
        break;
    }
    free(full);
}

bool tree_build(Tree *t, const char *file)
{
    TreeFiles *c = &t->files;
#ifndef XIE_TUI
    if (c->worker) return false;
#endif
    if (!c->root) return false;
    if (c->count) qsort(c->items, c->count, sizeof(char *), compare);
    size_t root = strlen(c->root), previous = SIZE_MAX;
    t->count = 0;
    for (size_t i = 0; i < c->count; i++) {
        const char *path = c->items[i], *name = path + root;
        if (*name == '/') name++;
        while (previous != SIZE_MAX) {
            TreeNode *dir = &t->nodes[previous];
            size_t prefix = (size_t)(dir->name - dir->path) + dir->length + 1;
            if (!strncmp(dir->path, path, prefix)) {
                name = path + prefix;
                break;
            }
            previous = dir->parent;
        }
        for (;;) {
            const char *slash = strchr(name, '/');
            if (xie_grow((void **)&t->nodes, &t->capacity, t->count + 1, sizeof(TreeNode)))
                return false;
            size_t depth = previous == SIZE_MAX ? 0 : t->nodes[previous].depth + 1;
            t->nodes[t->count++] =
                (TreeNode){path,     name,  slash ? (size_t)(slash - name) : strlen(name),
                           previous, depth, slash != NULL,
                           false,    false, NOTE_CLEAN};
            if (!slash) {
                NoteState state = repository_state(c->repository, path);
                for (size_t j = t->count - 1; j != SIZE_MAX && t->nodes[j].state < state;
                     j = t->nodes[j].parent)
                    t->nodes[j].state = state;
                break;
            }
            previous = t->count - 1;
            name = slash + 1;
        }
    }
    free(t->rows);
    t->rows = calloc(t->count ? t->count : 1, sizeof(size_t));
    if (!t->rows) return false;
    t->ready = true;
    project(t, SIZE_MAX);
    tree_reveal(t, file);
    return true;
}

TreeNode *tree_selection(Tree *t)
{
    return t->selected < t->visible ? &t->nodes[t->rows[t->selected]] : NULL;
}

/* Merge two preorder traversals. Skip an unmatched folder with its subtree. */
void tree_replace(Tree *t, Tree *u)
{
    TreeNode *selected = tree_selection(t);
    size_t keep = SIZE_MAX;
    for (size_t i = 0, j = 0; i < t->count && j < u->count;) {
        TreeNode *a = &t->nodes[i], *b = &u->nodes[j];
        int order = a->depth != b->depth ? (a->depth > b->depth ? -1 : 1)
                    : a->folder != b->folder
                        ? (a->folder ? -1 : 1)
                        : memcmp(a->name, b->name, smaller(a->length, b->length));
        if (!order && a->length != b->length) order = a->length < b->length ? -1 : 1;
        if (!order) {
            b->expanded = a->expanded;
            if (a == selected) keep = j;
            i++;
            j++;
        } else if (order < 0) {
            do i++;
            while (i < t->count && t->nodes[i].depth > a->depth);
        } else {
            do j++;
            while (j < u->count && u->nodes[j].depth > b->depth);
        }
    }
    project(u, keep);
    u->first = smaller(t->first, u->selected);
    u->preferred = t->preferred;
    u->width = t->width;
    u->shown = t->shown;
    u->focused = t->focused;
    tree_free(t);
    *t = *u;
    *u = (Tree){0};
}

void tree_toggle(Tree *t)
{
    TreeNode *n = tree_selection(t);
    if (!n || !n->folder) return;
    n->expanded = !n->expanded;
    project(t, t->rows[t->selected]);
}

void tree_parent(Tree *t)
{
    TreeNode *n = tree_selection(t);
    if (!n) return;
    if (n->expanded)
        tree_toggle(t);
    else if (n->parent != SIZE_MAX)
        project(t, n->parent);
}

void tree_move(Tree *t, int delta)
{
    if (!t->visible) return;
    if (delta < 0)
        t->selected -= smaller(t->selected, (size_t)(-delta));
    else
        t->selected = smaller(t->visible - 1, t->selected + (size_t)delta);
}
