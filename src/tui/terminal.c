#include "terminal.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <stdio.h>
#include <fcntl.h>

static int wait_ms(unsigned long long deadline)
{
    if (!deadline) return -1;
    unsigned long long now = term_ticks();
    if (deadline <= now) return 0;
    return deadline - now > INT_MAX ? INT_MAX : (int)(deadline - now);
}

#ifdef _WIN32
#include <windows.h>
#include <io.h>

static HANDLE input, output, keyboard;
static DWORD in_mode, out_mode;

int term_size(int *w, int *h, int *cw, int *ch)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(output, &info)) return 0;
    *w = info.srWindow.Right - info.srWindow.Left + 1;
    *h = info.srWindow.Bottom - info.srWindow.Top + 1;
    CONSOLE_FONT_INFO font;
    *cw = *ch = 0;
    if (GetCurrentConsoleFont(output, FALSE, &font)) {
        *cw = font.dwFontSize.X;
        *ch = font.dwFontSize.Y;
    }
    return 1;
}

int term_write(const char *data, size_t len)
{
    if (len > INT_MAX) return 0;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, (int)len, NULL, 0);
    if (n <= 0) return 0;
    wchar_t *buf = calloc((size_t)n, sizeof *buf);
    if (!buf) return 0;
    int ok = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, (int)len, buf, n) == n;
    for (int at = 0; ok && at < n;) {
        DWORD written = 0;
        /* Legacy console hosts limit the size of a single WriteConsoleW buffer. */
        int part = n - at > 8192 ? 8192 : n - at;
        if (part > 1 && buf[at + part - 1] >= 0xd800 && buf[at + part - 1] < 0xdc00) part--;
        ok = WriteConsoleW(output, buf + at, (DWORD)part, &written, NULL) && written;
        at += (int)written;
    }
    free(buf);
    return ok;
}

void *term_clip_encode(const char *text, size_t len)
{
    /* MultiByteToWideChar takes a signed int byte count. */
    if (!text || !len || len > INT_MAX) return 0;
    size_t extra = 0;
    for (size_t i = 0; i < len; i++) {
        if (!text[i]) return 0; /* CF_UNICODETEXT would silently truncate the selection. */
        if (text[i] == '\n' && (!i || text[i - 1] != '\r')) extra++;
    }
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, (int)len, NULL, 0);
    if (!n || (size_t)n + extra >= SIZE_MAX / sizeof(wchar_t)) return 0;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, ((size_t)n + extra + 1) * sizeof(wchar_t));
    if (!memory) return 0;
    wchar_t *out = GlobalLock(memory);
    /* Start after the space reserved for inserted CRs. The write cursor
       cannot overtake unread text, even for consecutive bare LFs. */
    int ok = out && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, (int)len, out + extra,
                                        n) == n;
    if (ok && !extra) out[n] = 0;
    if (ok && extra) {
        size_t used = 0;
        for (int i = 0; i < n; i++) {
            wchar_t c = out[extra + i];
            if (c == L'\n' && (!used || out[used - 1] != L'\r')) out[used++] = L'\r';
            out[used++] = c;
        }
        out[used] = 0;
    }
    if (out) GlobalUnlock(memory);
    if (ok) return memory;
    GlobalFree(memory);
    return NULL;
}

/* Clipboard operations run on the UI thread. Keep user32 out of the
   console startup path, and retain it while window callbacks can run. */
typedef struct {
    HWND(WINAPI *create)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE,
                         LPVOID);
    BOOL(WINAPI *destroy)(HWND);
    BOOL(WINAPI *open)(HWND);
    BOOL(WINAPI *close)(void);
    BOOL(WINAPI *empty)(void);
    HANDLE(WINAPI *get)(UINT);
    HANDLE(WINAPI *set)(UINT, HANDLE);
} Clipboard;

static const Clipboard *clipboard(void)
{
    static Clipboard api;
    if (api.open) return &api;
    HMODULE lib = LoadLibraryExW(L"user32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib) return NULL;
    Clipboard next;
#define LOAD_CLIP(field, name)                                                                     \
    do {                                                                                           \
        FARPROC proc = GetProcAddress(lib, name);                                                  \
        if (!proc) {                                                                               \
            FreeLibrary(lib);                                                                      \
            return NULL;                                                                           \
        }                                                                                          \
        _Static_assert(sizeof next.field == sizeof proc, "Windows function pointer size");         \
        memcpy(&next.field, &proc, sizeof proc);                                                   \
    } while (0)
    LOAD_CLIP(create, "CreateWindowExW");
    LOAD_CLIP(destroy, "DestroyWindow");
    LOAD_CLIP(open, "OpenClipboard");
    LOAD_CLIP(close, "CloseClipboard");
    LOAD_CLIP(empty, "EmptyClipboard");
    LOAD_CLIP(get, "GetClipboardData");
    LOAD_CLIP(set, "SetClipboardData");
#undef LOAD_CLIP
    api = next;
    return &api;
}

int term_copy(const char *text, size_t len)
{
    const Clipboard *clip = clipboard();
    if (!clip) return 0;
    HGLOBAL memory = term_clip_encode(text, len);
    if (!memory) return 0;
    /* ConPTY's console window belongs to the host. Own the clipboard
       through a message-only window on this thread's desktop. */
    HWND window = clip->create(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    int sent = 0;
    if (window && clip->open(window)) {
        sent = clip->empty() && clip->set(CF_UNICODETEXT, memory);
        clip->close();
    }
    if (window) clip->destroy(window);
    if (!sent) GlobalFree(memory);
    return sent;
}

char *term_clip_decode(void *memory)
{
    const wchar_t *text = memory ? GlobalLock(memory) : NULL;
    char *result = NULL;
    if (text) {
        size_t limit = GlobalSize(memory) / sizeof *text;
        size_t count = 0;
        while (count < limit && text[count]) count++;
        if (count && count < limit && count <= INT_MAX) {
            int n = (int)count;
            int bytes =
                WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, n, NULL, 0, NULL, NULL);
            if (bytes) result = calloc((size_t)bytes + 1, 1);
            if (result && !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, n, result,
                                               bytes, NULL, NULL)) {
                free(result);
                result = NULL;
            }
        }
        GlobalUnlock(memory);
    }
    return result;
}

char *term_paste(void)
{
    const Clipboard *clip = clipboard();
    if (!clip || !clip->open(NULL)) return NULL;
    char *result = term_clip_decode(clip->get(CF_UNICODETEXT));
    clip->close();
    return result;
}

static void restore(void)
{
    SetConsoleMode(output, out_mode);
    SetConsoleMode(input, in_mode);
    if (keyboard) {
        CloseHandle(keyboard);
        keyboard = NULL;
    }
}

static int raw(void)
{
    input = GetStdHandle(STD_INPUT_HANDLE);
    output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!GetConsoleMode(output, &out_mode)) return 0;
    if (!GetConsoleMode(input, &in_mode)) {
        input = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (input == INVALID_HANDLE_VALUE) return 0;
        if (!GetConsoleMode(input, &in_mode)) {
            CloseHandle(input);
            return 0;
        }
        keyboard = input;
    }
    if (!SetConsoleMode(output,
                        out_mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING)) {
        restore();
        return 0;
    }
    if (SetConsoleMode(input, ENABLE_WINDOW_INPUT | ENABLE_EXTENDED_FLAGS | ENABLE_MOUSE_INPUT))
        return 1;
    restore();
    return 0;
}

unsigned long long term_ticks(void)
{
    return GetTickCount64();
}

int term_read(Key *k, intptr_t event, intptr_t disk, intptr_t tree, intptr_t syntax, intptr_t chart,
              unsigned long long deadline)
{
    static KEY_EVENT_RECORD e;
    static wchar_t high;
    static int left_down;
    for (;;) {
        if (!e.wRepeatCount) {
            if (deadline || event != -1 || disk != -1 || tree != -1 || syntax != -1 ||
                chart != -1) {
                HANDLE handles[6] = {input};
                DWORD count = 1;
                if (event != -1) handles[count++] = (HANDLE)event;
                if (disk != -1) handles[count++] = (HANDLE)disk;
                if (tree != -1) handles[count++] = (HANDLE)tree;
                if (syntax != -1) handles[count++] = (HANDLE)syntax;
                if (chart != -1) handles[count++] = (HANDLE)chart;
                DWORD result =
                    WaitForMultipleObjects(count, handles, FALSE, (DWORD)wait_ms(deadline));
                if (result == WAIT_TIMEOUT) {
                    *k = (Key){.code = KEY_SCROLL};
                    return 1;
                }
                DWORD index = result - WAIT_OBJECT_0;
                if (index >= count) return 0;
                if (index) {
                    *k = (Key){.code = handles[index] == (HANDLE)event    ? KEY_READY
                                       : handles[index] == (HANDLE)tree   ? KEY_TREE_READY
                                       : handles[index] == (HANDLE)chart  ? KEY_CHART
                                       : handles[index] == (HANDLE)syntax ? KEY_HIGHLIGHT
                                                                          : KEY_DISK};
                    return 1;
                }
            }
            INPUT_RECORD rec;
            DWORD n;
            if (!ReadConsoleInputW(input, &rec, 1, &n) || !n) return 0;
            if (rec.EventType == WINDOW_BUFFER_SIZE_EVENT) {
                *k = (Key){.code = KEY_SIZE};
                return 1;
            }
            if (rec.EventType == MOUSE_EVENT) {
                MOUSE_EVENT_RECORD m = rec.Event.MouseEvent;
                int wheel = m.dwEventFlags == MOUSE_WHEELED;
                int code = KEY_MOUSE;
                if (!wheel) {
                    int left = !!(m.dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED);
                    if (m.dwEventFlags == MOUSE_MOVED) {
                        if (!left || !left_down) continue;
                        code = KEY_DRAG;
                    } else if (!m.dwEventFlags && !left && left_down) {
                        left_down = 0;
                        code = KEY_RELEASE;
                    } else if (!m.dwEventFlags && left) {
                        left_down = 1;
                    } else
                        continue;
                }
                CONSOLE_SCREEN_BUFFER_INFO info;
                if (!GetConsoleScreenBufferInfo(output, &info)) continue;
                *k = (Key){.code = code,
                           .shift = !!(m.dwControlKeyState & SHIFT_PRESSED),
                           .ctrl =
                               !!(m.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)),
                           .x = m.dwMousePosition.X - info.srWindow.Left,
                           .y = m.dwMousePosition.Y - info.srWindow.Top,
                           .wheel = wheel ? ((SHORT)HIWORD(m.dwButtonState) > 0 ? -1 : 1) : 0};
                return 1;
            }
            if (rec.EventType != KEY_EVENT || !rec.Event.KeyEvent.bKeyDown) continue;
            e = rec.Event.KeyEvent;
            if (!e.wRepeatCount) e.wRepeatCount = 1;
        }
        e.wRepeatCount--;
        *k = (Key){.shift = !!(e.dwControlKeyState & SHIFT_PRESSED),
                   .ctrl = !!(e.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED))};
        int alt = e.dwControlKeyState & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED);
        switch (e.wVirtualKeyCode) {
        case VK_LEFT:
            k->code = alt ? KEY_BACK : KEY_LEFT;
            break;
        case VK_RIGHT:
            k->code = alt ? KEY_FORWARD : KEY_RIGHT;
            break;
        case VK_UP:
            k->code = KEY_UP;
            break;
        case VK_DOWN:
            k->code = KEY_DOWN;
            break;
        case VK_HOME:
            k->code = KEY_HOME;
            break;
        case VK_END:
            k->code = KEY_END;
            break;
        case VK_PRIOR:
            k->code = KEY_PAGE_UP;
            break;
        case VK_NEXT:
            k->code = KEY_PAGE_DOWN;
            break;
        case VK_DELETE:
            k->code = KEY_DELETE;
            break;
        case VK_F1:
            k->code = KEY_TREE;
            break;
        case VK_F2:
            k->code = KEY_MODE;
            break;
        case VK_F3:
            k->code = KEY_NEXT;
            break;
        case VK_F4:
            k->code = KEY_NUMBERS;
            break;
        case VK_F5:
            k->code = KEY_REFRESH;
            break;
        case VK_F6:
            k->code = KEY_SAVE_AS;
            break;
        case VK_TAB:
            k->code = k->ctrl ? (k->shift ? KEY_TAB_PREV : KEY_TAB_NEXT) : 9;
            break;
        case VK_RETURN:
            k->code = k->ctrl ? KEY_LINK : 13;
            break;
        case VK_F8:
            k->code = KEY_LINK;
            break;
        case VK_F9:
            k->code = KEY_TAB_PREV;
            break;
        case VK_F10:
            k->code = KEY_TAB_NEXT;
            break;
        case VK_F11:
            k->code = KEY_BACK;
            break;
        case VK_F12:
            k->code = KEY_FORWARD;
            break;
        case VK_F7:
            k->code = KEY_VIM;
            break;
        default: {
            wchar_t ch = e.uChar.UnicodeChar;
            if (!ch) continue;
            if (ch >= 0xd800 && ch < 0xdc00) {
                high = ch;
                continue;
            }
            wchar_t pair[2] = {high, ch};
            int count = high && ch >= 0xdc00 && ch < 0xe000 ? 2 : 1;
            high = 0;
            if (ch < 32 || ch == 127)
                k->code = ch == 127 ? 8 : ch;
            else {
                if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, pair + 2 - count, count,
                                         k->text, 4, NULL, NULL))
                    continue;
                k->code = KEY_TEXT;
            }
        }
        }
        return 1;
    }
}
#else
#include <sys/stat.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static struct termios saved;
static volatile sig_atomic_t resized, stopped;
static void changed(int sig)
{
    if (sig == SIGWINCH)
        resized = 1;
    else
        stopped = 1;
}

/* OSC 52 carries only base64. Never concatenate raw document bytes with
   terminal control sequences or request the host clipboard over a PTY. */
int term_copy(const char *text, size_t len)
{
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (!len || len > (SIZE_MAX - 16) / 4 * 3) return 0;
    char *seq = malloc(8 + 4 * ((len + 2) / 3));
    if (!seq) return 0;
    memcpy(seq, "\033]52;c;", 7);
    size_t used = 7;
    const unsigned char *s = (const unsigned char *)text;
    for (size_t i = 0; i < len; i += 3) {
        unsigned a = s[i], b = i + 1 < len ? s[i + 1] : 0, c = i + 2 < len ? s[i + 2] : 0;
        seq[used++] = alphabet[a >> 2];
        seq[used++] = alphabet[((a & 3) << 4) | (b >> 4)];
        seq[used++] = i + 1 < len ? alphabet[((b & 15) << 2) | (c >> 6)] : '=';
        seq[used++] = i + 2 < len ? alphabet[c & 63] : '=';
    }
    seq[used++] = '\a';
    int ok = term_write(seq, used);
    free(seq);
    return ok;
}

char *term_paste(void)
{
    return NULL;
}

static void restore(void)
{
    tcsetattr(STDIN_FILENO, TCSANOW, &saved);
}

static int raw(void)
{
    if (!isatty(1)) return 0;
    if (!isatty(0)) {
        int tty = open("/dev/tty", O_RDWR);
        if (tty < 0) return 0;
        if (tty != 0) {
            int rc = dup2(tty, 0);
            close(tty);
            if (rc < 0) return 0;
        }
    }
    if (tcgetattr(0, &saved)) return 0;
    struct termios t = saved;
    t.c_iflag &= ~(IXON | ICRNL | ISTRIP | INLCR);
    t.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    struct sigaction action = {0};
    action.sa_handler = changed;
    sigemptyset(&action.sa_mask);
    sigaction(SIGWINCH, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGHUP, &action, NULL);
    sigaction(SIGINT, &action, NULL);
    return tcsetattr(0, TCSANOW, &t) == 0;
}

unsigned long long term_ticks(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (unsigned long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

int term_size(int *w, int *h, int *cw, int *ch)
{
    struct winsize size;
    if (ioctl(1, TIOCGWINSZ, &size)) return 0;
    *w = size.ws_col;
    *h = size.ws_row;
    *cw = *w ? size.ws_xpixel / *w : 0;
    *ch = *h ? size.ws_ypixel / *h : 0;
    return 1;
}

int term_write(const char *s, size_t n)
{
    while (n) {
        ssize_t rc = write(1, s, n);
        if (rc < 0 && errno == EINTR) continue;
        if (rc <= 0) return 0;
        s += rc;
        n -= (size_t)rc;
    }
    return 1;
}

static int more(void)
{
    /* Darwin poll can report POLLNVAL on the controlling /dev/tty
       reopened after piped input. select supports that character device. */
    fd_set input;
    FD_ZERO(&input);
    FD_SET(0, &input);
    struct timeval timeout = {0, 40000};
    return select(1, &input, NULL, NULL, &timeout) > 0;
}

/* Bracketed paste is one edit. Consume the complete envelope even after an
   allocation error, so its tail can never turn into editor commands. */
static int pasted(Key *k)
{
    static const char end[] = "\033[201~";
    size_t matched = 0;
    xie_buffer text = {0};
    int ok = 1;
    while (!stopped) {
        char ch;
        ssize_t got = read(0, &ch, 1);
        if (got < 0 && errno == EINTR) continue;
        if (got != 1) break;
        if (ch == end[matched]) {
            if (++matched != sizeof end - 1) continue;
            if (ok && text.len) {
                k->paste = text.data;
                return KEY_TEXT;
            }
            break;
        }
        if (matched && ok && xie_buf_insert(&text, text.len, end, matched)) ok = 0;
        matched = ch == end[0];
        if (!ch) ok = 0;
        if (!matched && ok && xie_buf_insert(&text, text.len, &ch, 1)) ok = 0;
    }
    xie_buf_free(&text);
    return 0;
}

/* SGR reports use one-based cell coordinates. Only accept a press or
   vertical wheel tick. Ignore releases, motion and unsupported buttons. */
static int mouse_report(Key *k, const char *s, int release)
{
    int fields[3] = {0};
    for (int i = 0; i < 3; i++) {
        if (*s < '0' || *s > '9') return 0;
        do {
            if (fields[i] > 6553) return 0;
            fields[i] = fields[i] * 10 + (*s++ - '0');
        } while (*s >= '0' && *s <= '9');
        if (*s++ != (i < 2 ? ';' : 0)) return 0;
    }
    int button = fields[0] & ~28;
    if ((button && button != 32 && button != 64 && button != 65) || !fields[1] || !fields[2])
        return 0;
    k->x = fields[1] - 1;
    k->y = fields[2] - 1;
    if (release) return button == 0 ? KEY_RELEASE : 0;
    k->shift = !!(fields[0] & 4);
    k->ctrl = !!(fields[0] & 16);
    k->wheel = button == 64 ? -1 : button == 65 ? 1 : 0;
    return button == 32 ? KEY_DRAG : KEY_MOUSE;
}

/* APC replies are terminal metadata, never editor input. Match only the
   complete reply to our direct RGB probe and discard other responses. */
static struct {
    unsigned long long until;
    size_t n;
    int mismatch, escape;
} apc;

static int graphics_byte(unsigned char ch)
{
    static const char ok[] = "Gi=31;OK\033\\";
    if (ch == 24 || ch == 26) {
        apc.until = 0;
        return 0;
    }
    if (apc.n >= sizeof ok - 1 || ch != ok[apc.n]) apc.mismatch = 1;
    apc.n++;
    if (apc.escape && ch == '\\') {
        apc.until = 0;
        return !apc.mismatch && apc.n == sizeof ok - 1;
    }
    apc.escape = ch == 27;
    return 0;
}

static int sequence(Key *k)
{
    char ch, seq[32] = {0};
    if (!more()) return 27;
    if (read(0, &ch, 1) != 1) return 0;
    if (ch == ':') return KEY_COMMAND;
    /* Terminals configured to send Meta as an Escape prefix. */
    if (ch == 'b' || ch == 'f' || ch == 'd' || ch == 127 || ch == 8) {
        k->ctrl = 1;
        return ch == 'b' ? KEY_LEFT : ch == 'f' ? KEY_RIGHT : ch == 'd' ? KEY_DELETE : 8;
    }
    if (ch == '_') {
        /* Resume on subsequent reads, even across resize and worker events.
           Bound the time a truncated control string can consume input. */
        memset(&apc, 0, sizeof apc);
        apc.until = term_ticks() + 500;
        return 0;
    }
    if (ch != '[' && ch != 'O') return 0;
    for (size_t i = 0; i + 1 < sizeof seq && more(); i++) {
        if (read(0, &ch, 1) != 1) return 0;
        if (ch >= '@' && ch <= '~') {
            if (*seq == '<')
                return ch == 'M' || ch == 'm' ? mouse_report(k, seq + 1, ch == 'm') : 0;
            int param = atoi(seq);
            const char *m = strchr(seq, ';');
            int mod = m ? atoi(m + 1) - 1 : 0;
            k->shift = mod & 1;
            k->ctrl = mod & 4;
            /* CSI modifiers use bit 3 for Super (Command on macOS). */
            if (mod >= 0 && (mod & 8)) {
                if (ch == 'A' || ch == 'B') {
                    k->ctrl = 1;
                    return ch == 'A' ? KEY_HOME : KEY_END;
                }
                if (ch == 'D' || ch == 'C') {
                    if (mod & 2) return ch == 'D' ? KEY_BACK : KEY_FORWARD;
                    return ch == 'D' ? KEY_LINE_START : KEY_LINE_END;
                }
                if (ch == 'u' && param == 127) return 21;
            }
            if (mod >= 0 && (mod & 2)) {
                if (ch == 'u' && param == 127) {
                    k->ctrl = 1;
                    return 8;
                }
                if (ch == '~' && param == 3) k->ctrl = 1;
#ifdef __APPLE__
                if (ch == 'D' || ch == 'C') {
                    k->ctrl = 1;
                    return ch == 'D' ? KEY_LEFT : KEY_RIGHT;
                }
#endif
            }
            switch (ch) {
            case 'u':
                if ((param == 'p' || param == 'P') && k->ctrl && k->shift) return 16;
                return param == 13 && k->ctrl ? KEY_LINK : 0;
            case 'A':
                return KEY_UP;
            case 'B':
                return KEY_DOWN;
            case 'C':
                return mod & 2 ? KEY_FORWARD : KEY_RIGHT;
            case 'D':
                return mod & 2 ? KEY_BACK : KEY_LEFT;
            case 'H':
                return KEY_HOME;
            case 'F':
                return KEY_END;
            case 'Z':
                k->shift = 1;
                return 9;
            case 'P':
                return KEY_TREE;
            case 'Q':
                return KEY_MODE;
            case 'R':
                return KEY_NEXT;
            case 'S':
                return KEY_NUMBERS;
            case '~':
                switch (param) {
                case 1:
                    return KEY_HOME;
                case 3:
                    return KEY_DELETE;
                case 4:
                    return KEY_END;
                case 5:
                    return KEY_PAGE_UP;
                case 6:
                    return KEY_PAGE_DOWN;
                case 11:
                    return KEY_TREE;
                case 12:
                    return KEY_MODE;
                case 13:
                    return KEY_NEXT;
                case 14:
                    return KEY_NUMBERS;
                case 15:
                    return KEY_REFRESH;
                case 17:
                    return KEY_SAVE_AS;
                case 18:
                    return KEY_VIM;
                case 19:
                    return KEY_LINK;
                case 20:
                    return KEY_TAB_PREV;
                case 21:
                    return KEY_TAB_NEXT;
                case 23:
                    return KEY_BACK;
                case 24:
                    return KEY_FORWARD;
                case 27:
                    if (!strcmp(seq, "27;6;112") || !strcmp(seq, "27;6;80")) return 16;
                    return !strcmp(seq, "27;5;13") ? KEY_LINK : 0;
                case 200:
                    return pasted(k);
                }
            }
            return 0;
        }
        seq[i] = ch;
    }
    return 0;
}

int term_read(Key *k, intptr_t event, intptr_t disk, intptr_t tree, intptr_t syntax, intptr_t chart,
              unsigned long long deadline)
{
    while (!stopped) {
        *k = (Key){0};
        if (resized) {
            resized = 0;
            k->code = KEY_SIZE;
            return 1;
        }
        if (deadline || event != -1 || disk != -1 || tree != -1 || syntax != -1 || chart != -1) {
            struct pollfd fds[] = {{0, POLLIN, 0},           {(int)event, POLLIN, 0},
                                   {(int)disk, POLLIN, 0},   {(int)tree, POLLIN, 0},
                                   {(int)syntax, POLLIN, 0}, {(int)chart, POLLIN, 0}};
            int ready = poll(fds, 6, wait_ms(deadline));
            if (!ready) {
                k->code = KEY_SCROLL;
                return 1;
            }
            if (ready < 0) {
                if (errno == EINTR) continue;
                return 0;
            }
            if (fds[1].revents) {
                k->code = KEY_READY;
                return 1;
            }
            if (!fds[0].revents && fds[5].revents) {
                k->code = KEY_CHART;
                return 1;
            }
            if (!fds[0].revents && fds[4].revents) {
                k->code = KEY_HIGHLIGHT;
                return 1;
            }
            if (!fds[0].revents && fds[3].revents) {
                k->code = KEY_TREE_READY;
                return 1;
            }
            if (!fds[0].revents && fds[2].revents) {
                k->code = KEY_DISK;
                return 1;
            }
        }
        unsigned char c;
        ssize_t bytes = read(0, &c, 1);
        if (bytes != 1) {
            if (bytes < 0 && errno == EINTR) continue;
            return 0;
        }
        if (apc.until && term_ticks() < apc.until) {
            if (graphics_byte(c)) {
                k->code = KEY_GRAPHICS;
                return 1;
            }
            continue;
        }
        apc.until = 0;
        if (c == 27) {
            k->code = sequence(k);
            if (k->code) return 1;
            continue;
        }
        if (c < 32 || c == 127)
            k->code = c == 127 ? 8 : c;
        else {
            k->code = KEY_TEXT;
            k->text[0] = (char)c;
            int len = c < 128 ? 1 : c < 224 ? 2 : c < 240 ? 3 : 4;
            for (int i = 1; i < len; i++)
                if (read(0, k->text + i, 1) != 1) return 0;
        }
        return 1;
    }
    return 0;
}
#endif

int term_document(xie_buffer *bytes)
{
#ifdef _WIN32
    DWORD type = GetFileType(GetStdHandle(STD_INPUT_HANDLE));
    if (type != FILE_TYPE_DISK && type != FILE_TYPE_PIPE) return 0;
    if (_setmode(_fileno(stdin), _O_BINARY) == -1) return -1;
#else
    struct stat info;
    if (fstat(0, &info) || (!S_ISREG(info.st_mode) && !S_ISFIFO(info.st_mode))) return 0;
#endif
    /* Stop at EOF before attaching the terminal. No bytes from this stream
       are interpreted as keystrokes, including pasted escape sequences. */
    char chunk[16384];
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, stdin)))
        if (xie_buf_insert(bytes, bytes->len, chunk, n)) return -1;
    return ferror(stdin) ? -1 : 1;
}

const char *term_multiplexer(void)
{
    const char *term = getenv("TERM");
    if (getenv("TMUX") || (term && !strncmp(term, "tmux", 4))) return " tmux: text ";
    if (getenv("STY") || (term && !strncmp(term, "screen", 6))) return " screen: text ";
    return NULL;
}

int term_probe_graphics(void)
{
#ifdef _WIN32
    /* The console adapter reads INPUT_RECORD events, not a VT reply stream. */
    return 0;
#else
    const char *term = getenv("TERM");
    if (!term || !*term || !strcmp(term, "dumb") || !strcmp(term, "linux") || term_multiplexer())
        return 0;
    static const char probe[] = "\033_Gi=31,s=1,v=1,a=q,t=d,f=24;AAAA\033\\";
    return term_write(probe, sizeof probe - 1);
#endif
}

int term_start(void)
{
    static const char enter[] = "\033[?1049h\033[?7l\033[2J\033[H"
#ifndef _WIN32
                                "\033[?2004h\033[?1002h\033[?1006h"
#endif
        ;
    if (!raw()) return 0;
    if (term_write(enter, sizeof enter - 1)) return 1;
    term_end();
    return 0;
}

void term_end(void)
{
    static const char leave[] =
#ifndef _WIN32
        "\033[?1006l\033[?1002l\033[?2004l"
#endif
        "\033[0m\033[?25h\033[?7h\033[?1049l";
    term_write(leave, sizeof leave - 1);
    restore();
}
