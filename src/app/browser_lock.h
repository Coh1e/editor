#pragma once
#include <stdbool.h>

/* One live request per slot. A second client exists only in the browser probe. */
typedef struct {
    void *context;
    void (*start)(void *);
    void (*fail)(void *);
    unsigned gate;
} BrowserLock;

bool browser_lock(BrowserLock *lock, const char *name);
void browser_unlock(BrowserLock *lock);
