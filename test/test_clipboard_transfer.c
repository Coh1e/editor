/* Exercise the terminal's actual copy/paste paths with real Win32 windows
   and movable memory, replacing only the shared clipboard in this process. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(x)                                                                                 \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                        \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

static enum { OK, BUSY, NO_EMPTY, NO_WRITE, NO_TEXT } fault;
static HGLOBAL data;
static HWND owner;
static int opened, cleared, transfers, released, closes;

static BOOL WINAPI clip_open(HWND window)
{
    REQUIRE(!opened);
    if (window) {
        REQUIRE(IsWindow(window) && GetWindowThreadProcessId(window, NULL) == GetCurrentThreadId());
        owner = window;
    }
    if (fault == BUSY) return FALSE;
    opened = 1;
    cleared = 0;
    return TRUE;
}

static BOOL WINAPI clip_empty(void)
{
    REQUIRE(opened && IsWindow(owner));
    if (fault == NO_EMPTY) return FALSE;
    if (data) REQUIRE(!GlobalFree(data));
    data = NULL;
    cleared = 1;
    return TRUE;
}

static HANDLE WINAPI clip_set(UINT format, HANDLE block)
{
    REQUIRE(opened && cleared && IsWindow(owner) && format == CF_UNICODETEXT && block);
    REQUIRE(!(GlobalFlags(block) & GMEM_LOCKCOUNT));
    if (fault == NO_WRITE) return NULL;
    transfers++;
    return data = block;
}

static HANDLE WINAPI clip_get(UINT format)
{
    REQUIRE(opened && format == CF_UNICODETEXT);
    return fault == NO_TEXT ? NULL : data;
}

static BOOL WINAPI clip_close(void)
{
    REQUIRE(opened);
    opened = 0;
    closes++;
    return TRUE;
}

static HGLOBAL release_block(HGLOBAL block)
{
    REQUIRE(block && block != data && !GlobalFree(block));
    released++;
    return NULL;
}

static FARPROC clip_proc(HMODULE lib, const char *name)
{
    if (!strcmp(name, "CreateWindowExW") || !strcmp(name, "DestroyWindow"))
        return GetProcAddress(lib, name);
    if (!strcmp(name, "OpenClipboard")) return (FARPROC)clip_open;
    if (!strcmp(name, "EmptyClipboard")) return (FARPROC)clip_empty;
    if (!strcmp(name, "SetClipboardData")) return (FARPROC)clip_set;
    if (!strcmp(name, "GetClipboardData")) return (FARPROC)clip_get;
    if (!strcmp(name, "CloseClipboard")) return (FARPROC)clip_close;
    return NULL;
}

#define GetProcAddress clip_proc
#define GlobalFree release_block
#include "../src/tui/terminal.c"
#undef GlobalFree
#undef GetProcAddress

int main(void)
{
    const char *src = "中文\n[😀](file.md)";
    REQUIRE(term_copy(src, strlen(src)));
    REQUIRE(data && transfers == 1 && !released && !opened && closes == 1 && !IsWindow(owner));
    HGLOBAL first = data;
    fault = BUSY;
    REQUIRE(!term_copy("x", 1) && !term_paste());
    REQUIRE(data == first && !opened && closes == 1 && released == 1 && !IsWindow(owner));
    fault = NO_EMPTY;
    REQUIRE(!term_copy("x", 1));
    REQUIRE(data == first && !opened && closes == 2 && released == 2 && !IsWindow(owner));
    fault = NO_TEXT;
    REQUIRE(!term_paste() && !opened && closes == 3);
    fault = OK;
    char *text = term_paste();
    REQUIRE(text && !strcmp(text, "中文\r\n[😀](file.md)") && !opened && closes == 4);
    free(text);
    REQUIRE(!(GlobalFlags(first) & GMEM_LOCKCOUNT));
    fault = NO_WRITE;
    REQUIRE(!term_copy("x", 1));
    REQUIRE(!data && !opened && closes == 5 && released == 3 && transfers == 1 && !IsWindow(owner));
    fault = OK;
    REQUIRE(term_copy("retry", 5) && transfers == 2 && !opened && closes == 6 && !IsWindow(owner));
    text = term_paste();
    REQUIRE(text && !strcmp(text, "retry") && !opened && closes == 7);
    free(text);
    REQUIRE(!GlobalFree(data));
    return 0;
}
