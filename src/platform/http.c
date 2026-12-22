#include "http.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>

static int execute(char **args, char *output, size_t size, size_t *binary)
{
    /* CreateProcessW accepts at most 32767 UTF-16 units including the terminator.
     * Every argument is quoted; input quotes and backslashes are rejected below. */
    wchar_t *cmd = calloc(32767, sizeof(*cmd));
    if (!cmd) return -1;
    int used = 0;
    for (size_t i = 0; args[i]; i++) {
        if (used + 4 >= 32767) goto fail;
        cmd[used++] = L'"';
        int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, args[i], -1, cmd + used,
                                    32767 - used - 2);
        if (!n) goto fail;
        used += n - 1;
        cmd[used++] = L'"';
        cmd[used++] = L' ';
    }
    wchar_t path[MAX_PATH];
    UINT len = GetSystemDirectoryW(path, MAX_PATH);
    if (!len || len + 10 > MAX_PATH) goto fail;
    wcscpy(path + len, L"\\curl.exe");
    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
    HANDLE reader, writer;
    if (!CreatePipe(&reader, &writer, &sa, 0)) goto fail;
    SetHandleInformation(reader, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si = {0};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = writer;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION process;
    BOOL ok =
        CreateProcessW(path, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &process);
    CloseHandle(writer);
    free(cmd);
    if (!ok) {
        CloseHandle(reader);
        return -1;
    }
    DWORD n;
    size_t total = 0;
    while (total + 1 < size &&
           ReadFile(reader, output + total, (DWORD)(size - total - 1), &n, NULL) && n)
        total += n;
    output[total] = 0;
    CloseHandle(reader);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code;
    if (binary) {
        if (!GetExitCodeProcess(process.hProcess, &code) || code) total = 0;
        *binary = total;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return total ? 0 : -1;
fail:
    free(cmd);
    return -1;
}
#define DISCARD "NUL"
#elif !defined(__EMSCRIPTEN__)
#include <errno.h>
#include <sys/wait.h>
#include <unistd.h>

static int execute(char **args, char *output, size_t size, size_t *binary)
{
    int fd[2];
    if (pipe(fd)) return -1;
    pid_t pid = fork();
    if (!pid) {
        close(fd[0]);
        if (dup2(fd[1], STDOUT_FILENO) < 0) _exit(127);
        close(fd[1]);
        execvp(args[0], args);
        _exit(127);
    }
    close(fd[1]);
    size_t total = 0;
    while (pid > 0 && total + 1 < size) {
        ssize_t n = read(fd[0], output + total, size - total - 1);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        total += (size_t)n;
    }
    output[total] = 0;
    close(fd[0]);
    if (pid < 0) return -1;
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) return -1;
    if (binary) {
        if (!WIFEXITED(status) || WEXITSTATUS(status)) total = 0;
        *binary = total;
    }
    return total ? 0 : -1;
}
#define DISCARD "/dev/null"
#endif

#ifndef __EMSCRIPTEN__
int http_latest_release(char tag[64])
{
    /* Only request headers. Accept a tag redirect in our own repository. */
    char *args[] = {"curl",
                    "-q",
                    "--silent",
                    "--fail",
                    "--head",
                    "--output",
                    DISCARD,
                    "--proto",
                    "=https",
                    "--max-time",
                    "5",
                    "--write-out",
                    "%{redirect_url}",
                    "--url",
                    "https://github.com/Coh1e/www-editor/releases/latest",
                    NULL};
    const char prefix[] = "https://github.com/Coh1e/www-editor/releases/tag/";
    char result[256];
    size_t n = 0;
    if (execute(args, result, sizeof result, &n) || n != strlen(result) ||
        strncmp(result, prefix, sizeof prefix - 1) || n >= sizeof prefix - 1 + 64)
        return 0;
    strcpy(tag, result + sizeof prefix - 1);
    return 1;
}

unsigned char *http_image(const char *url, size_t *length)
{
    *length = 0;
    if (!url || strlen(url) > 4096 || strpbrk(url, "\"\\\r\n\t ") ||
        (strncmp(url, "https://", 8) && strncmp(url, "http://", 7)))
        return NULL;
    char limit[24];
    snprintf(limit, sizeof limit, "%d", HTTP_IMAGE_LIMIT);
    char *args[] = {"curl",
                    "-q",
                    "--silent",
                    "--globoff",
                    "--fail",
                    "--location",
                    "--max-redirs",
                    "3",
                    "--proto",
                    "=http,https",
                    "--proto-redir",
                    "=http,https",
                    "--disallow-username-in-url",
                    "--max-time",
                    "10",
                    "--max-filesize",
                    limit,
                    "--write-out",
                    "%{response_code}",
                    "--url",
                    (char *)url,
                    NULL};
    /* Allow three status digits, one overflow byte and execute's terminator.
       Enforce the bound even when Content-Length is absent. */
    size_t cap = HTTP_IMAGE_LIMIT + 5, n = 0;
    char *bytes = malloc(cap);
    if (!bytes || execute(args, bytes, cap, &n) || n <= 3 || n > HTTP_IMAGE_LIMIT + 3 ||
        memcmp(bytes + n - 3, "200", 3)) {
        free(bytes);
        return NULL;
    }
    *length = n - 3;
    return (unsigned char *)bytes;
}
#endif

int http_heads(HeadRequest *requests, size_t count, unsigned seconds)
{
#ifdef __EMSCRIPTEN__
    (void)requests;
    (void)count;
    (void)seconds;
    return -1;
#else
    if (!count || count > HTTP_BATCH || !seconds) return -1;
    char timeout[16];
    snprintf(timeout, sizeof(timeout), "%u", seconds);
    /* Disable user config, globbing and non-HTTP redirects. Request indices map
     * parallel completions back to the source order, even for repeated URLs. */
    char *args[32 + 4 * HTTP_BATCH] = {"curl",         "-q",
                                       "--silent",     "--globoff",
                                       "--head",       "--location",
                                       "--max-redirs", "5",
                                       "--parallel",   "--parallel-max",
                                       "10",           "--proto",
                                       "=http,https",  "--proto-redir",
                                       "=http,https",  "--disallow-username-in-url",
                                       "--max-time",   timeout,
                                       "--write-out",  "%{urlnum} %{response_code} %{exitcode}\n"};
    size_t argc = 0;
    while (args[argc]) argc++;
    size_t order[HTTP_BATCH], submitted = 0, remaining = 32000;
    for (size_t i = 0; i < count; i++) {
        const char *url = requests[i].url;
        requests[i].status = 0;
        requests[i].error = 3;
        if (strpbrk(url, "\"\\\r\n\t ")) continue;
        /* Leave room for switches and quoting. Split long batches before
         * reaching CreateProcessW's command line limit. */
        size_t length = strlen(url);
        if (length > 32000) continue;
        if (length > remaining) {
            if (http_heads(requests, i, seconds)) return -1;
            return http_heads(requests + i, count - i, seconds);
        }
        remaining -= length;
        order[submitted++] = i;
        args[argc++] = "--output";
        args[argc++] = DISCARD;
        args[argc++] = "--url";
        args[argc++] = (char *)url;
    }
    if (!submitted) return 0;
    /* At most ten lines of three decimal numbers. No response body or header. */
    char output[1024];
    if (execute(args, output, sizeof(output), NULL)) return -1;
    unsigned seen = 0;
    char *p = output;
    for (size_t i = 0; i < submitted; i++) {
        unsigned id, status, error;
        int used;
        if (sscanf(p, "%u %u %u%n", &id, &status, &error, &used) != 3 || id >= submitted ||
            (seen & (1u << id)))
            return -1;
        seen |= 1u << id;
        requests[order[id]].status = status;
        requests[order[id]].error = error;
        p += used;
    }
    return 0;
#endif
}
