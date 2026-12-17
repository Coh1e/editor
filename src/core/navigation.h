#pragma once

#include "edit.h"
#include "grow.h"

/* owner is a borrowed tab. Ordinary tab visits use its live state. Positions
   are saved only for the two endpoints of an intra-document jump. */
typedef struct {
    void *owner;
    size_t anchor, caret, first;
    int positioned;
} Visit;

static inline void visit_save(Visit *v, const Edit *doc, size_t first)
{
    if (!v->positioned) return;
    v->anchor = doc->anchor;
    v->caret = doc->caret;
    v->first = first;
}

static inline void visit_restore(const Visit *v, Edit *doc, size_t *first)
{
    if (!v->positioned) return;
    /* Edits or reloads may have shortened the document. edit_move clamps
       both endpoints to the current UTF-8 buffer. */
    edit_move(doc, v->anchor, 0);
    edit_move(doc, v->caret, 1);
    *first = v->first;
}

static inline int visit_jump(Visit **trail, size_t *capacity, size_t *count, size_t *current,
                             Edit *doc, size_t first, size_t target)
{
    if (doc->caret == target && doc->anchor == target) return 1;
    if (!*count || xie_grow((void **)trail, capacity, *current + 2, sizeof **trail)) return 0;
    Visit *from = *trail + *current;
    from->positioned = 1;
    visit_save(from, doc, first);
    edit_move(doc, target, 0);
    from[1] = (Visit){from->owner, doc->anchor, doc->caret, first, 1};
    (*current)++;
    *count = *current + 1;
    return 1;
}

/* Prune closed tabs without merging distinct jumps in surviving documents. */
static inline void visit_remove(Visit *trail, size_t *count, size_t *current, void *owner)
{
    size_t kept = 0, previous = 0;
    for (size_t i = 0; i < *count; i++) {
        Visit v = trail[i];
        if (v.owner == owner) continue;
        if (!kept || trail[kept - 1].owner != v.owner || v.positioned || trail[kept - 1].positioned)
            trail[kept++] = v;
        if (i <= *current) previous = kept;
    }
    *count = kept;
    *current = previous ? previous - 1 : 0;
}
