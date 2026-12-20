#pragma once
#include "tabs.h"

typedef struct {
    char *file;
    int theme, math_mode, compact;
    int source_first, mermaid_height, math_height, mermaid_mode, mermaid_layout;
    int width, numbers, transient, tree, right, tree_width, full_line;
} Project;

/* Existing buffers always win over restored positions and content.
   Returns 1 with restored tabs, 0 if absent, -1 for unavailable state. */
int project_restore(Project *project, Tabs *tabs);
int project_save(const Project *project, const Tabs *tabs);
void project_free(Project *project);
