#pragma once
#include <stdio.h>
#include "palettes.h"

int export_html(const char *src, size_t len, FILE *out, const Palette *theme, int text_render);
