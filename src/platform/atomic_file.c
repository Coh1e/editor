#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef NTDDI_VERSION
#define NTDDI_VERSION 0x0A000002
#endif
#endif
#include "atomic_file.h"
#include "platform/notes.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef _WIN32
/* Ordinary MoveFileEx can reject an open destination even when the reader
   grants delete sharing. Keep that reader attached to the old file. */
static int replace_open(const wchar_t *from, const wchar_t *to)
{
    DWORD n = GetFullPathNameW(to, 0, NULL, NULL);
    if (!n || n > (MAXDWORD - sizeof(FILE_RENAME_INFO)) / sizeof(wchar_t)) return 0;
    DWORD size = (DWORD)(sizeof(FILE_RENAME_INFO) + n * sizeof(wchar_t));
    FILE_RENAME_INFO *info = calloc(1, size);
    if (!info) return 0;
    DWORD len = GetFullPathNameW(to, n, info->FileName, NULL);
    int ok = 0;
    if (len && len < n) {
        HANDLE file = CreateFileW(from, DELETE | GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) {
            info->Flags = FILE_RENAME_FLAG_REPLACE_IF_EXISTS | FILE_RENAME_FLAG_POSIX_SEMANTICS;
            info->FileNameLength = len * sizeof(wchar_t);
            ok = FlushFileBuffers(file) &&
                 SetFileInformationByHandle(file, FileRenameInfoEx, info, size);
            CloseHandle(file);
        }
    }
    free(info);
    return ok;
}
#endif

int atomic_replace_file(const char *tmp, const char *path, int exists)
{
#ifdef _WIN32
    int a = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, tmp, -1, NULL, 0);
    int b = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    wchar_t *from = calloc((size_t)a, sizeof *from), *to = calloc((size_t)b, sizeof *to);
    int ok =
        from && to && a && b && MultiByteToWideChar(CP_UTF8, 0, tmp, -1, from, a) &&
        MultiByteToWideChar(CP_UTF8, 0, path, -1, to, b) &&
        (MoveFileExW(from, to, MOVEFILE_WRITE_THROUGH | (exists ? MOVEFILE_REPLACE_EXISTING : 0)) ||
         (exists && GetLastError() == ERROR_ACCESS_DENIED && replace_open(from, to)));
    free(from);
    free(to);
    return ok;
#else
    if (!exists) {
        if (link(tmp, path)) return 0;
        unlink(tmp);
        return 1;
    }
    struct stat st;
    if (lstat(path, &st) || !S_ISREG(st.st_mode) || chmod(tmp, st.st_mode & 0777)) return 0;
    return !rename(tmp, path);
#endif
}

void atomic_discard_temp(const char *tmp)
{
#ifdef _WIN32
    int n = MultiByteToWideChar(CP_UTF8, 0, tmp, -1, NULL, 0);
    wchar_t *path = calloc((size_t)n, sizeof *path);
    if (path && n && MultiByteToWideChar(CP_UTF8, 0, tmp, -1, path, n)) DeleteFileW(path);
    free(path);
#else
    unlink(tmp);
#endif
}
