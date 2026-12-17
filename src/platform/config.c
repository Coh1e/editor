#include "config.h"
#include "notes.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif

static char *under(char *base, const char *child)
{
    if (!base) return NULL;
    char *path = note_join(base, strlen(base), child);
    free(base);
    return path;
}

char *tui_math_directory(void)
{
    /* The executable need not be launched from the build directory. */
#ifdef _WIN32
    wchar_t path[32768];
    DWORD n = GetModuleFileNameW(NULL, path, 32768);
    if (!n || n >= 32768) return NULL;
    char *file = note_utf8(path);
#else
    char path[4096];
#ifdef __APPLE__
    uint32_t n = sizeof path;
    if (_NSGetExecutablePath(path, &n)) return NULL;
#else
    ssize_t n = readlink("/proc/self/exe", path, sizeof path);
    if (n < 0 || (size_t)n >= sizeof path) return NULL;
    path[n] = 0;
#endif
    char *file = note_utf8(path);
#endif
    if (!file) return NULL;
    size_t len = strlen(file);
    while (len && file[len - 1] != '/' && file[len - 1] != '\\') len--;
    char *dir = len ? note_join(file, len, "mathfonts") : NULL;
    free(file);
    return dir;
}

static char *location(void)
{
#ifdef _WIN32
    const wchar_t *override = _wgetenv(L"XIE_TUI_CONFIG");
    if (override && *override) return note_utf8(override);
    const wchar_t *app = _wgetenv(L"APPDATA");
    return app && *app ? under(note_utf8(app), "xie/tui") : NULL;
#else
    const char *override = getenv("XIE_TUI_CONFIG");
    if (override && *override) return note_utf8(override);
    const char *config = getenv("XDG_CONFIG_HOME");
    if (config && *config == '/') return under(note_utf8(config), "xie/tui");
    const char *home = getenv("HOME");
    if (!home || *home != '/') return NULL;
#ifdef __APPLE__
    return under(note_utf8(home), "Library/Application Support/xie/tui");
#else
    return under(note_utf8(home), ".config/xie/tui");
#endif
#endif
}

char *tui_config_directory(void)
{
    char *base = location();
    if (!base) return NULL;
    char *path = note_absolute(base);
    free(base);
    if (!path) return NULL;
    for (char *p = path + 1; *p; p++) {
        if (*p != '/' || p[-1] == ':' || p[-1] == '/') continue;
        *p = 0;
        int ok = note_make_directory(path);
        *p = '/';
        if (!ok) {
            free(path);
            return NULL;
        }
    }
    if (!note_make_directory(path)) {
        free(path);
        return NULL;
    }
    return path;
}
