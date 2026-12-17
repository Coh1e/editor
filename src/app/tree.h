#pragma once
#ifdef XIE_TUI
#include <stdbool.h>
#include <stddef.h>
#include "platform/repository.h"
typedef struct {
    char *root, **items;
    size_t count, capacity;
    Repository *repository;
} TreeFiles;
#else
#include "catalog.h"
typedef Catalog TreeFiles;
#endif

typedef struct {
    const char *path, *name;
    size_t length, parent, depth;
    bool folder, expanded, visible;
    NoteState state;
} TreeNode;

typedef struct {
    TreeFiles files;
    TreeNode *nodes;
    size_t *rows;
    size_t count, capacity, visible, selected, first, current;
    int width, preferred;
    bool shown, focused, pending_g, ready;
} Tree;

void tree_free(Tree *tree);
#ifndef XIE_TUI
bool tree_scan(Tree *tree, const char *file, const char *root);
#endif
bool tree_build(Tree *tree, const char *file);
void tree_reveal(Tree *tree, const char *file);
void tree_replace(Tree *tree, Tree *update);
void tree_toggle(Tree *tree);
void tree_parent(Tree *tree);
void tree_move(Tree *tree, int delta);
TreeNode *tree_selection(Tree *tree);
