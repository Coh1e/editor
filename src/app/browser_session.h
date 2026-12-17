#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    void *owner;
    void (*ready)(void *, bool);
    void (*failed)(void *);
    char *path;
    void *last;
    size_t size;
    bool busy;
} BrowserSession;

void browser_session_restore(BrowserSession *s, const char *directory, const char *root);
void browser_session_save(BrowserSession *s, const char *file);
