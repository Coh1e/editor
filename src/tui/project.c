#include "project.h"
#include "theme.h"
#include "app/session.h"
#include "platform/config.h"
#include <stdlib.h>
#include <string.h>

void project_free(Project *project)
{
    free(project->file);
    *project = (Project){0};
}

int project_save(const Project *project, const Tabs *tabs)
{
    if (!project->file || project->transient) return 1;
    Session s = {.width = project->width,
                 .numbers = project->numbers,
                 .full_line = project->full_line,
                 .tree = project->tree,
                 .right = project->right,
                 .tree_width = project->tree_width};
    s.tabs = calloc(tabs->count ? tabs->count : 1, sizeof *s.tabs);
    if (!s.tabs) return 0;
    size_t n = strlen(tabs->root);
    int ok = 1;
    for (size_t i = 0; i < tabs->count; i++) {
        Buffer *b = tabs->items[i];
        const char *path = b->file.path;
        if (!path || !b->file.exists || !note_markdown(path) || !note_plain_file(tabs->root, path))
            continue;
        const char *relative = path + n;
        if (*relative == '/') relative++;
        char *name = note_join("", 0, relative);
        if (!name) {
            ok = 0;
            break;
        }
        if (tabs->active == b) s.current = s.count;
        s.tabs[s.count++] = (SessionTab){name, b->doc.anchor, b->doc.caret, b->first, b->mode};
    }
    if (ok) ok = session_save(project->file, tabs->root, &s);
    session_free(&s);
    return ok;
}

int project_restore(Project *project, Tabs *tabs)
{
    free(project->file);
    *project = (Project){.width = 88, .transient = project->transient};
    term_preferences_load(project);
    if (project->transient || !tabs->root) return 0;
    char *dir = tui_config_directory();
    if (!dir) return -1;
    project->file = session_file(dir, tabs->root);
    free(dir);
    if (!project->file) return -1;
    Session s = {0};
    if (!session_load(project->file, tabs->root, &s)) {
        if (!note_exists(project->file)) return 0;
        /* Do not overwrite a corrupt or incompatible file on exit. */
        free(project->file);
        project->file = NULL;
        return -1;
    }
    project->width = s.width;
    project->numbers = s.numbers;
    project->full_line = s.full_line;
    project->tree = s.tree;
    project->right = s.right;
    project->tree_width = s.tree_width;
    Buffer *current = NULL;
    for (size_t i = 0; i < s.count; i++) {
        SessionTab *item = &s.tabs[i];
        char *path = note_join(tabs->root, strlen(tabs->root), item->path);
        if (!path || !note_plain_file(tabs->root, path)) {
            free(path);
            continue;
        }
        Buffer *b = tabs_find(tabs, path);
        if (!b && tabs_restore(tabs, path, item->mode)) {
            b = tabs->active;
            b->first = item->first;
            edit_move(&b->doc, item->anchor, 0);
            edit_move(&b->doc, item->caret, 1);
        }
        if (b && (!current || i == s.current)) current = b;
        free(path);
    }
    if (current) tabs_visit(tabs, current);
    session_free(&s);
    return current != NULL;
}
