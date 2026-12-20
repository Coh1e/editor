#include "notes.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <fcntl.h>
#include <io.h>

char *note_utf8(const wchar_t *path)
{
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path, -1, NULL, 0, NULL, NULL);
    if (!n) return NULL;
    char *out = malloc((size_t)n);
    if (out && !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path, -1, out, n, NULL, NULL)) {
        free(out);
        return NULL;
    }
    return out;
}

static wchar_t *wide(const char *path)
{
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (!n) return NULL;
    wchar_t *out = calloc((size_t)n, sizeof(*out));
    if (out && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, n)) {
        free(out);
        return NULL;
    }
    return out;
}

int note_launch(const char *target)
{
    wchar_t *path = wide(target);
    if (!path) return 0;
    SHELLEXECUTEINFOW info = {0};
    info.cbSize = sizeof info;
    info.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
    info.lpVerb = L"open";
    info.lpFile = path;
    info.nShow = SW_SHOWNORMAL;
    HMODULE shell = LoadLibraryExW(L"shell32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    FARPROC address = shell ? GetProcAddress(shell, "ShellExecuteExW") : NULL;
    BOOL(WINAPI * open_target)(SHELLEXECUTEINFOW *);
    _Static_assert(sizeof address == sizeof open_target, "Windows function pointer size");
    memcpy(&open_target, &address, sizeof address);
    int ok = open_target && open_target(&info);
    if (shell) FreeLibrary(shell);
    free(path);
    return ok;
}

static wchar_t *absolute(const char *name)
{
    wchar_t *p = wide(name);
    if (!p) return NULL;
    DWORD size = GetFullPathNameW(p, 0, NULL, NULL);
    wchar_t *result = size ? calloc(size, sizeof(*result)) : NULL;
    DWORD n = result ? GetFullPathNameW(p, size, result, NULL) : 0;
    free(p);
    if (!n || n >= size) {
        free(result);
        return NULL;
    }
    return result;
}

char *note_absolute(const char *path)
{
    wchar_t *p = absolute(path);
    if (!p) return NULL;
    char *result = note_utf8(p);
    free(p);
    if (result)
        for (char *s = result; *s; s++)
            if (*s == '\\') *s = '/';
    return result;
}

int note_directory(const char *path)
{
    wchar_t *p = wide(path);
    DWORD attr = p ? GetFileAttributesW(p) : INVALID_FILE_ATTRIBUTES;
    free(p);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
}

int note_same(const char *a, const char *b)
{
    if (!strcmp(a, b)) return 1;
    wchar_t *left = absolute(a), *right = absolute(b);
    int same = left && right && CompareStringOrdinal(left, -1, right, -1, TRUE) == CSTR_EQUAL;
    free(left);
    free(right);
    return same;
}

FILE *note_open(const char *path)
{
    wchar_t *p = wide(path);
    if (!p) return NULL;
    /* A reader must not prevent another editor from replacing this path. */
    HANDLE file =
        CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    free(p);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    int fd = _open_osfhandle((intptr_t)file, _O_RDONLY | _O_BINARY);
    if (fd < 0) {
        CloseHandle(file);
        return NULL;
    }
    FILE *stream = _fdopen(fd, "rb");
    if (!stream) _close(fd);
    return stream;
}

FILE *note_create(const char *path)
{
    wchar_t *p = wide(path);
    FILE *f = p ? _wfopen(p, L"wbx") : NULL;
    free(p);
    return f;
}

int note_exists(const char *path)
{
    wchar_t *p = wide(path);
    DWORD attr = p ? GetFileAttributesW(p) : INVALID_FILE_ATTRIBUTES;
    free(p);
    return attr != INVALID_FILE_ATTRIBUTES;
}
#else
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef __EMSCRIPTEN__
#include <fcntl.h>
#include <sys/wait.h>

int note_launch(const char *target)
{
#ifdef __APPLE__
    const char *program = "/usr/bin/open";
#else
    const char *program = "/usr/bin/xdg-open";
#endif
    /* xdg-open may live as long as its viewer. Reap the intermediate child
       and use a close-on-exec pipe to report launch errors without waiting
       for the viewer to close. Neither the target nor its name is shell text. */
    int fd[2];
    if (pipe(fd)) return 0;
    if (fcntl(fd[1], F_SETFD, FD_CLOEXEC) < 0) {
        close(fd[0]);
        close(fd[1]);
        return 0;
    }
    pid_t child = fork();
    if (!child) {
        close(fd[0]);
        pid_t viewer = fork();
        if (viewer > 0) _exit(0);
        if (!viewer) {
            int nullfd = open("/dev/null", O_RDWR);
            if (nullfd >= 0 && dup2(nullfd, 0) >= 0 && dup2(nullfd, 1) >= 0 &&
                dup2(nullfd, 2) >= 0) {
                if (nullfd > 2) close(nullfd);
                char *args[] = {(char *)program, (char *)target, NULL};
                execv(program, args);
            }
        }
        ssize_t sent;
        do sent = write(fd[1], "!", 1);
        while (sent < 0 && errno == EINTR);
        _exit(1);
    }
    close(fd[1]);
    int status = 0;
    pid_t result = -1;
    if (child > 0) {
        do result = waitpid(child, &status, 0);
        while (result < 0 && errno == EINTR);
    }
    char error;
    ssize_t n;
    do n = read(fd[0], &error, 1);
    while (n < 0 && errno == EINTR);
    close(fd[0]);
    return result > 0 && WIFEXITED(status) && !WEXITSTATUS(status) && !n;
}
#endif

int note_directory(const char *path)
{
    struct stat st;
    return !stat(path, &st) && S_ISDIR(st.st_mode);
}

char *note_absolute(const char *path)
{
    char *result = realpath(path, NULL);
    if (result) return result;
    if (*path == '/') return note_utf8(path);
    char *cwd = getcwd(NULL, 0);
    if (!cwd) return NULL;
    result = note_join(cwd, strlen(cwd), path);
    free(cwd);
    return result;
}

static int parent_stamp(const char *path, const char *name, struct stat *st)
{
    if (path == name) return stat(".", st) == 0;
    size_t len = (size_t)(name - path);
    char *dir = malloc(len + 1);
    if (!dir) return 0;
    memcpy(dir, path, len);
    dir[len] = 0;
    int ok = stat(dir, st) == 0 && S_ISDIR(st->st_mode);
    free(dir);
    return ok;
}

int note_same(const char *a, const char *b)
{
    if (!strcmp(a, b)) return 1;
    struct stat left, right;
    if (stat(a, &left) == 0) {
        if (stat(b, &right)) return 0;
    } else {
        /* Unsaved drafts have no inode yet. Match the exact leaf name
           and the directory identity, including relative or aliased parents. */
        if (errno != ENOENT) return 0;
        const char *x = strrchr(a, '/'), *y = strrchr(b, '/');
        x = x ? x + 1 : a;
        y = y ? y + 1 : b;
        if (!*x || strcmp(x, y) || !stat(b, &right) || errno != ENOENT ||
            !parent_stamp(a, x, &left) || !parent_stamp(b, y, &right))
            return 0;
    }
    return left.st_dev == right.st_dev && left.st_ino == right.st_ino;
}

char *note_utf8(const char *path)
{
    return note_join("", 0, path);
}

FILE *note_open(const char *path)
{
    return fopen(path, "rb");
}

FILE *note_create(const char *path)
{
    return fopen(path, "wbx");
}

int note_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}
#endif

int note_make_directory(const char *path)
{
    if (note_directory(path)) return 1;
#ifdef _WIN32
    wchar_t *p = wide(path);
    int ok = p && CreateDirectoryW(p, NULL);
    free(p);
#else
    int ok = !mkdir(path, 0700);
#endif
    return ok || note_directory(path);
}

/* Session entries are relative to a trusted root. Do not automatically
   follow symlinks, junctions or special files introduced between launches. */
int note_plain_file(const char *root, const char *path)
{
    size_t n = strlen(root);
    if (!n || strncmp(root, path, n) || (root[n - 1] != '/' && path[n] != '/')) return 0;
    char *copy = note_join("", 0, path);
    if (!copy) return 0;
    char *part = copy + n + (root[n - 1] != '/');
    int ok = 0;
    while (*part) {
        char *slash = strchr(part, '/');
        if (slash) *slash = 0;
        if (!*part || !strcmp(part, ".") || !strcmp(part, "..") || strpbrk(part, ":\\")) break;
#ifdef _WIN32
        wchar_t *p = wide(copy);
        DWORD attr = p ? GetFileAttributesW(p) : INVALID_FILE_ATTRIBUTES;
        free(p);
        if (attr == INVALID_FILE_ATTRIBUTES ||
            (attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)) ||
            !!(attr & FILE_ATTRIBUTE_DIRECTORY) != !!slash)
            break;
#else
        struct stat st;
        if (lstat(copy, &st) || (slash ? !S_ISDIR(st.st_mode) : !S_ISREG(st.st_mode))) break;
#endif
        if (!slash) {
            ok = 1;
            break;
        }
        *slash = '/';
        part = slash + 1;
    }
    free(copy);
    return ok;
}

static int stamp_for(const char *path, FILE *stream, NoteStamp *stamp)
{
#ifdef _WIN32
    HANDLE file;
    if (stream) {
        file = (HANDLE)_get_osfhandle(_fileno(stream));
    } else {
        wchar_t *name = wide(path);
        if (!name) return 0;
        file = CreateFileW(name, FILE_READ_ATTRIBUTES,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, 0, NULL);
        free(name);
    }
    if (file == INVALID_HANDLE_VALUE) return 0;
    BY_HANDLE_FILE_INFORMATION info;
    FILE_BASIC_INFO basic;
    int ok = GetFileInformationByHandle(file, &info) &&
             GetFileInformationByHandleEx(file, FileBasicInfo, &basic, sizeof basic);
    if (!stream) CloseHandle(file);
    if (!ok || !basic.ChangeTime.QuadPart) return 0;
    *stamp = (NoteStamp){info.dwVolumeSerialNumber,
                         ((uint64_t)info.nFileIndexHigh << 32) | info.nFileIndexLow,
                         ((uint64_t)info.nFileSizeHigh << 32) | info.nFileSizeLow,
                         (uint64_t)basic.LastWriteTime.QuadPart,
                         (uint64_t)basic.ChangeTime.QuadPart,
                         0,
                         0};
    return 1;
#elif defined(__EMSCRIPTEN__)
    /* Virtual files can be replaced several times in one clock tick. */
    (void)stream;
    (void)path;
    (void)stamp;
    return 0;
#else
    struct stat st;
    if ((stream ? fstat(fileno(stream), &st) : stat(path, &st)) || !S_ISREG(st.st_mode)) return 0;
#ifdef __APPLE__
    struct timespec modified = st.st_mtimespec, changed = st.st_ctimespec;
#else
    struct timespec modified = st.st_mtim, changed = st.st_ctim;
#endif
    *stamp = (NoteStamp){st.st_dev,      st.st_ino,        st.st_size,     modified.tv_sec,
                         changed.tv_sec, modified.tv_nsec, changed.tv_nsec};
    return 1;
#endif
}

int note_stamp(const char *path, NoteStamp *stamp)
{
    return stamp_for(path, NULL, stamp);
}

int note_stream_stamp(FILE *stream, NoteStamp *stamp)
{
    return stream && stamp_for(NULL, stream, stamp);
}

int note_compare_name(const char *a, const char *b)
{
#ifdef _WIN32
    if (!strcmp(a, b)) return 0;
    wchar_t *left = wide(a), *right = wide(b);
    int order = left && right ? CompareStringOrdinal(left, -1, right, -1, TRUE) : 0;
    free(left);
    free(right);
    if (order) return order - CSTR_EQUAL;
#endif
    return strcmp(a, b);
}

char *note_join(const char *base, size_t len, const char *name)
{
    size_t n = strlen(name);
    if (n > SIZE_MAX - len - 2) return NULL;
    char *out = malloc(len + n + 2);
    if (!out) return NULL;
    memcpy(out, base, len);
    if (len && base[len - 1] != '/') out[len++] = '/';
    memcpy(out + len, name, n + 1);
    return out;
}

int note_markdown(const char *name)
{
    const char *ext = strrchr(name, '.');
    if (!ext) return 0;
    char lower[10];
    size_t i = 0;
    for (; ext[i]; i++) {
        if (i + 1 == sizeof(lower)) return 0;
        lower[i] = ext[i] >= 'A' && ext[i] <= 'Z' ? ext[i] + 32 : ext[i];
    }
    lower[i] = 0;
    return !strcmp(lower, ".md") || !strcmp(lower, ".markdown") || !strcmp(lower, ".mdown");
}

static int scan(const char *root, int (*visit)(const char *, void *),
                int (*skip_path)(const char *, void *), int (*directory)(const char *, void *),
                void (*enter)(const char *, void *), void *context)
{
    int rc = 0;
#ifdef _WIN32
    char *pattern = note_join(root, strlen(root), "*");
    wchar_t *p = pattern ? wide(pattern) : NULL;
    free(pattern);
    if (!p) return -1;
    WIN32_FIND_DATAW entry;
    HANDLE dir = FindFirstFileW(p, &entry);
    DWORD error = GetLastError();
    free(p);
    if (dir == INVALID_HANDLE_VALUE) return error == ERROR_FILE_NOT_FOUND ? 0 : -1;
    do {
        if (entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        char *name = note_utf8(entry.cFileName);
        if (!name) {
            rc = -1;
            break;
        }
        int folder = !!(entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
#else
    DIR *dir = opendir(root);
    if (!dir) return -1;
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(dir);
        if (!entry) {
            if (errno) rc = -1;
            break;
        }
        char *name = entry->d_name;
#endif
        int skip = !strcmp(name, ".") || !strcmp(name, "..") || !strcmp(name, ".git");
        char *path = skip ? NULL : note_join(root, strlen(root), name);
#ifdef _WIN32
        free(name);
#endif
        if (skip) continue;
        if (!path) {
            rc = -1;
            break;
        }
#ifndef _WIN32
        int folder = 0;
        /* A regular entry needs no second metadata lookup. Recheck all
           directory candidates without following links before recursion,
           including filesystems that don't report entry types. */
#if defined(DT_REG) && (defined(__linux__) || defined(__APPLE__))
        if (entry->d_type != DT_REG)
#endif
        {
            struct stat st;
            if (lstat(path, &st)) {
                free(path);
                rc = -1;
                break;
            }
            folder = S_ISDIR(st.st_mode);
            if (!folder && !S_ISREG(st.st_mode)) {
                free(path);
                continue;
            }
        }
#endif
        int decision = skip_path ? skip_path(path, context) : 0;
        if (decision) {
            free(path);
            if (decision < 0) {
                rc = -1;
                break;
            }
            continue;
        }
        if (folder) {
            if (enter) enter(path, context);
            rc = directory ? directory(path, context)
                           : scan(path, visit, skip_path, NULL, enter, context);
        } else if (note_markdown(path))
            rc = visit(path, context);
        free(path);
        if (rc) break;
#ifdef _WIN32
    } while (FindNextFileW(dir, &entry));
    if (!rc && GetLastError() != ERROR_NO_MORE_FILES) rc = -1;
    FindClose(dir);
#else
    }
    closedir(dir);
#endif
    return rc;
}

int note_scan_filtered(const char *root, int (*visit)(const char *, void *),
                       int (*skip_path)(const char *, void *), void *context)
{
    return scan(root, visit, skip_path, NULL, NULL, context);
}

int note_scan_observed(const char *root, int (*visit)(const char *, void *),
                       int (*skip_path)(const char *, void *), void (*enter)(const char *, void *),
                       void *context)
{
    return scan(root, visit, skip_path, NULL, enter, context);
}

int note_list(const char *root, int (*file)(const char *, void *),
              int (*directory)(const char *, void *), void *context)
{
    return scan(root, file, NULL, directory, NULL, context);
}

static size_t parent_length(const char *path, size_t n)
{
    while (n && path[n - 1] != '/') n--;
    if (n <= 1 || (n == 3 && path[1] == ':')) return n;
    return n - 1;
}

char *note_root(const char *file)
{
    if (!file) return note_absolute(".");
    char *path = note_absolute(file);
    if (!path) return NULL;
    size_t len = parent_length(path, strlen(path));
    path[len] = 0;
    for (size_t n = len; n;) {
        char *a = note_join(path, n, ".obsidian"), *b = note_join(path, n, ".xie");
        int found = (a && note_directory(a)) || (b && note_directory(b));
        free(a);
        free(b);
        if (found) {
            path[n] = 0;
            break;
        }
        size_t up = parent_length(path, n);
        if (up >= n) break;
        n = up;
    }
    return path;
}

int note_scan(const char *root, int (*visit)(const char *, void *), void *context)
{
    return note_scan_filtered(root, visit, NULL, context);
}
