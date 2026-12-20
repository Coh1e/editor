#if defined(__APPLE__)
#include <util.h>
#else
#include <pty.h>
#endif
#include <poll.h>
#include <dirent.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <sys/stat.h>
#ifdef __linux__
#include <sys/vfs.h>
#endif
#include <sys/ioctl.h>
#include <unistd.h>

static int master;
static char **runner;
static int runner_count;

/* The PTY child must use the same emulator and options as the test process. */
static void run_app(const char *app, const char **args)
{
    size_t count = 0;
    while (args[count]) ++count;
    char **cmd = calloc(runner_count + count + 2, sizeof(*cmd));
    if (!cmd) _exit(127);
    for (int i = 0; i < runner_count; ++i) cmd[i] = runner[i];
    cmd[runner_count] = (char *)app;
    for (size_t i = 0; i < count; ++i) cmd[runner_count + 1 + i] = (char *)args[i];
    execvp(cmd[0], cmd);
    _exit(127);
}

static pid_t launch(const char *app, const char *root, const char *file, struct winsize *size)
{
    pid_t pid = forkpty(&master, NULL, NULL, size);
    if (!pid) {
        if (file)
            run_app(app, (const char *[]){"--root", root, file, NULL});
        else
            run_app(app, (const char *[]){root, NULL});
        _exit(127);
    }
    return pid;
}

static int states(const char *config, int cleanup)
{
    DIR *dir = opendir(config);
    if (!dir) return -1;
    int n = 0;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        const char *name = entry->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..") || !strcmp(name, "config.toml") ||
            !strcmp(name, "math.txt") || !strcmp(name, "tables.txt"))
            continue;
        if (strncmp(name, "session-", 8) || strlen(name) != 28 || strcmp(name + 24, ".bin")) {
            n = -1;
            break;
        }
        if (cleanup && unlinkat(dirfd(dir), name, 0)) {
            n = -1;
            break;
        }
        n++;
    }
    closedir(dir);
    return n;
}

static int receive(const char *want)
{
    char bytes[65536] = {0};
    size_t end = 0;
    struct pollfd fd = {master, POLLIN, 0};
    while (end + 1 < sizeof bytes && poll(&fd, 1, 3000) == 1) {
        ssize_t n = read(master, bytes + end, sizeof bytes - end - 1);
        if (n < 1) break;
        end += (size_t)n;
        bytes[end] = 0;
        if (strstr(bytes, want)) return 1;
    }
    fprintf(stderr, "Missing %s in %zu bytes\n", want, end);
    /* Keep the final frame readable without emitting terminal controls in CI. */
    for (size_t i = end > 3000 ? end - 3000 : 0; i < end; i++)
        fputc((unsigned char)bytes[i] < 32 ? '.' : bytes[i], stderr);
    fputc('\n', stderr);
    return 0;
}

static int send_keys(const char *s)
{
    return write(master, s, strlen(s)) == (ssize_t)strlen(s);
}

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                     \
            goto fail;                                                                             \
        }                                                                                          \
    } while (0)

int main(int argc, char **argv)
{
    char dir[] = "tui-pty-XXXXXX", sub[80], name[96], source[96], picture[96];
    if (argc < 2 || !mkdtemp(dir)) return 1;
    runner = argv + 2;
    runner_count = argc - 2;
    snprintf(sub, sizeof sub, "%s/sub", dir);
    snprintf(name, sizeof name, "%s/home.md", dir);
    snprintf(source, sizeof source, "%s/live.md", sub);
    snprintf(picture, sizeof picture, "%s/swatch.bmp", dir);
    char extra[128];
    snprintf(extra, sizeof extra, "%s/另 存.md", dir);
    if (mkdir(sub, 0700)) return 1;
    int manual = 0;
#ifdef __linux__
    struct statfs fs;
    manual = !statfs(dir, &fs) && fs.f_type == 0x01021997;
#endif
    struct winsize size = {.ws_col = 88, .ws_row = 16};
    char config[] = "tui-state-XXXXXX", theme[64], math[64], tables[64];
    if (!mkdtemp(config) || setenv("XIE_TUI_CONFIG", config, 1) || unsetenv("XIE_REMOTE_IMAGES"))
        return 1;
    snprintf(theme, sizeof theme, "%s/config.toml", config);
    snprintf(math, sizeof math, "%s/math.txt", config);
    snprintf(tables, sizeof tables, "%s/tables.txt", config);
    pid_t pid = 0;
    FILE *settings = fopen(theme, "wbx");
    CHECK(settings && fputs("use_hybrid_by_default = false\n", settings) >= 0 && !fclose(settings));
    static const char stream[] = "\xef\xbb\xbf# piped-中文\r\nline-two\r\n";
    int ends[2], result;
    CHECK(!pipe(ends) && write(ends[1], stream, sizeof stream - 1) == sizeof stream - 1);
    close(ends[1]);
    pid = forkpty(&master, NULL, NULL, &size);
    if (!pid) {
        if (dup2(ends[0], 0) < 0) _exit(126);
        close(ends[0]);
        run_app(argv[1], (const char *[]){"--source", NULL});
        _exit(127);
    }
    close(ends[0]);
    CHECK(pid > 0 && receive("<stdin>"));
    CHECK(send_keys("\033OQ") && receive("piped-中文"));
    CHECK(send_keys("i") && receive("[1/1] Source"));
    CHECK(send_keys("\033:q!\r") && receive("Preview"));
    CHECK(send_keys("I") && receive("[1/1] Hybrid"));
    CHECK(send_keys("\033[1;9A\005-tail") && receive("中文-tail"));
    CHECK(send_keys("\001start-") && receive("start-# piped"));
    CHECK(send_keys("\001\033[1;6Fone two\027three") && receive("one three"));
    CHECK(send_keys("\033b\033dlast") && receive("one last"));
    CHECK(send_keys("\033\177next") && receive("one next"));
    CHECK(send_keys("\033[1;9D\033f\033[3;3~final") && receive("one final"));
    CHECK(send_keys("\033[127;9uclean\rtail") && receive("tail"));
    CHECK(send_keys("\033[1;9Afirst-") && receive("first-clean"));
    CHECK(send_keys("\033[1;9B-end") && receive("tail-end"));
    CHECK(send_keys("\033[1;9D\033[127;3u") && receive("first-cleantail-end"));
    CHECK(send_keys("\033:q!\r") && receive("Preview"));
    CHECK(send_keys("i\023") && receive("Save as"));
    CHECK(send_keys(source) && send_keys("\r") && receive("Saved"));
    CHECK(send_keys("\033:wq ") && send_keys(source) && send_keys("\r") && receive("Save failed"));
    CHECK(send_keys("\033:w ") && send_keys(name) && send_keys("\r") && receive("Saved"));
    CHECK(send_keys("\033:x\r") && receive("Preview"));
    CHECK(send_keys("i\033:wq ") && send_keys(source) && send_keys("\r") && receive("Save failed"));
    CHECK(send_keys("\033:wq ") && send_keys(extra) && send_keys("\r") && receive("Preview"));
    CHECK(send_keys("\021") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &result, 0) == pid);
    pid = 0;
    close(master);
    CHECK(WIFEXITED(result) && !WEXITSTATUS(result) && !states(config, 0));
    FILE *copy = fopen(source, "rb");
    char saved[sizeof stream];
    CHECK(copy && fread(saved, 1, sizeof saved, copy) == sizeof stream - 1 && !fclose(copy));
    CHECK(!memcmp(saved, stream, sizeof stream - 1));
    copy = fopen(extra, "rb");
    CHECK(copy && fread(saved, 1, sizeof saved, copy) == sizeof stream - 1 && !fclose(copy));
    CHECK(!memcmp(saved, stream, sizeof stream - 1) && !remove(extra) && !remove(name));
    CHECK(!remove(theme));
    FILE *home = fopen(name, "wbx");
    CHECK(home && fputs("tree-home", home) >= 0 && !fclose(home));
    pid = launch(argv[1], dir, source, &size);
    CHECK(pid > 0 && receive("piped-中文"));
    CHECK(send_keys("\005") && receive("* live.md"));
    /* Wheel over the other pane must leave F1 toggling from the original focus. */
    CHECK(send_keys("\033[<65;50;4M\033OP") && receive("[1/1] Hybrid"));
    CHECK(send_keys("\033[<64;3;4M\033OP") && receive("Enter Open"));
    CHECK(send_keys("/\t.md") && receive("Paths [2/2 hits]"));
    CHECK(send_keys("\033") && receive("Enter Open"));
    CHECK(send_keys("c") && receive("Theme < Terminal >"));
    CHECK(send_keys("jc") && receive("Enter Open"));
    /* A single g must leave the last file selected, including after interruption. */
    CHECK(send_keys("GgGg\r") && receive("tree-home"));
    CHECK(send_keys("\033OP\024\t.md") && receive("Paths [2/2 hits]"));
    CHECK(send_keys("\016\r") && receive("piped-中文"));
    CHECK(send_keys("\027") && receive("tree-home"));
    CHECK(send_keys("\024\t.md") && receive("Paths [2/2 hits]"));
    CHECK(send_keys("\016\020\r") && receive("tree-home"));
    CHECK(send_keys("\033[112;6u") && receive("Tabs [1/1]"));
    CHECK(send_keys("\003\033OP") && receive("Enter Open"));
    CHECK(send_keys("ggj"
                    "t") &&
          receive("piped-中文"));
    CHECK(send_keys("\033[112;6u") && receive("Tabs [2/2]"));
    CHECK(send_keys("\003draft\033OP") && receive("Enter Open"));
    CHECK(send_keys("q") && receive("Unsaved:"));
    CHECK(send_keys("\033") && receive("draft"));
    CHECK(send_keys("\032\033OP") && receive("Enter Open"));
    CHECK(send_keys("q") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &result, 0) == pid);
    pid = 0;
    close(master);
    CHECK(WIFEXITED(result) && !WEXITSTATUS(result) && !remove(source) && !remove(name));
    pid = launch(argv[1], dir, name, &size);
    CHECK(pid > 0 && receive("[1/1] Hybrid"));
    CHECK(send_keys("\033[200~001. root\n  12) [ ] 中文\nend\033[201~") && receive("[ ] 中文"));
    CHECK(send_keys("\033[<0;10;2M\033[<0;10;2m") && receive("[x] 中文"));
    CHECK(send_keys("\023") && receive("Saved"));
    CHECK(send_keys("\021") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &result, 0) == pid && WIFEXITED(result) && !WEXITSTATUS(result));
    pid = 0;
    close(master);
    static const char checked[] = "001. root\n  12) [x] 中文\nend";
    char ordered[sizeof checked];
    copy = fopen(name, "rb");
    CHECK(copy && fread(ordered, 1, sizeof ordered, copy) == sizeof checked - 1 && !fclose(copy));
    CHECK(!memcmp(ordered, checked, sizeof checked - 1) && !remove(name));
    pid = launch(argv[1], dir, name, &size);
    if (pid < 0) return 1;
    CHECK(receive("\033[?1002h"));
    struct termios raw, after;
    CHECK(!tcgetattr(master, &raw) && !(raw.c_lflag & ICANON));
    CHECK(send_keys("\033[200~top\nb\nc\nd\ne\nf\ng\nh\ni\nj\nk\nl\nm\nn\no\np\nbottom\033[201~") &&
          receive("Hybrid  L17 "));
    CHECK(send_keys("\033[<64;4;8M") && receive("top"));
    CHECK(send_keys("\033[<65;4;8M") && receive("bottom"));
    CHECK(send_keys("\033[<0;9;15M\033[<32;3;1M") && receive("Hybrid  L1 "));
    CHECK(send_keys("\033[<32;9;15M") && receive("Hybrid  L17 "));
    CHECK(send_keys("\033[<0;9;15m\032") && receive("[1/1] Hybrid"));
    CHECK(send_keys("\033[200~a\nb\nc\nd\ne\nf\ng\nh\nhit\nj\nk\nl\nm\nn\no\np\nq\033[201~") &&
          receive("Hybrid  L17 "));
    CHECK(send_keys("\024hit") && receive("home.md  x1  L9"));
    CHECK(send_keys("\r") && receive("\033[8;6H\033[?25h"));
    CHECK(send_keys("\032") && receive("[1/1] Hybrid"));
    CHECK(send_keys("\033[200~|A|B|\n|---|---|\n|one|two|\033[201~") && receive("one|two"));
    CHECK(send_keys("\022") && receive("Cell 2,2"));
    CHECK(send_keys("cancel\033") && receive("one|two"));
    CHECK(send_keys("\033OQ\033OQ") && receive("Preview"));
    CHECK(send_keys("i") && receive("Cell 2,2"));
    CHECK(send_keys("draft\r") && receive("one|draft"));
    CHECK(send_keys("\033:q!\r") && receive("Preview"));
    CHECK(send_keys("\033OQ") && receive("one|two"));
    CHECK(send_keys("\022") && receive("Cell 2,2"));
    CHECK(send_keys("\007") && receive("Cell 2,3"));
    CHECK(send_keys("\014\016") && receive("Cell 3,3"));
    CHECK(send_keys("\004") && receive("Cell 2,3"));
    CHECK(send_keys("\013") && receive("Cell 2,2"));
    CHECK(send_keys("new\033[Z") && receive("Cell 2,1"));
    CHECK(send_keys("中文\r") && receive("中文|new"));
    CHECK(send_keys("\032") && receive("one|two"));
    CHECK(send_keys("\032") && receive("[1/1] Hybrid"));
    CHECK(send_keys("\033[200~- [ ] task\nend\033[201~") && receive("[ ] "));
    CHECK(send_keys("\033[<0;6;2M\033[<32;4;1M\033[<0;4;1m\001\003"));
    CHECK(receive("\033]52;c;LSBbIF0gdGFzawplbmQ=\a"));
    CHECK(send_keys("\033[<0;6;2M\033[<0;6;2m") && receive("[ ] "));
    CHECK(send_keys("\033[<0;4;1M\033[<0;4;1m") && receive("[x] "));
    CHECK(send_keys("\032") && receive("- [ ] task"));
    CHECK(send_keys("\032") && receive("Hybrid"));
    CHECK(
        send_keys(
            "\033[200~A[中文](hidden.md)bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbtail\033[201~") &&
        receive("tail"));
    size.ws_col = 52;
    CHECK(!ioctl(master, TIOCSWINSZ, &size) && receive("Hybrid"));
    CHECK(send_keys("\033OQ\033OQ") && receive("Preview"));
    /* The projected link takes four cells. The first row fills exactly
       48 columns. Drag backwards, release and send a stray move. */
    CHECK(send_keys("\033[<0;7;2M\033[<32;3;1M\033[<0;3;1m\033[<32;5;1M\003"));
    CHECK(receive(
        "\033]52;c;QVvkuK3mloddKGhpZGRlbi5tZCliYmJiYmJiYmJiYmJiYmJiYmJiYmJiYmJiYmJiYmJiYmJiYmJiYmJiYmJidGFpbA==\a"));
    CHECK(send_keys("i\032") && receive("Hybrid"));
    size.ws_col = 88;
    CHECK(!ioctl(master, TIOCSWINSZ, &size) && receive("Hybrid"));
    CHECK(send_keys("\033[200~paste\021d\033[201~") && receive("paste?d"));
    CHECK(send_keys("\032") && receive("Hybrid"));
    CHECK(send_keys("\023") && receive("Saved"));
    CHECK(send_keys("\033OQ\033OQ") && receive("Preview"));
    CHECK(send_keys("iread-back\033:w\r") && receive("Saved"));
    CHECK(send_keys("\001discard\033:q!\r") && receive("Preview"));
    CHECK(send_keys("I") && receive("read-back"));
    CHECK(send_keys("\001\010\033:wq\r") && receive("Preview"));
    CHECK(send_keys("i") && receive("Hybrid"));
    CHECK(send_keys("\033OP") && receive("* home.md"));
    CHECK(send_keys("\033OP") && receive("[1/1] Hybrid"));
    CHECK(send_keys("\033OP") && receive("Enter Open"));
    FILE *candidate = fopen(source, "wbx");
    CHECK(candidate && fputs("linked-note-body", candidate) >= 0 && !fclose(candidate));

    if (manual) CHECK(send_keys("\033[15~"));
    CHECK(receive("+ sub"));
    CHECK(send_keys("r\033[<64;66;2M\033[<0;66;2M\033[<0;66;2m") && receive("live.md"));
    CHECK(send_keys("\033[<0;66;3M") && receive("linked-note-body"));
    /* A queued wide frame can contain the same text. Wait for the new last row. */
    size.ws_col = 20;
    size.ws_row = 17;
    CHECK(!ioctl(master, TIOCSWINSZ, &size) && receive("\033[17;1H"));
    size.ws_row = 16;
    size.ws_col = 88;
    CHECK(!ioctl(master, TIOCSWINSZ, &size) && receive("\033[2;65H"));
    CHECK(send_keys("\033[<0;4;2M!\033[<0;4;2m") && receive("l!inked-note-body"));
    CHECK(send_keys("\032") && receive("linked-note-body"));
    CHECK(send_keys("\005\027") && receive("[1/1] Hybrid"));
    CHECK(send_keys("[[li") && receive("> live"));
    CHECK(send_keys("\t") && receive("live]]"));
    CHECK(send_keys("\033[D\033[19~") && receive("linked-note-body"));
    CHECK(send_keys("\024[[live") && receive("home.md  x1"));
    CHECK(send_keys("\003") && receive("linked-note-body"));
    CHECK(send_keys("\027") && receive("live]]"));
    CHECK(send_keys("\033[13;5u") && receive("linked-note-body"));
    CHECK(send_keys("\027") && receive("live]]"));
    CHECK(send_keys("\033[F\rbelow") && receive("below"));
    CHECK(send_keys("\033[<16;5;1M\033[<16;5;1m") && receive("linked-note-body"));
    CHECK(send_keys("\033[18~\017") && receive("below"));
    CHECK(send_keys("\t") && receive("linked-note-body"));
    CHECK(send_keys("\033[18~\027") && receive("below"));
    CHECK(send_keys("\033[18~i\001start-") && receive("start-below"));
    CHECK(send_keys("\005 word") && receive("start-below word"));
    CHECK(send_keys("\027end") && receive("start-below end"));
    CHECK(send_keys("\033[18~") && receive("Hybrid"));
    CHECK(send_keys("\001eq $x^2+\\alpha$") && receive("alpha"));
    CHECK(send_keys("\033OQ\033OQ") && receive("x²+α"));
    CHECK(send_keys("\033OQ") && receive("alpha"));
    CHECK(send_keys("\001$$\\frac{a^2}{b_1}$$") && receive("b_1"));
    CHECK(send_keys("\033OQ\033OQ") && receive("────"));
    CHECK(send_keys("\033OQ") && receive("frac"));
    CHECK(send_keys("\001$$\\begin{bmatrix}1&2\\\\3&4\\end{bmatrix}$$") && receive("end{bmatrix}"));
    CHECK(send_keys("\033OQ\033OQ") && receive("⎡ 1  2 ⎤"));
    CHECK(send_keys("\033OQ") && receive("begin{bmatrix}"));
    CHECK(send_keys("\001~~~c\rint v;\r~~~") && receive("\033[38;5;81mint"));
    CHECK(send_keys("\033OQ\033OQ") && receive("└─"));
    CHECK(send_keys("\033OQ") && receive("~~~c"));
    CHECK(send_keys("\001$\\oops{1}$") && receive("oops"));
    CHECK(send_keys("\033OQ\033OQ") && receive("Math source"));
    CHECK(send_keys("\033OQ") && receive("Hybrid"));
    CHECK(!remove(source));
    CHECK(send_keys("\001# 中文\rtext") && receive("text"));
    CHECK(send_keys("\033OQ\033OQ") && receive("\033[1;4;36m█ "));
    CHECK(send_keys("\033OQ") && receive("Hybrid"));
    CHECK(send_keys("\017sub\r") && receive("Files"));
    CHECK(send_keys("\003") && receive("text"));
    CHECK(send_keys("\017..\r") && receive("Files"));
    CHECK(send_keys("\003") && receive("text"));
    size.ws_row = 10;
    size.ws_col = 52;
    CHECK(!ioctl(master, TIOCSWINSZ, &size) && receive("\033[10;1H"));
    CHECK(send_keys("\017") && receive("Open:"));
    CHECK(send_keys("\003\016") && receive("2/2"));
    CHECK(send_keys("draft") && receive("draft"));
    CHECK(send_keys("\033[<0;3;1M\033[<0;3;1m") && receive("[1/2]"));
    CHECK(send_keys("\033[<0;47;1M\033[<0;47;1m") && receive("[2/2] Unsaved"));
    CHECK(send_keys("\003") && receive("[1/2]"));
    CHECK(send_keys("\033[<65;2;1M") && receive("draft"));
    CHECK(send_keys("\033[20~") && receive("1/2"));
    CHECK(send_keys("\033[23~") && receive("2/2"));
    CHECK(send_keys("\021") && receive("Unsaved"));
    CHECK(send_keys("d") && receive("Unsaved"));
    CHECK(send_keys("\003") && receive("draft"));
    CHECK(send_keys("\033OQ\033OQ") && receive("Preview"));
    CHECK(send_keys("T") && receive("Tabs [2/2]"));
    CHECK(send_keys("k") && receive("Tabs [1/2]"));
    CHECK(send_keys("j") && receive("Tabs [2/2]"));
    CHECK(send_keys("kx") && receive("[1/2] Unsaved"));
    CHECK(send_keys("\003") && receive("draft"));
    CHECK(send_keys("\016") && receive("[3/3] Hybrid"));
    CHECK(send_keys("\033OQ\033OQ") && receive("Preview"));
    CHECK(send_keys("\033[23~") && receive("[2/3]"));
    CHECK(send_keys("\x60") && receive("[3/3]"));
    CHECK(send_keys("T") && receive("Tabs [3/3]"));
    CHECK(send_keys("x") && receive("Tabs [2/2]"));
    CHECK(send_keys("k") && receive("Tabs [1/2]"));
    CHECK(send_keys("T") && receive("draft"));
    CHECK(send_keys("T") && receive("Tabs [2/2]"));
    CHECK(send_keys("T") && receive("Preview"));
    CHECK(send_keys("T/x") && receive("Tabs [0/0] x"));
    CHECK(send_keys("\003i") && receive("Hybrid"));
    CHECK(send_keys("\033[112;6u") && receive("Tabs [2/2]"));
    CHECK(send_keys("\003") && receive("draft"));
    CHECK(send_keys("\033OQ") && receive("Source"));
    CHECK(send_keys("\027") && receive("Unsaved"));
    CHECK(send_keys("d") && receive("text"));
    CHECK(send_keys("\033OQ") && receive("Source"));
    CHECK(send_keys("\033OQ") && receive("Preview"));
    CHECK(send_keys("?") && receive("Help [1/"));
    CHECK(send_keys("backlinks") && receive("Help [1/1] backlinks"));
    CHECK(send_keys("?") && receive("Preview  L2"));
    CHECK(send_keys("c") && receive("Theme < Terminal >"));
    CHECK(send_keys("c") && receive("Preview  L2"));
    CHECK(send_keys("H") && receive("* home.md"));
    CHECK(send_keys("]") && receive("\033[2;27H"));
    CHECK(send_keys("[") && receive("\033[2;29H"));
    CHECK(send_keys("H") && receive("Preview  L2"));
    CHECK(send_keys("T") && receive("Tabs [1/1]"));
    CHECK(send_keys("zzzzz") && receive("Tabs [0/0] zzzzz"));
    CHECK(send_keys("\003") && receive("Preview  L2"));
    CHECK(send_keys("Vgg") && receive("LINES L1"));
    CHECK(send_keys("y") && receive("\033]52;c;IyDkuK3mlocKdGV4dA==\a"));
    CHECK(send_keys("yy") && receive("\033]52;c;IyDkuK3mlocK\a"));
    CHECK(send_keys("Gyy") && receive("\033]52;c;dGV4dA==\a"));
    CHECK(send_keys("\026") && receive("Read only"));
    CHECK(send_keys("I\032\001temporary") && receive("temporary"));
    CHECK(send_keys("\033:q\r") && receive("Unsaved changes"));
    CHECK(send_keys("\033:q!\r") && receive("Preview  L2"));
    CHECK(send_keys("I") && receive("Esc Commands"));
    CHECK(send_keys("\033:q\r") && receive("Preview  L2"));
    CHECK(send_keys("i") && receive("Hybrid"));
    CHECK(send_keys("\026") && receive("texttext"));
    CHECK(send_keys("\032") && receive("Hybrid"));
    CHECK(send_keys("\033[1;5H\033[1;6F\030") && receive("\033]52;c;IyDkuK3mlocKdGV4dA==\a"));
    CHECK(send_keys("\032") && receive("text"));
    CHECK(send_keys("\033OQ") && receive("Source"));
    CHECK(send_keys("\033OQ") && receive("Preview"));
    CHECK(send_keys("\020") && receive("Quick scanning"));
    CHECK(send_keys("\003") && receive("Preview  L2"));
    CHECK(send_keys("\002") && receive(manual ? "Watch limited: F5" : "Backlinks [0/0]"));
    FILE *link = fopen(source, "wbx");
    CHECK(link && fputs("fresh [[home]]", link) >= 0 && !fclose(link));
    if (manual) CHECK(send_keys("\033[15~"));
    CHECK(receive("fresh"));
    CHECK(!remove(source));
    if (manual) CHECK(send_keys("\033[15~"));
    CHECK(receive("Backlinks [0/0]"));
    CHECK(send_keys("\t") && receive("Links"));
    CHECK(send_keys("\t") && receive("Graph"));
    CHECK(send_keys("\003") && receive("Preview  L2"));
    CHECK(send_keys("/text") && receive("home.md  x1"));
    CHECK(send_keys("\033OQ") && receive("[1/1 hits] aA Full"));
    CHECK(send_keys("\033[C") && receive(" L2  text"));
    CHECK(send_keys("\033[D") && receive("home.md  x1"));
    CHECK(send_keys("\033OQ") && receive("[1/1 hits] aA Snippet"));
    CHECK(send_keys("\033[C") && receive(" L2  text"));
    CHECK(send_keys("\033[D") && receive("home.md  x1"));
    CHECK(send_keys("\033[<0;3;1M\033[<0;3;1m") && receive("Preview  L2"));
    CHECK(send_keys("/text") && receive("home.md  x1"));
    CHECK(send_keys("\t") && receive("Paths [0/0 hits]"));
    CHECK(send_keys("\003") && receive("Preview  L2"));
    CHECK(send_keys("\005") && receive("Files"));
    CHECK(send_keys("\003") && receive("Preview  L2"));
    CHECK(send_keys("\007") && receive("Outline"));
    CHECK(send_keys("\t") && receive("Anchors"));
    CHECK(send_keys("无") && receive("No matches"));
    CHECK(send_keys("\177\r") && receive("Preview  L1"));
    CHECK(send_keys("!") && receive("Read only"));
    CHECK(send_keys(": -1\r") && receive("Invalid line"));
    CHECK(send_keys("\014") && receive("Line:"));
    CHECK(send_keys("1\r") && receive("Preview  L1"));
    CHECK(send_keys("\006") && receive("Find:"));
    CHECK(send_keys("text\r") && receive("Preview  L2"));
    CHECK(send_keys("\006t\r") && receive("\033[27;30;103mt"));
    CHECK(send_keys("n") && receive("\033[7mt"));
    CHECK(send_keys("N") && receive("\033[27;30;103mt"));
    CHECK(send_keys("\033") && receive("text"));
    CHECK(send_keys("n") && receive("\033[27;30;103mt"));
    CHECK(send_keys("\033") && receive("text"));
    CHECK(send_keys("\033OQ") && receive("Hybrid"));
    CHECK(send_keys("\023") && receive("Saved"));
    FILE *remote = fopen(name, "rb");
    CHECK(remote);
    char first[64] = {0};
    size_t original = fread(first, 1, sizeof first, remote);
    fclose(remote);
    CHECK(original == strlen("# 中文\ntext") && !memcmp(first, "# 中文\ntext", original));
    remote = fopen(source, "wbx");
    CHECK(remote &&
          fputs("<details><summary>More</summary>\nsecret\n</details>\nend", remote) >= 0 &&
          !fclose(remote) && !rename(source, name));
    if (manual) CHECK(send_keys("\033[15~"));
    CHECK(receive("More"));
    CHECK(send_keys("\033OQ") && receive("Source"));
    CHECK(send_keys("\033OQ") && receive("▸"));
    CHECK(send_keys("\r") && receive("secret"));
    CHECK(send_keys("\033[<0;6;1M") && receive("▸"));
    remote = fopen(source, "wbx");
    CHECK(remote && fputs("[jump](#target)\nbody\n# Target", remote) >= 0 && !fclose(remote) &&
          !rename(source, name));
    if (manual) CHECK(send_keys("\033[15~"));
    CHECK(receive("jump"));
    CHECK(send_keys("\033[<0;4;1M\033[<32;6;1M\033[<0;4;1m\003") && receive("\033]52;"));
    CHECK(send_keys("\033[<0;4;1M\033[<0;4;1m") && receive("Preview  L3 100%"));
    CHECK(send_keys("gg") && receive("Preview  L1 0%"));
    remote = fopen(source, "wbx");
    CHECK(remote && fputs("![absent](missing-image.png)\nend", remote) >= 0 && !fclose(remote) &&
          !rename(source, name));
    if (manual) CHECK(send_keys("\033[15~"));
    CHECK(receive("Image failed"));
    CHECK(send_keys("\033[19~") && receive("Cannot open image"));
    remote = fopen(source, "wbx");
    CHECK(
        remote &&
        fputs(
            "<table><tr><th>A</th><th>B</th></tr><tr><td>甲<br>乙</td><td>done</td></tr></table>\nend",
            remote) >= 0 &&
        !fclose(remote) && !rename(source, name));
    if (manual) CHECK(send_keys("\033[15~"));
    CHECK(receive("┼"));
    CHECK(send_keys("\r") && receive("Table 1/2"));
    CHECK(send_keys("\033[<0;1;1M\033[<0;1;1m") && receive("Preview"));
    CHECK(send_keys("\033OQ") && receive("Hybrid"));
    remote = fopen(source, "wbx");
    CHECK(
        remote &&
        fputs(
            "|任务|状态|\n|:---|---:|\n|[[sub/live.md|周末]]|done|\n"
            "|abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789|two|\n"
            "|three|3|\n|four|4|\n|five|5|\n|six|6|\n|seven|7|\n|eight|8|\n|nine|9|\n|last|finish|",
            remote) >= 0 &&
        !fclose(remote) && !rename(source, name));
    if (manual) CHECK(send_keys("\033[15~"));
    CHECK(receive("live.md"));
    CHECK(send_keys("\033OQ") && receive("Source"));
    CHECK(send_keys("\033OQ") && receive("┼"));
    CHECK(send_keys("\r") && receive("Table 1/10"));
    size.ws_col = 32;
    CHECK(!ioctl(master, TIOCSWINSZ, &size) && receive("x0/43"));
    CHECK(send_keys("L") && receive("x16/43"));
    CHECK(send_keys("l") && receive("x43/43"));
    CHECK(send_keys("H") && receive("x27/43"));
    CHECK(send_keys("h") && receive("x0/43"));
    CHECK(send_keys("\033[<69;4;2M") && receive("x43/43"));
    CHECK(send_keys("\033[<68;4;2M") && receive("x0/43"));
    size.ws_col = 52;
    CHECK(!ioctl(master, TIOCSWINSZ, &size) && receive("x0/23"));
    CHECK(send_keys("G") && receive("Table 4/10"));
    CHECK(send_keys("$") && receive("finish"));
    CHECK(send_keys("gg") && receive("Table 1/10"));
    CHECK(send_keys("q") && receive("Preview"));
    remote = fopen(source, "wbx");
    CHECK(remote && fputs("table-link-target", remote) >= 0 && !fclose(remote));
    CHECK(send_keys("\033[<16;3;3M\033[<16;3;3m") && receive("table-link-target"));
    CHECK(send_keys("\027") && receive("┼"));
    CHECK(!remove(source));
    CHECK(send_keys("\033OQ") && receive("Hybrid"));
    CHECK(send_keys("\001draft") && receive("draft"));
    remote = fopen(source, "wbx");
    CHECK(remote && fputs("new version", remote) >= 0 && !fclose(remote) && !rename(source, name));
    if (manual) CHECK(send_keys("\033[15~"));
    CHECK(receive("Disk changed"));
    CHECK(send_keys("\021") && receive("Unsaved"));
    CHECK(send_keys("s") && receive("[o]verwrite"));
    remote = fopen(source, "wbx");
    CHECK(remote && fputs("new VERSION", remote) >= 0 && !fclose(remote) && !rename(source, name));
    CHECK(send_keys("o") && receive("Changed again"));
    remote = fopen(name, "rb");
    char newer[16] = {0};
    CHECK(remote && fread(newer, 1, sizeof newer, remote) == 11 && !fclose(remote));
    CHECK(!strcmp(newer, "new VERSION"));
    CHECK(send_keys("\023") && receive("[o]verwrite"));
    CHECK(send_keys("o") && receive("Saved"));
    CHECK(send_keys("\033[18~") && receive("NORMAL"));
    CHECK(send_keys(":q\r") &&
          receive("\033[?1002l\033[?2004l\033[0m\033[?25h\033[?7h\033[?1049l"));
    int status;
    CHECK(waitpid(pid, &status, 0) == pid);
    pid = 0;
    CHECK(WIFEXITED(status) && !WEXITSTATUS(status));
    CHECK(!tcgetattr(master, &after) && (after.c_lflag & ICANON) && (after.c_lflag & ECHO));
    FILE *fp = fopen(name, "rb");
    CHECK(fp);
    char text[128] = {0};
    size_t n = fread(text, 1, sizeof text, fp);
    fclose(fp);
    CHECK(n == 5 && !memcmp(text, "draft", 5));
    close(master);
    CHECK(!states(config, 0));
    fp = fopen(source, "wbx");
    CHECK(fp && fputs("disk-on-reopen", fp) >= 0 && !fclose(fp));
    pid = launch(argv[1], dir, NULL, &size);
    CHECK(pid > 0 && receive("home.md"));
    CHECK(send_keys("home\r") && receive("[1/1] Hybrid"));
    CHECK(send_keys("\033[19;2~") && receive("Theme < Terminal >"));
    CHECK(send_keys("jjj") && receive("Theme < Dracula >"));
    CHECK(send_keys("\t") && receive("Line numbers < off >"));
    CHECK(send_keys("k") && receive("Diagram layout < auto >"));
    CHECK(send_keys("h") && receive("Diagram layout < compact >"));
    CHECK(send_keys("k") && receive("Mermaid < auto >"));
    CHECK(send_keys("l") && receive("Mermaid < text >"));
    CHECK(send_keys("k") && receive("Remote images < on demand >"));
    CHECK(send_keys("k") && receive("Search preview < snippet >"));
    CHECK(send_keys("l") && receive("Search preview < full line >"));
    CHECK(send_keys("k") && receive("Math < auto >"));
    CHECK(send_keys("l") && receive("Math < unicode >"));
    CHECK(send_keys("k") && receive("Tables < wrap >"));
    CHECK(send_keys("l") && receive("Tables < compact >"));
    CHECK(send_keys("j") && receive("Math < unicode >"));
    CHECK(send_keys("j") && receive("Search preview < full line >"));
    CHECK(send_keys("j") && receive("Remote images < on demand >"));
    CHECK(send_keys("l") && receive("Remote images < auto >"));
    CHECK(send_keys("j") && receive("Mermaid < text >"));
    CHECK(send_keys("j") && receive("Diagram layout < compact >"));
    CHECK(send_keys("j") && receive("Line numbers < off >"));
    CHECK(send_keys("l") && receive("Line numbers < on >"));
    CHECK(send_keys("\033") && receive("[1/1] Hybrid"));
    CHECK(access(theme, F_OK) != 0 && access(math, F_OK) != 0 && access(tables, F_OK) != 0);
    CHECK(send_keys("\033[19;2~") && receive("Theme < Terminal >"));
    CHECK(send_keys("\t") && receive("Line numbers < off >"));
    CHECK(send_keys("k") && receive("Diagram layout < auto >"));
    CHECK(send_keys("l") && receive("Diagram layout < canonical >"));
    CHECK(send_keys("k") && receive("Mermaid < auto >"));
    CHECK(send_keys("h") && receive("Mermaid < image >"));
    CHECK(send_keys("kkkh") && receive("Math < image >"));
    CHECK(send_keys("kl") && receive("Tables < compact >"));
    CHECK(send_keys("jjjjjjl") && receive("Line numbers < on >"));
    CHECK(send_keys("jl") && receive("Text width < 89 >"));
    CHECK(send_keys("jjjl") && receive("Tree width < 26 >"));
    CHECK(send_keys("\tjjj\r") && receive("[1/1] Hybrid"));
    CHECK(!access(theme, F_OK) && access(math, F_OK) != 0 && access(tables, F_OK) != 0);
    CHECK(send_keys("\017sub/live.md\r") && receive("disk-on-reopen"));
    CHECK(send_keys("\001PRIVATE-DRAFT") && receive("PRIVATE-DRAFT"));
    CHECK(send_keys("\033[20~") && receive("[1/2] Hybrid"));
    CHECK(send_keys("\033OQ") && receive("[1/2] Source"));
    CHECK(send_keys("\021") && receive("Unsaved"));
    CHECK(send_keys("\003") && receive("[1/2] Source") && !states(config, 0));
    CHECK(send_keys("\021") && receive("Unsaved"));
    CHECK(send_keys("d") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &status, 0) == pid);
    pid = 0;
    close(master);
    CHECK(WIFEXITED(status) && !WEXITSTATUS(status) && states(config, 0) == 1);
    pid = forkpty(&master, NULL, NULL, &size);
    if (!pid) {
        run_app(argv[1], (const char *[]){"--root", dir, "--math=unicode", "--tables=wrap",
                                          "--width=67", name, NULL});
        _exit(127);
    }
    CHECK(pid > 0 && receive("[1/1] Hybrid"));
    CHECK(send_keys("\033[19;2~") && receive("Theme < Dracula >"));
    CHECK(send_keys("\t") && receive("Line numbers < on >"));
    CHECK(send_keys("j") && receive("Text width < 67 >"));
    CHECK(send_keys("jjj") && receive("Tree width < 26 >"));
    CHECK(send_keys("jj") && receive("Math < unicode >"));
    CHECK(send_keys("k") && receive("Tables < wrap >"));
    CHECK(send_keys("jjjjjjl\r") && receive("[1/1] Hybrid"));
    CHECK(send_keys("\021") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &status, 0) == pid);
    pid = 0;
    close(master);
    CHECK(WIFEXITED(status) && !WEXITSTATUS(status));
    pid = launch(argv[1], dir, NULL, &size);
    CHECK(pid > 0 && receive("[1/2] Source"));
    CHECK(send_keys("\033[19;2~") && receive("Theme < Dracula >"));
    CHECK(send_keys("\tk") && receive("Diagram layout < canonical >"));
    CHECK(send_keys("k") && receive("Mermaid < image >"));
    CHECK(send_keys("kkk") && receive("Math < image >"));
    CHECK(send_keys("k") && receive("Tables < compact >"));
    CHECK(send_keys("\033") && receive("[1/2] Source"));
    CHECK(send_keys("\033[21~") && receive("disk-on-reopen"));
    CHECK(send_keys("\021") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &status, 0) == pid);
    pid = 0;
    close(master);
    CHECK(WIFEXITED(status) && !WEXITSTATUS(status));
    fp = fopen(name, "wb");
    CHECK(fp &&
          fputs("|A|B|C|D|\n|---|---|---|---|\n|中文|data|cell|last-column-value|", fp) >= 0 &&
          !fclose(fp));
    size.ws_col = 25;
    pid = launch(argv[1], dir, name, &size);
    CHECK(pid > 0 && receive("Hybrid"));
    CHECK(send_keys("\033[19;2~\tj") && receive("Text width < 89 >"));
    CHECK(send_keys("\003") && receive("Hybrid"));
    CHECK(send_keys("\033OQ\033OQ") && receive("[Table too narrow: Enter]"));
    CHECK(send_keys("\r") && receive("Table 1/1"));
    CHECK(send_keys("l") && receive(" x1/"));
    CHECK(send_keys("L") && receive(" x11/"));
    CHECK(send_keys("h") && receive(" x10/"));
    CHECK(send_keys("H") && receive(" x0/"));
    CHECK(send_keys("$") && receive("last-column-value"));
    CHECK(send_keys("q") && receive("[Table too narrow: Enter]"));
    size.ws_col = 52;
    CHECK(!ioctl(master, TIOCSWINSZ, &size) && receive("last-column-value"));
    CHECK(send_keys("\021") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &status, 0) == pid);
    pid = 0;
    close(master);
    CHECK(WIFEXITED(status) && !WEXITSTATUS(status));
    /* A single source line spans two visual rows at this width. */
    fp = fopen(name, "wb");
    CHECK(fp && fprintf(fp, "%080d", 1) == 80 && !fclose(fp));
    pid = launch(argv[1], dir, name, &size);
    CHECK(pid > 0 && receive("Hybrid"));
    CHECK(send_keys("\033OQ\033OQ") && receive("Preview  L1 0%"));
    CHECK(send_keys("j") && receive("Preview  L1 100%"));
    CHECK(send_keys("k") && receive("Preview  L1 0%"));
    CHECK(send_keys("\021") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &status, 0) == pid);
    pid = 0;
    close(master);
    CHECK(WIFEXITED(status) && !WEXITSTATUS(status));
    static const unsigned char bmp[58] = {'B',      'M',      58,       [10] = 54, [14] = 40,
                                          [18] = 1, [22] = 1, [26] = 1, [28] = 24, [34] = 4,
                                          [54] = 0, 0,        255};
    fp = fopen(picture, "wbx");
    CHECK(fp && fwrite(bmp, 1, sizeof bmp, fp) == sizeof bmp && !fclose(fp));
    fp = fopen(name, "wb");
    CHECK(fp && fputs("![[swatch.bmp]]", fp) >= 0 && !fclose(fp));
    /* TERM_PROGRAM can survive through SSH even when TMUX/STY do not. */
    CHECK(!unsetenv("TMUX") && !unsetenv("STY") && !setenv("TERM_PROGRAM", "WezTerm", 1));
    const char *mux_terms[] = {"tmux-256color", "screen-256color"};
    const char *mux_hints[] = {"tmux: text", "screen: text"};
    for (int i = 0; i < 2; i++) {
        CHECK(!setenv("TERM", mux_terms[i], 1));
        pid = launch(argv[1], dir, name, &size);
        CHECK(pid > 0 && receive("Hybrid"));
        CHECK(send_keys("\033OQ") && receive("Source"));
        CHECK(send_keys("\033OQ") && receive(mux_hints[i]));
        CHECK(send_keys("\033_Gi=31;OK\033\\\033[H") && receive("▀"));
        CHECK(send_keys("\021") && receive("\033[?1049l"));
        CHECK(waitpid(pid, &status, 0) == pid);
        pid = 0;
        close(master);
        CHECK(WIFEXITED(status) && !WEXITSTATUS(status));
    }
    CHECK(!unsetenv("TERM_PROGRAM") && !setenv("TERM", "xterm-256color", 1));
    pid = launch(argv[1], dir, name, &size);
    CHECK(pid > 0 && receive("\033_Gi=31,s=1,v=1,a=q,t=d,f=24;AAAA\033\\"));
    /* Error replies and unrelated IDs must not type into the document. */
    CHECK(send_keys("\033_Gi=31;EINVAL:unsupported\033\\\033_Gi=32;OK\033\\\033OQ") &&
          receive("Source"));
    CHECK(send_keys("\033OQ") && receive("▀"));
    CHECK(send_keys("\033_Gi=31;OK\033\\") && receive(";/wAA/w==\033\\"));
    CHECK(send_keys("\021") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &status, 0) == pid);
    pid = 0;
    close(master);
    CHECK(WIFEXITED(status) && !WEXITSTATUS(status));
    CHECK(!setenv("TERM", "xterm-sixel", 1));
    size.ws_xpixel = size.ws_col * 7;
    size.ws_ypixel = size.ws_row * 14;
    pid = launch(argv[1], dir, name, &size);
    CHECK(pid > 0 && receive("Hybrid"));
    CHECK(send_keys("\033OQ") && receive("Source"));
    CHECK(send_keys("\033OQ") && receive("\033P0;1;0q\"1;1;7;14#48;2;100;0;0!7~"));
    CHECK(send_keys("\r") && receive("Image 1/1"));
    CHECK(send_keys("q") && receive("\033P0;1;0q"));
    CHECK(send_keys("\021") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &status, 0) == pid);
    pid = 0;
    close(master);
    CHECK(WIFEXITED(status) && !WEXITSTATUS(status));
    CHECK(!setenv("TERM", "xterm-256color", 1));
    CHECK(!setenv("TERM_PROGRAM", "iTerm.app", 1));
    pid = launch(argv[1], dir, name, &size);
    CHECK(pid > 0 && receive("Hybrid"));
    CHECK(send_keys("\033OQ") && receive("Source"));
    CHECK(send_keys("\033OQ") && receive("\033]1337;File=inline=1;"));
    CHECK(send_keys("\r") && receive(":iVBORw0KGgoAAAANSUhEUgAAAAEAAAAB"));
    CHECK(send_keys("q") && receive("\033]1337;File="));
    CHECK(send_keys("\021") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &status, 0) == pid);
    pid = 0;
    close(master);
    CHECK(WIFEXITED(status) && !WEXITSTATUS(status) && !unsetenv("TERM_PROGRAM"));
    CHECK(!setenv("TERM", "xterm-kitty", 1) && !unsetenv("TMUX") && !unsetenv("STY"));
    pid = launch(argv[1], dir, name, &size);
    CHECK(pid > 0 && receive("Hybrid"));
    CHECK(send_keys("\033OQ") && receive("Source"));
    CHECK(send_keys("\033OQ") && receive(";/wAA/w==\033\\"));
    CHECK(send_keys("\r") && receive("Image 1/1"));
    CHECK(send_keys("q") && receive("\033_Ga=p,"));
    CHECK(!remove(picture) && send_keys("\033[15~") && receive("Image failed"));
    CHECK(send_keys("\021") && receive("\033[?1049l"));
    CHECK(waitpid(pid, &status, 0) == pid);
    pid = 0;
    close(master);
    CHECK(WIFEXITED(status) && !WEXITSTATUS(status));
    CHECK(!remove(theme) && states(config, 1) == 1 && !rmdir(config));
    CHECK(!remove(source) && !remove(name) && !rmdir(sub) && !rmdir(dir));
    puts(manual ? "PTY passed (9p manual refresh)" : "PTY passed (automatic refresh)");
    return 0;
fail:
    if (pid > 0) {
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
    }
    close(master);
    remove(extra);
    remove(picture);
    remove(theme);
    remove(math);
    remove(tables);
    states(config, 1);
    rmdir(config);
    remove(source);
    remove(name);
    rmdir(sub);
    rmdir(dir);
    return 1;
}
