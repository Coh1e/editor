#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "tui/terminal.h"
#include "core/edit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d: %s (%lu)\n", __LINE__, #expr, GetLastError());               \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

int main(int argc, char **argv)
{
    const char *source = "\n# 中文\n[😀](hidden)\n尾";
    if (argc == 2 && !strcmp(argv[1], "--memory")) {
        CHECK(!term_clip_encode("\xff", 1));
        char *large = malloc(3 * 65536 + 1);
        CHECK(large);
        for (size_t i = 0; i < 65536; i++) memcpy(large + 3 * i, "中", 3);
        large[3 * 65536] = 0;
        HGLOBAL plain = term_clip_encode(large, 3 * 65536);
        CHECK(plain);
        size_t allocated = GlobalSize(plain);
        fprintf(stderr, "65536 CJK characters: %zu clipboard bytes\n", allocated);
        /* GlobalAlloc may round up. Allow one extra page but not a second copy. */
        CHECK(allocated >= 65537 * sizeof(wchar_t) && allocated < 65537 * sizeof(wchar_t) + 4096);
        char *roundtrip = term_clip_decode(plain);
        CHECK(roundtrip && !strcmp(roundtrip, large));
        free(roundtrip);
        free(large);
        CHECK(!GlobalFree(plain));
        CHECK(!term_clip_encode("a\0b", 3));
        const char *mixed = "\n\n中\r\n😀\n\n";
        HGLOBAL lines = term_clip_encode(mixed, strlen(mixed));
        CHECK(lines);
        char *normalized = term_clip_decode(lines);
        CHECK(normalized && !strcmp(normalized, "\r\n\r\n中\r\n😀\r\n\r\n"));
        free(normalized);
        CHECK(!GlobalFree(lines));
        HGLOBAL block = term_clip_encode(source, strlen(source));
        CHECK(block);
        char *text = term_clip_decode(block);
        CHECK(text && !strcmp(text, "\r\n# 中文\r\n[😀](hidden)\r\n尾"));
        Edit doc = {0};
        CHECK(!edit_init(&doc, "", 0) && !edit_replace(&doc, text, 1));
        CHECK(!strcmp(doc.text.data, source) && !edit_history(&doc, 0) && !doc.text.len);
        edit_free(&doc);
        free(text);
        void *bytes = GlobalLock(block);
        CHECK(bytes);
        memset(bytes, 1, GlobalSize(block));
        GlobalUnlock(block);
        CHECK(!term_clip_decode(block));
        CHECK(!GlobalFree(block));
        return 0;
    }
    /* Never empty the user's clipboard. Each window station has its own. */
    /* A caller-supplied station name requires administrator membership.
       CREATE_ONLY must also apply to the name generated from the logon ID:
       never attach to a pre-existing station, even if it is noninteractive. */
    HWINSTA original = GetProcessWindowStation();
    char previous[256], name[256];
    DWORD needed;
    if (!original ||
        !GetUserObjectInformationA(original, UOI_NAME, previous, sizeof previous, &needed))
        return 77;
    DWORD access = WINSTA_CREATEDESKTOP | WINSTA_READATTRIBUTES | WINSTA_ACCESSCLIPBOARD |
                   WINSTA_ACCESSGLOBALATOMS;
    char requested[80];
    snprintf(requested, sizeof requested, "xie-test-%lu-%llu", GetCurrentProcessId(),
             (unsigned long long)GetTickCount64());
    SetLastError(0);
    HWINSTA station = CreateWindowStationA(requested, CWF_CREATE_ONLY, access, NULL);
    if (!station) {
        DWORD error = GetLastError();
        SetLastError(0);
        station = CreateWindowStationA(NULL, CWF_CREATE_ONLY, access, NULL);
        if (!station) {
            fprintf(stderr, "Private station creation failed: named %lu, automatic %lu\n", error,
                    GetLastError());
            return 77;
        }
    }
    CHECK(GetLastError() != ERROR_ALREADY_EXISTS);
    USEROBJECTFLAGS flags = {0};
    CHECK(GetUserObjectInformationA(station, UOI_NAME, name, sizeof name, &needed));
    CHECK(*name && _stricmp(name, previous) && _stricmp(name, "WinSta0"));
    CHECK(GetUserObjectInformationA(station, UOI_FLAGS, &flags, sizeof flags, &needed));
    CHECK(!(flags.dwFlags & WSF_VISIBLE));
    if (!SetProcessWindowStation(station)) {
        fprintf(stderr, "Private station activation failed: %lu\n", GetLastError());
        return 77;
    }
    HDESK desktop = CreateDesktopA("private", NULL, NULL, 0, GENERIC_ALL, NULL);
    if (!desktop || !SetThreadDesktop(desktop)) {
        fprintf(stderr, "Private desktop unavailable: %lu\n", GetLastError());
        return 77;
    }
    char actual[sizeof name];
    CHECK(GetUserObjectInformationA(GetProcessWindowStation(), UOI_NAME, actual, sizeof actual,
                                    &needed));
    CHECK(!strcmp(actual, name));
    CHECK(term_copy(source, strlen(source)));
    CHECK(!term_copy("\xff", 1));
    char *text = term_paste();
    CHECK(text && !strcmp(text, "\r\n# 中文\r\n[😀](hidden)\r\n尾"));
    Edit doc = {0};
    CHECK(!edit_init(&doc, "", 0) && !edit_replace(&doc, text, 1));
    CHECK(!strcmp(doc.text.data, source));
    CHECK(!edit_history(&doc, 0) && !doc.text.len);
    free(text);
    edit_free(&doc);
    return 0;
}
