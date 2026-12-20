#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include "tui_timing.h"
#include <stdlib.h>
#include "app/session.h"
#include "platform/notes.h"
#include "platform/atomic_file.h"
#include <stdio.h>
#include <time.h>
#include <string.h>

static HANDLE send_pipe, receive_pipe;
static char frame[65536];
static int measuring;

static int send_keys(const char *keys)
{
    DWORD written;
    DWORD n = (DWORD)strlen(keys);
    return WriteFile(send_pipe, keys, n, &written, NULL) && written == n;
}

static int until_either(const char *needle, const char *alternate)
{
    ULONGLONG end = GetTickCount64() + 4000;
    DWORD used = 0;
    frame[0] = 0;
    while (GetTickCount64() < end && used + 1 < sizeof frame) {
        DWORD pending, count;
        if (!PeekNamedPipe(receive_pipe, NULL, 0, NULL, &pending, NULL)) break;
        if (!pending) {
            if (measuring)
                SwitchToThread();
            else
                Sleep(5);
            continue;
        }
        if (!ReadFile(receive_pipe, frame + used, (DWORD)sizeof frame - used - 1, &count, NULL))
            break;
        used += count;
        frame[used] = 0;
        if (strstr(frame, needle) || (alternate && strstr(frame, alternate))) return 1;
    }
    fprintf(stderr, "missing %s in %lu bytes: ", needle, (unsigned long)used);
    for (DWORD i = 0; i < used && i < 800; i++)
        fputc((unsigned char)frame[i] < 32 ? '.' : frame[i], stderr);
    return 0;
}

#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            fprintf(stderr, "\nline %d: %s (%lu)\n", __LINE__, #x, GetLastError());                \
            goto done;                                                                             \
        }                                                                                          \
    } while (0)

static int until(const char *needle)
{
    return until_either(needle, NULL);
}

/* ConPTY can split the last frame across reads. Allow it to settle. */
static int quiet(void)
{
    ULONGLONG start = GetTickCount64(), last = start;
    while (GetTickCount64() - start < 2000) {
        DWORD pending, count;
        if (!PeekNamedPipe(receive_pipe, NULL, 0, NULL, &pending, NULL)) return 0;
        if (pending) {
            if (!ReadFile(receive_pipe, frame, sizeof frame, &count, NULL) || !count) return 0;
            last = GetTickCount64();
        } else if (GetTickCount64() - last >= 200)
            return 1;
        else
            Sleep(5);
    }
    return 0;
}

static const char stream[] = "\xef\xbb\xbf# piped-中文\r\nline-two\r\n";

/* Run inside ConPTY so the editor inherits a console as well as a stdin pipe. */
static int feed(const char *app)
{
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE rd, wr;
    DWORD n;
    if (!CreatePipe(&rd, &wr, &sa, 0) || !WriteFile(wr, stream, sizeof stream - 1, &n, NULL) ||
        n != sizeof stream - 1)
        return 1;
    CloseHandle(wr);
    HANDLE screen = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    if (screen == INVALID_HANDLE_VALUE) return 1;
    STARTUPINFOA si = {0};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = rd;
    si.hStdOutput = si.hStdError = screen;
    PROCESS_INFORMATION pi = {0};
    char command[4096];
    if (snprintf(command, sizeof command, "\"%s\" --source -", app) >= (int)sizeof command)
        return 1;
    BOOL ok = CreateProcessA(app, command, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi);
    CloseHandle(rd);
    CloseHandle(screen);
    if (!ok) return 1;
    DWORD code = 1;
    if (WaitForSingleObject(pi.hProcess, 12000) == WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess, &code);
    else
        TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
}

static int compare_ms(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static int cpu_time(HANDLE process, ULONGLONG *ticks)
{
    FILETIME created, exited, kernel, user;
    if (!GetProcessTimes(process, &created, &exited, &kernel, &user)) return 0;
    *ticks = (((ULONGLONG)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime) +
             (((ULONGLONG)user.dwHighDateTime << 32) | user.dwLowDateTime);
    return 1;
}

static int latency_run(HANDLE child, const char *path, int mb, LARGE_INTEGER launch,
                       LARGE_INTEGER created, int busy, int nav, int queued)
{
    enum { SAMPLES = TIMING_SAMPLES };
    TimingReport report;
    ULONGLONG begin_cpu, end_cpu;
    LARGE_INTEGER hz, ready, first_seen = {0}, sent[SAMPLES], seen[SAMPLES];
    double submit[SAMPLES], roundtrip[SAMPLES], dispatch[SAMPLES];
    DWORD code;
    PROCESS_MEMORY_COUNTERS_EX mem = {0};
    FILE *input = NULL;
    CHECK(QueryPerformanceFrequency(&hz));
    measuring = 1;
    /* In queued mode send immediately. ConPTY can coalesce the first frame
       with the edited frame, so only wait for the actual changed text. */
    if (!queued) CHECK(until("[1/1] Hybrid"));
    CHECK(QueryPerformanceCounter(&ready));
    /* Validate editability immediately, before the idle sample. */
    if (nav) {
        CHECK(send_keys("\033[19~") && until("SecondBody"));
        CHECK(send_keys("\033[19~") && until("FirstBody"));
    } else {
        CHECK(send_keys("Z") && until("Zorigin") && QueryPerformanceCounter(&first_seen));
        CHECK(send_keys("\177") && until("origin"));
    }
    CHECK(quiet());
    CHECK(cpu_time(child, &begin_cpu));
    Sleep(1000);
    CHECK(cpu_time(child, &end_cpu));
    CHECK(GetProcessMemoryInfo(child, (PROCESS_MEMORY_COUNTERS *)&mem, sizeof mem));
    for (int i = 0; i < SAMPLES; i++) {
        CHECK(QueryPerformanceCounter(&sent[i]));
        if (nav) {
            CHECK(send_keys(i < SAMPLES / 2 ? "\033[21~" : "\033[19~"));
            CHECK(until(i % 2 ? "FirstBody" : "SecondBody"));
        } else {
            CHECK(send_keys(i % 2 ? "\177" : "Q"));
            CHECK(until(i % 2 ? "origin" : "Qorigin"));
        }
        CHECK(QueryPerformanceCounter(&seen[i]));
    }
    CHECK(send_keys("\021"));
    if (!nav) CHECK(until("Unsaved") && send_keys("d"));
    CHECK(WaitForSingleObject(child, 4000) == WAIT_OBJECT_0 && GetExitCodeProcess(child, &code) &&
          !code);
    input = fopen(path, "rb");
    CHECK(input && fread(&report, sizeof report, 1, input) == 1 && fgetc(input) == EOF &&
          !ferror(input));
    CHECK(report.count == SAMPLES + TIMING_WARMUP && report.entry > launch.QuadPart);
    /* Parent and child run concurrently. The child may enter wmain before
       the parent records its return from CreateProcess. */
    CHECK(created.QuadPart >= launch.QuadPart && ready.QuadPart >= created.QuadPart);
    CHECK(report.loaded >= report.entry && report.terminal >= report.loaded);
    CHECK(report.first_frame >= report.terminal && report.events[0].decoded >= ready.QuadPart);
    CHECK(report.events[0].decoded >= report.first_frame);
    CHECK(report.events[0].submitted >= report.events[0].decoded &&
          report.events[1].submitted <= sent[0].QuadPart);
    if (busy)
        CHECK(report.scans && report.index_start <= sent[0].QuadPart &&
              report.index_end >= seen[SAMPLES - 1].QuadPart);
    else
        CHECK(!report.scans);
    double tick = 1000.0 / hz.QuadPart;
    for (int i = 0; i < SAMPLES; i++) {
        TimingEvent event = report.events[i + TIMING_WARMUP];
        CHECK(sent[i].QuadPart <= event.decoded && event.decoded <= event.submitted);
        CHECK(seen[i].QuadPart >= event.decoded);
        submit[i] = (event.submitted - sent[i].QuadPart) * tick;
        dispatch[i] = (event.submitted - event.decoded) * tick;
        roundtrip[i] = (seen[i].QuadPart - sent[i].QuadPart) * tick;
    }
    if (nav) {
        for (int start = 0; start < SAMPLES; start += 100) {
            qsort(submit + start, 100, sizeof *submit, compare_ms);
            qsort(roundtrip + start, 100, sizeof *roundtrip, compare_ms);
            printf(
                "%d MB per file, %s, 100 samples, P95/P99/max ms: submit %.3f/%.3f/%.3f, text %.3f/%.3f/%.3f\n",
                mb,
                !start     ? "F10 tab"
                : nav == 2 ? "F8 Wiki scan"
                           : "F8 relative link",
                submit[start + 94], submit[start + 98], submit[start + 99], roundtrip[start + 94],
                roundtrip[start + 98], roundtrip[start + 99]);
        }
        return fclose(input) == 0;
    }
    /* ConPTY may deliver text before the child's output call returns.
       Preserve signed differences rather than clamping or discarding them. */
    CHECK(first_seen.QuadPart >= report.events[0].decoded &&
          first_seen.QuadPart <= report.events[1].decoded);
    printf(
        queued
            ? "queued edit ms: submit-to-send %+.3f, send-to-decode %.3f, decode-to-submit %.3f, submit-to-text %+.3f\n"
            : "first edit ms: submit-to-status %+.3f, status-to-decode %.3f, decode-to-submit %.3f, submit-to-text %+.3f\n",
        (ready.QuadPart - report.first_frame) * tick,
        (report.events[0].decoded - ready.QuadPart) * tick,
        (report.events[0].submitted - report.events[0].decoded) * tick,
        (first_seen.QuadPart - report.events[0].submitted) * tick);
    qsort(submit, SAMPLES, sizeof *submit, compare_ms);
    qsort(dispatch, SAMPLES, sizeof *dispatch, compare_ms);
    qsort(roundtrip, SAMPLES, sizeof *roundtrip, compare_ms);
    printf(
        "CreateProcess %.2f ms, return-to-entry %+.2f ms, load %.2f ms, setup %.2f ms, first-frame %.2f ms\n",
        (created.QuadPart - launch.QuadPart) * tick, (report.entry - created.QuadPart) * tick,
        (report.loaded - report.entry) * tick, (report.terminal - report.loaded) * tick,
        (report.first_frame - report.terminal) * tick);
    printf("launch-to-entry %.2f ms, entry-to-submit %.2f ms, launch-to-first-edit %.2f ms\n",
           (report.entry - launch.QuadPart) * tick, (report.first_frame - report.entry) * tick,
           (report.events[0].submitted - launch.QuadPart) * tick);
    printf("launch-to-submit %.2f ms, CPU %.2f ms/1s, index passes %u\n",
           (report.first_frame - launch.QuadPart) * tick, (end_cpu - begin_cpu) / 10000.,
           report.scans);
    printf(
        "%d bytes, %d keys: launch-to-%s %.2f ms, working %.2f MiB, private %.2f MiB\n"
        "P95/P99 ms: send-to-submit %.3f/%.3f, decoded-to-submit %.3f/%.3f, send-to-text %.3f/%.3f\n",
        mb ? mb * 1000000 : 100, SAMPLES, queued ? "send" : "status",
        (ready.QuadPart - launch.QuadPart) * tick, mem.WorkingSetSize / 1048576.,
        mem.PrivateUsage / 1048576., submit[189], submit[197], dispatch[189], dispatch[197],
        roundtrip[189], roundtrip[197]);
    return fclose(input) == 0;
done:
    if (input) fclose(input);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[2], "--feed")) return feed(argv[1]);
    int updates = argc == 3 && !strcmp(argv[2], "--updates");
    int piped = argc == 3 && !strcmp(argv[2], "--stdin");
    int busy = argc == 4 && !strcmp(argv[2], "--busy");
    int large = argc == 4 && !strcmp(argv[2], "--wiki-large");
    int wiki = large || (argc == 4 && !strcmp(argv[2], "--wiki"));
    int nav = wiki ? 2 : argc == 4 && !strcmp(argv[2], "--navigation");
    int queued = argc == 4 && !strcmp(argv[2], "--queued");
    int bench = queued || nav || busy || (argc == 4 && !strcmp(argv[2], "--latency"));
    int mb = bench ? atoi(argv[3]) : 0;
    LARGE_INTEGER launch = {0}, returned = {0};
    int rc = 1;
    HPCON console = NULL;
    HANDLE in = NULL, out = NULL;
    PROCESS_INFORMATION child = {0};
    STARTUPINFOEXA startup = {0};
    startup.StartupInfo.cb = sizeof startup;
    SIZE_T bytes = 0;
    int initialized = 0;
    char dir[64], sub[80], source[96], name[96], command[4096];
    if ((argc != 2 && !piped && !bench && !updates) || mb < 0 || mb > 10) return 1;
    /* Windows can recycle the PID of an interrupted run. Never reuse its notes. */
    for (unsigned attempt = 0;; attempt++) {
        snprintf(dir, sizeof dir, "tui-console-%lu-%u", GetCurrentProcessId(), attempt);
        if (CreateDirectoryA(dir, NULL)) break;
        DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS || attempt >= 99) {
            fprintf(stderr, "cannot create %s: %lu\n", dir, error);
            return 1;
        }
    }
    snprintf(sub, sizeof sub, "%s/sub", dir);
    snprintf(source, sizeof source, "%s/live.md", sub);
    snprintf(name, sizeof name, "%s/home.md", dir);
    int created = 0;
    char prefs[96], cache[96], second[96], extra[112];
    snprintf(second, sizeof second, "%s/second.md", wiki ? sub : dir);
    snprintf(prefs, sizeof prefs, "%s/config.toml", dir);
    snprintf(cache, sizeof cache, "%s/release-check.txt", dir);
    if (updates) {
        FILE *config = fopen(prefs, "wbx");
        CHECK(config && fputs("[updates]\ncheck_for_updates = true\n", config) >= 0 &&
              !fclose(config));
        FILE *saved = fopen(cache, "wbx");
        CHECK(saved && fprintf(saved, "%lld v999999999.0.0\n", (long long)time(NULL)) > 0 &&
              !fclose(saved));
    }
    CHECK(CreateDirectoryA(sub, NULL));
    if (large) {
        while (created < 9998) {
            snprintf(extra, sizeof extra, "%s/note-%04d.md", sub, created);
            FILE *note = fopen(extra, "wbx");
            CHECK(note);
            created++;
            CHECK(fputs("Another note\n", note) >= 0 && !fclose(note));
        }
        printf("Wiki project: %d files\n", created + 2);
    }
    CHECK(SetEnvironmentVariableA("XIE_TUI_CONFIG", dir));
    CHECK(SetEnvironmentVariableA("XIE_REMOTE_IMAGES", "manual"));
    CHECK(CreatePipe(&in, &send_pipe, NULL, 0) && CreatePipe(&receive_pipe, &out, NULL, 0));
    CHECK(SUCCEEDED(CreatePseudoConsole((COORD){84, 14}, in, out, 0, &console)));
    CloseHandle(in);
    in = NULL;
    CloseHandle(out);
    out = NULL;
    InitializeProcThreadAttributeList(NULL, 1, 0, &bytes);
    startup.lpAttributeList = HeapAlloc(GetProcessHeap(), 0, bytes);
    CHECK(startup.lpAttributeList &&
          InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes));
    initialized = 1;
    CHECK(UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                                    console, sizeof console, NULL, NULL));
    FILE *initial = fopen(name, "wbx");
    CHECK(initial);
    if (bench) {
        char row[100];
        memset(row, 'a', sizeof row);
        memcpy(row, "origin 中文 ", strlen("origin 中文 "));
        row[99] = '\n';
        int lines = mb ? mb * 10000 : 1;
        FILE *other = nav ? fopen(second, "wbx") : NULL;
        CHECK(!nav || other);
        for (int i = 0; i < lines; i++) {
            if (nav) {
                const char *back = wiki ? "[[home]] SecondBody " : "[back](home.md) SecondBody ";
                const char *next = wiki ? "[[second]] FirstBody " : "[next](second.md) FirstBody ";
                if (!i) memcpy(row, back, strlen(back));
                CHECK(fwrite(row, 1, sizeof row, other) == sizeof row);
                if (!i) memcpy(row, next, strlen(next));
                CHECK(fwrite(row, 1, sizeof row, initial) == sizeof row);
                memset(row, 'a', 99);
                continue;
            }
            if (i == 1) memcpy(row, "sample", 6);
            CHECK(fwrite(row, 1, sizeof row, initial) == sizeof row);
        }
        if (other) CHECK(!fclose(other));
        CHECK(SetEnvironmentVariableA("XIE_TUI_TIMING_FILE", source));
        CHECK(SetEnvironmentVariableA("XIE_TUI_TIMING_INDEX", busy ? "1" : NULL));
    }
    CHECK(!fclose(initial));
    if (wiki) {
        CHECK(snprintf(command, sizeof command, "\"%s\" --root %s %s", argv[1], dir, name) <
              (int)sizeof command);
    } else if (bench || updates) {
        CHECK(snprintf(command, sizeof command, "\"%s\" %s", argv[1], name) < (int)sizeof command);
    } else if (piped) {
        CHECK(snprintf(command, sizeof command, "\"%s\" \"%s\" --feed", argv[0], argv[1]) <
              (int)sizeof command);
    } else {
        CHECK(snprintf(command, sizeof command, "\"%s\" %s", argv[1], dir) < (int)sizeof command);
    }
    /* Do not forward CTest's redirected handles into the pseudo console. */
    HANDLE in_std = GetStdHandle(STD_INPUT_HANDLE), out_std = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE err_std = GetStdHandle(STD_ERROR_HANDLE);
    SetStdHandle(STD_INPUT_HANDLE, NULL);
    SetStdHandle(STD_OUTPUT_HANDLE, NULL);
    SetStdHandle(STD_ERROR_HANDLE, NULL);
    if (bench) QueryPerformanceCounter(&launch);
    BOOL launched = CreateProcessA(NULL, command, NULL, NULL, FALSE, EXTENDED_STARTUPINFO_PRESENT,
                                   NULL, NULL, &startup.StartupInfo, &child);
    if (bench) QueryPerformanceCounter(&returned);
    SetStdHandle(STD_INPUT_HANDLE, in_std);
    SetStdHandle(STD_OUTPUT_HANDLE, out_std);
    SetStdHandle(STD_ERROR_HANDLE, err_std);
    CHECK(launched);
    if (updates) {
        CHECK(until("Hybrid") && quiet());
        CHECK(send_keys("\021") && until("v999999999.0.0 available"));
        CHECK(WaitForSingleObject(child.hProcess, 4000) == WAIT_OBJECT_0);
        rc = 0;
        goto done;
    }
    if (bench) {
        CHECK(latency_run(child.hProcess, source, mb, launch, returned, busy, nav, queued));
        rc = 0;
        goto done;
    }
    if (piped) {
        CHECK(until("<stdin>") && quiet());
        CHECK(send_keys("\033OQ") && until("piped-中文") && quiet());
        CHECK(send_keys("I\023") && until("Save as"));
        CHECK(send_keys(source) && send_keys("\r") && until("Saved") && quiet());
        CHECK(send_keys("\021") && WaitForSingleObject(child.hProcess, 4000) == WAIT_OBJECT_0);
        DWORD exit_code;
        CHECK(GetExitCodeProcess(child.hProcess, &exit_code) && !exit_code);
        FILE *copy = fopen(source, "rb");
        char saved[sizeof stream];
        CHECK(copy && fread(saved, 1, sizeof saved, copy) == sizeof stream - 1 && !fclose(copy));
        CHECK(!memcmp(saved, stream, sizeof stream - 1));
        rc = 0;
        goto done;
    }
    CHECK(until("home.md"));
    CHECK(send_keys("home\r") && until("[1/1] Hybrid"));
    CHECK(send_keys("\005") && until("* home.md"));
    CHECK(send_keys("c") && until("Theme < Terminal >"));
    CHECK(send_keys("jc") && until("Enter Open") && quiet());
    FILE *candidate = fopen(source, "wbx");
    CHECK(candidate && fputs("linked-note-body", candidate) >= 0 && !fclose(candidate));

    CHECK(until("+ sub"));
    CHECK(send_keys("ggrl") && until("live.md"));
    CHECK(send_keys("\033[<0;63;3M\033[<0;63;3m") && until("linked-note-body"));
    CHECK(send_keys("\005\027") && until("[1/1] Hybrid"));
    CHECK(send_keys("[[li") && until("> live"));
    CHECK(send_keys("\t") && until("live]]"));
    CHECK(send_keys("\033[D\033[19~") && until("linked-note-body"));
    CHECK(send_keys("\024[[live") && until("home.md  x1"));
    CHECK(send_keys("\003") && until("linked-note-body"));
    CHECK(send_keys("\027") && until("live]]"));
    CHECK(send_keys("\033[F\rbelow") && until("below"));
    CHECK(send_keys("\033[<16;5;1M\033[<16;5;1m") && until("linked-note-body"));
    CHECK(send_keys("\033[18~\017") && until("below"));
    CHECK(send_keys("\t") && until("linked-note-body"));
    CHECK(send_keys("\033[18~\027") && until("below"));
    CHECK(send_keys("\033[18~i\001start-") && until("start-below"));
    CHECK(send_keys("\005 word") && until("start-below word"));
    CHECK(send_keys("\027end") && until("start-below end"));
    CHECK(send_keys("\033[18~") && until("Hybrid"));
    CHECK(send_keys("\001top\rb\rc\rd\re\rf\rg\rh\ri\rj\rk\rl\rm\rn\ro\rp\rbottom") &&
          until("bottom") && quiet());
    CHECK(send_keys("\033[<0;9;13M\033[<32;3;1M") && until("top") && quiet());
    CHECK(send_keys("\033[<32;9;13M") && until("bottom") && quiet());
    CHECK(send_keys("\033[<0;9;13m\001abcdef") && until("abcdef") && quiet());
    CHECK(send_keys("\033[<0;4;1M\033[<32;7;1M\033[<0;7;1mQ") && until("aQef"));
    CHECK(send_keys("\032") && until("abcdef"));
    CHECK(send_keys("\001|A|B|\r|---|---|\r|one|two|") && until("one|two") && quiet());
    CHECK(send_keys("\022") && until("Cell 2,2") && quiet());
    CHECK(send_keys("\007") && until("Cell 2,3") && quiet());
    CHECK(send_keys("\014\016") && until("Cell 3,3") && quiet());
    CHECK(send_keys("\004") && until("Cell 2,3") && quiet());
    CHECK(send_keys("\013") && until("Cell 2,2") && quiet());
    CHECK(send_keys("new\t") && until("Header 1") && quiet());
    CHECK(send_keys("Name\r") && until("one|new") && quiet());
    CHECK(send_keys("\032") && until("one|two") && quiet());
    CHECK(send_keys("\001- [ ] task\rnext") && until("next") && quiet());
    CHECK(send_keys("\033[<0;4;1M\033[<0;4;1m") && until("[x]") && quiet());
    CHECK(send_keys("\032") && until("- [ ] task"));
    CHECK(send_keys("\001eq $x^2+\\alpha$") && until("alpha"));
    CHECK(send_keys("\033OQ\033OQ") && until("x²+α"));
    CHECK(send_keys("\033OQ") && until("alpha"));
    CHECK(send_keys("\001$$\\frac{a^2}{b_1}$$") && until("b_1"));
    CHECK(send_keys("\033OQ\033OQ") && until("────"));
    CHECK(send_keys("\033OQ") && until("frac"));
    CHECK(send_keys("\001$$\\begin{bmatrix}1&2\\\\3&4\\end{bmatrix}$$") && until("end{bmatrix}"));
    CHECK(send_keys("\033OQ\033OQ") && until("⎡ 1  2 ⎤"));
    CHECK(send_keys("\033OQ") && until("begin{bmatrix}"));
    /* ConPTY may emit the background after the foreground when it
       coalesces a plain frame with the asynchronous highlight. */
    CHECK(send_keys("\001~~~c\rint v;\r~~~") &&
          until_either("\033[38;5;81mint", "\033[38;5;81m\033[48;5;235mint") && quiet());
    CHECK(send_keys("\001$\\oops{1}$") && until("oops"));
    CHECK(send_keys("\033OQ\033OQ") && until("Math source"));
    CHECK(send_keys("\033OQ") && until("Hybrid"));
    CHECK(!remove(source));
    CHECK(send_keys("\001# 中文\rabc") && until("abc"));
    CHECK(send_keys("\017sub\r") && until("Files"));
    CHECK(send_keys("\003") && until("abc"));
    CHECK(send_keys("\017..\r") && until("Files"));
    CHECK(send_keys("\003") && until("abc"));
    CHECK(send_keys("\002") && until("No matches"));
    FILE *link = fopen(source, "wbx");
    CHECK(link && fputs("fresh [[home]]", link) >= 0 && !fclose(link));
    CHECK(until("fresh") && quiet());
    CHECK(!remove(source) && until("No matches"));
    CHECK(send_keys("\003") && until("abc"));
    CHECK(send_keys("\024abc") && until("home.md  x1"));
    CHECK(send_keys("\t") && until("Paths [0/0 hits]"));
    CHECK(send_keys("\003") && until("abc"));
    CHECK(send_keys("\016") && until("2/2"));
    CHECK(send_keys("draft") && until("draft") && quiet());
    CHECK(send_keys("\033[<0;3;1M\033[<0;3;1m") && until("[1/2]") && quiet());
    CHECK(send_keys("\033[<0;47;1M\033[<0;47;1m") && until("Unsaved") && quiet());
    CHECK(send_keys("\003") && until("[1/2]") && quiet());
    CHECK(send_keys("\033[<0;27;1M\033[<0;27;1m") && until("draft") && quiet());
    CHECK(send_keys("\002") && until("Save this note first"));
    CHECK(send_keys("\020") && until("Quick"));
    CHECK(send_keys("\003") && until("Hybrid"));
    CHECK(send_keys("\027") && until("Unsaved"));
    CHECK(send_keys("d") && until("abc"));
    CHECK(SUCCEEDED(ResizePseudoConsole(console, (COORD){46, 8})));
    CHECK(send_keys("\033OQ") && until("Source"));
    CHECK(send_keys("\033OQ") && until("Preview"));
    CHECK(send_keys("?") && until("Help [1/") && quiet());
    CHECK(send_keys("backlinks") && until("Help [1/1] backlinks"));
    CHECK(send_keys("\003") && until("Preview") && quiet());
    CHECK(send_keys("\016") && until("2/2"));
    CHECK(send_keys("temporary") && until("temporary"));
    CHECK(send_keys("\033OQ") && until("Source"));
    CHECK(send_keys("\033OQ") && until("Preview"));
    /* Back changes the active tab even when it points into forward history. */
    CHECK(send_keys("\033[23~") && until("[1/2]") && quiet());
    CHECK(send_keys("\x60") && until("temporary") && quiet());
    CHECK(send_keys("T") && until("Tabs [2/2]"));
    CHECK(send_keys("x") && until("Unsaved"));
    CHECK(send_keys("d") && until("Tabs [1/1]"));
    CHECK(send_keys("T") && until("Preview") && quiet());
    CHECK(send_keys("T") && until("Tabs [1/1]"));
    CHECK(send_keys("\003") && until("Preview") && quiet());
    CHECK(send_keys("c") && until("Theme < Terminal >"));
    CHECK(send_keys("jjj") && until("Dracula"));
    CHECK(send_keys("\t") && until("Line numbers"));
    CHECK(send_keys("k") && until("Diagram layout < auto >"));
    CHECK(send_keys("h") && until("Diagram layout < compact >"));
    CHECK(send_keys("k") && until("Mermaid < auto >"));
    CHECK(send_keys("l") && until("Mermaid < text >"));
    CHECK(send_keys("k") && until("Remote images < on demand >"));
    CHECK(send_keys("l") && until("Remote images < auto >"));
    CHECK(send_keys("j") && until("Mermaid < text >"));
    CHECK(send_keys("j") && until("Diagram layout < compact >"));
    CHECK(send_keys("j") && until("Line numbers"));
    CHECK(send_keys("\003") && until("Preview"));
    CHECK(send_keys("V") && until("LINES L2"));
    CHECK(send_keys("k") && until("LINES L1"));
    CHECK(send_keys("V") && until("Preview  L1"));
    CHECK(send_keys("d") && until("Preview  L2"));
    CHECK(send_keys("u") && until("Preview  L1"));
    CHECK(send_keys("G") && until("Preview  L2 100%"));
    CHECK(send_keys("gg") && until("Preview  L1 0%"));
    CHECK(send_keys("j") && until("Preview  L2"));
    CHECK(send_keys("I") && until("Source") && quiet());
    CHECK(send_keys("\001temporary") && until("temporary") && quiet());
    CHECK(send_keys("\033") && until(":") && quiet());
    CHECK(send_keys("q\r") && until("Unsaved changes") && quiet());
    CHECK(send_keys("\033") && until(":") && quiet());
    CHECK(send_keys("q!\r") && until("Preview") && quiet());
    CHECK(send_keys("I") && until("Source"));
    CHECK(send_keys("\033OQ") && until("Preview"));
    CHECK(send_keys("o") && until("Outline"));
    CHECK(send_keys("\t") && until("Anchors"));
    CHECK(send_keys("\r") && until("Preview"));
    CHECK(send_keys("X") && until("Read only"));
    CHECK(send_keys("\023") && until("Saved") && quiet());
    FILE *fp = fopen(name, "rb");
    CHECK(fp);
    char saved[128] = {0};
    size_t n = fread(saved, 1, sizeof saved, fp);
    fclose(fp);
    CHECK(n == strlen("# 中文\nabc") && !memcmp(saved, "# 中文\nabc", n));
    fp = fopen(source, "wbx");
    CHECK(fp && fputs("<details><summary>More</summary>\nsecret\n</details>\nend", fp) >= 0 &&
          !fclose(fp));
    CHECK(atomic_replace_file(source, name, 1));
    CHECK(until("More"));
    CHECK(quiet());
    CHECK(send_keys("\r") && until("secret") && quiet());
    CHECK(send_keys("\033[<0;6;1M") && until("▸") && quiet());
    fp = fopen(source, "wbx");
    CHECK(fp && fputs("[jump](#target)\nbody\n# Target", fp) >= 0 && !fclose(fp));
    CHECK(atomic_replace_file(source, name, 1) && until("jump") && quiet());
    CHECK(send_keys("\033[<0;4;1M\033[<0;4;1m") && until("Preview  L3 100%") && quiet());
    CHECK(send_keys("gg") && until("Preview  L1 0%") && quiet());
    fp = fopen(source, "wbx");
    CHECK(fp && fputs("![absent](missing-image.png)\nend", fp) >= 0 && !fclose(fp));
    CHECK(atomic_replace_file(source, name, 1));
    CHECK(until("Image failed"));
    CHECK(quiet());
    CHECK(send_keys("\033[19~") && until("Cannot open image") && quiet());
    fp = fopen(source, "wbx");
    CHECK(
        fp &&
        fputs(
            "<table><tr><th>A</th><th>B</th></tr><tr><td>甲<br>乙</td><td>done</td></tr></table>\nend",
            fp) >= 0 &&
        !fclose(fp));
    CHECK(atomic_replace_file(source, name, 1));
    CHECK(until("┼"));
    CHECK(quiet());
    CHECK(send_keys("\r") && until("Table 1/2"));
    CHECK(send_keys("\033[<0;1;1M\033[<0;1;1m") && until("Preview") && quiet());
#ifdef XIE_TUI_MERMAN
    fp = fopen(source, "wbx");
    CHECK(fp && fputs("~~~mermaid\nflowchart TD\nA[Hello] --> B[World]\n~~~", fp) >= 0 &&
          !fclose(fp));
    CHECK(atomic_replace_file(source, name, 1));
    CHECK(until("┌──"));
    CHECK(send_keys("\r") && until("Mermaid 1/"));
    CHECK(send_keys("G") && until("World"));
    CHECK(send_keys("q") && until("Preview"));
    CHECK(send_keys("\033OQ") && until("flowchart TD"));
    CHECK(send_keys("\033OQ") && until("Source"));
    CHECK(send_keys("\033OQ") && until("┌──"));
    CHECK(quiet());
#endif
    fp = fopen(source, "wbx");
    CHECK(
        fp &&
        fputs(
            "|任务|状态|\n|:---|---:|\n|[[sub/live.md|周末]]|done|\n"
            "|abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789|two|\n"
            "|three|3|\n|four|4|\n|five|5|\n|six|6|\n|seven|7|\n|eight|8|\n|nine|9|\n|last|finish|",
            fp) >= 0 &&
        !fclose(fp));
    CHECK(atomic_replace_file(source, name, 1));
    /* The previous HTML table has the same border. Wait for the new document. */
    CHECK(until("周末"));
    CHECK(send_keys("\r") && until("Table 1/10"));
    CHECK(send_keys("L") && until("x23/29"));
    CHECK(send_keys("l") && until("x29/29"));
    CHECK(send_keys("h") && until("x0/29"));
    CHECK(send_keys("G") && until("Table 6/10"));
    CHECK(send_keys("$") && until("finish"));
    CHECK(send_keys("gg") && until("Table 1/10"));
    CHECK(send_keys("q") && until("Preview"));
    fp = fopen(source, "wbx");
    CHECK(fp && fputs("table-link-target", fp) >= 0 && !fclose(fp));
    CHECK(send_keys("\033[<16;3;3M\033[<16;3;3m") && until("table-link-target"));
    CHECK(send_keys("\027") && until("┼"));
    CHECK(!remove(source));
    CHECK(quiet());
    CHECK(send_keys("\033OQ") && until("Hybrid"));
    CHECK(send_keys("\001draft") && until("draft"));
    fp = fopen(source, "wbx");
    CHECK(fp && fputs("new version", fp) >= 0 && !fclose(fp));
    CHECK(atomic_replace_file(source, name, 1));
    CHECK(until("Disk changed"));
    CHECK(send_keys("\021") && until("Unsaved"));
    CHECK(send_keys("s") && until("[o]verwrite") && quiet());
    fp = fopen(source, "wbx");
    CHECK(fp && fputs("new VERSION", fp) >= 0 && !fclose(fp) &&
          atomic_replace_file(source, name, 1));
    CHECK(send_keys("o") && until("Changed again") && quiet());
    fp = fopen(name, "rb");
    CHECK(fp && fread(saved, 1, sizeof saved, fp) == 11 && !fclose(fp));
    CHECK(!memcmp(saved, "new VERSION", 11));
    CHECK(send_keys("\023") && until("[o]verwrite"));
    CHECK(send_keys("o") && until("Saved") && quiet());
    fp = fopen(name, "rb");
    CHECK(fp);
    n = fread(saved, 1, sizeof saved, fp);
    fclose(fp);
    CHECK(n == 5 && !memcmp(saved, "draft", 5));
    CHECK(!remove(name) && until("Disk changed"));
    CHECK(send_keys("\021") && until("Unsaved"));
    CHECK(send_keys("d"));
    CHECK(WaitForSingleObject(child.hProcess, 4000) == WAIT_OBJECT_0);
    DWORD exit_code;
    CHECK(GetExitCodeProcess(child.hProcess, &exit_code) && exit_code == 0);
    rc = 0;
done:
    if (child.hProcess) {
        if (WaitForSingleObject(child.hProcess, 0) != WAIT_OBJECT_0)
            TerminateProcess(child.hProcess, 1);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
    }
    if (initialized) DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (startup.lpAttributeList) HeapFree(GetProcessHeap(), 0, startup.lpAttributeList);
    if (in) CloseHandle(in);
    if (out) CloseHandle(out);
    if (send_pipe) CloseHandle(send_pipe);
    if (receive_pipe) CloseHandle(receive_pipe);
    if (console) ClosePseudoConsole(console);
    const char *roots[] = {dir, sub};
    for (size_t i = 0; i < 2; i++) {
        char *absolute = note_absolute(roots[i]);
        char *file = absolute ? session_file(dir, absolute) : NULL;
        if (file) DeleteFileA(file);
        free(file);
        free(absolute);
    }
    if (updates) {
        DeleteFileA(prefs);
        DeleteFileA(cache);
    }
    DeleteFileA(source);
    DeleteFileA(name);
    if (nav) DeleteFileA(second);
    while (created) {
        snprintf(extra, sizeof extra, "%s/note-%04d.md", sub, --created);
        if (!DeleteFileA(extra)) rc = 1;
    }
    RemoveDirectoryA(sub);
    RemoveDirectoryA(dir);
    return rc;
}
