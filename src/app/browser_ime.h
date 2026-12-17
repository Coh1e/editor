#pragma once
#include <stdbool.h>

/* Callback text is borrowed. An empty non-commit ends preedit without editing. */
typedef void (*BrowserImeText)(const char *text, bool commit);
bool browser_ime_start(BrowserImeText receive);
void browser_ime_position(int x, int y, int height);
