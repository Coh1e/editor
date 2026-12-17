#pragma once
#include <stdbool.h>

/* Returns straight-alpha RGBA8 pixels owned by the caller (free). */
void *formula_pixels(const char *latex, bool display, int *width, int *height);
