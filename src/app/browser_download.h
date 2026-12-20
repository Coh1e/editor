#pragma once

#include <stdbool.h>
#include <stddef.h>

/* Dispatch a browser download. The browser controls the final path and consent. */
bool browser_download(const char *name, const void *data, size_t size);
