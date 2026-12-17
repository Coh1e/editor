#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef void (*BrowserReady)(void *context, const char *active, bool ok);
void browser_restore(BrowserReady ready, void *context);
bool browser_import_image(void *owner, const char *source, const char *name);
/* Transfer pending images referenced by another open draft before closing owner. */
void browser_retain_images(void *owner, void *draft, const char *text, size_t len);
/* A null name discards all unpublished images owned by this tab. */
void browser_discard_image(void *owner, const char *name);
typedef enum { STORE_FAILED, STORE_SAVED, STORE_RELOAD, STORE_STALE } BrowserResult;
typedef void (*BrowserDone)(void *, BrowserResult);
/* A successful start delivers exactly one completion. STORE_RELOAD means
   IndexedDB committed but updating the local mirror failed. */
bool browser_store(const char *active, const void *bytes, size_t length, void *context,
                   BrowserDone done);
