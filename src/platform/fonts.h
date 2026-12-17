#pragma once
#include <stdlib.h>

/* The editor and terminal rasterizer need the same CJK coverage. Callers
 * handle an explicit XIE_FONT before trying these system files. */
typedef struct {
    const char *paths[4];
} SystemFonts;

static inline SystemFonts system_fonts(void)
{
#ifdef _WIN32
    return (SystemFonts){{"C:/Windows/Fonts/msyh.ttc", "C:/Windows/Fonts/segoeui.ttf"}};
#elif defined(__APPLE__)
    return (SystemFonts){
        {"/System/Library/Fonts/PingFang.ttc", "/System/Library/Fonts/Helvetica.ttc"}};
#else
    return (SystemFonts){{"/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
                          "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc",
                          getenv("WSL_DISTRO_NAME") ? "/mnt/c/Windows/Fonts/msyh.ttc" : NULL,
                          "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"}};
#endif
}
