#pragma once
#include <stdlib.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <limits.h>
#include <string.h>
#include <unistd.h>

/* Resolve companions beside the binary, independent of the document's cwd.
   Separate storage keeps the selected font path valid for the SDL session. */
static inline const char *darwin_font(int symbols)
{
    static _Thread_local char paths[2][PATH_MAX];
    char *path = paths[symbols];
    uint32_t size = PATH_MAX;
    if (_NSGetExecutablePath(path, &size)) return NULL;
    char *name = strrchr(path, '/');
    const char *file = symbols ? "xie-fonts/symbols-NotoSansSymbols2-Regular.ttf"
                               : "xie-fonts/NotoSansCJKsc-Regular.otf";
    if (!name) return NULL;
    name++;
    if (strlen(file) >= PATH_MAX - (size_t)(name - path)) return NULL;
    strcpy(name, file);
    return access(path, R_OK) == 0 ? path : NULL;
}

static inline const char *darwin_symbols(void)
{
    const char *font = darwin_font(1);
    return font ? font : "/System/Library/Fonts/Apple Symbols.ttf";
}
#endif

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
    return (SystemFonts){{darwin_font(0), "/System/Library/Fonts/PingFang.ttc",
                          "/System/Library/Fonts/Helvetica.ttc"}};
#else
    return (SystemFonts){{"/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
                          "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc",
                          getenv("WSL_DISTRO_NAME") ? "/mnt/c/Windows/Fonts/msyh.ttc" : NULL,
                          "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"}};
#endif
}
