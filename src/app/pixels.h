#pragma once
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_GIF
#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

static unsigned char *picture_decode(const unsigned char *data, int n, int *width, int *height)
{
    int w, h, channels;
    if (stbi_info_from_memory(data, n, &w, &h, &channels) && w > 0 && h > 0 && w <= 8192 &&
        h <= 8192 && w * h <= 16777216)
        return stbi_load_from_memory(data, n, width, height, &channels, 4);
    return NULL;
}
