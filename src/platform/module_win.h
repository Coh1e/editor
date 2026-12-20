#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>

typedef struct {
    INIT_ONCE once;
    const wchar_t *name;
    const char *entry;
    const void *api;
} AppModule;

static BOOL CALLBACK load_module(PINIT_ONCE once, PVOID arg, PVOID *context)
{
    (void)once;
    (void)context;
    AppModule *m = arg;
    /* Never look in PATH or the current note directory. Workers retain
       callbacks and language pointers for the life of the process. */
    HMODULE module = LoadLibraryExW(
        m->name, NULL, LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (module) {
        FARPROC proc = GetProcAddress(module, m->entry);
        if (proc) {
            const void *(*get)(void);
            _Static_assert(sizeof get == sizeof proc, "Windows function pointer size");
            memcpy(&get, &proc, sizeof get);
            m->api = get();
        }
        if (!m->api) FreeLibrary(module);
    }
    return TRUE;
}

static const void *module_api(AppModule *m)
{
    return InitOnceExecuteOnce(&m->once, load_module, m, NULL) ? m->api : NULL;
}
