#include "theme.h"
#include "chart.h"
#include "app/palettes.h"
#include "platform/atomic_file.h"
#include "platform/config.h"
#include "platform/notes.h"
#include <stdlib.h>
#include <string.h>

enum { COUNT = 1 + sizeof palettes / sizeof *palettes };

const char *term_theme_name(int index)
{
    return index ? palettes[index - 1].name : "Terminal";
}

#define RGB(x) ((x) >> 16), (((x) >> 8) & 255u), ((x) & 255u)
static void pair(char *s, unsigned fg, unsigned bg)
{
    snprintf(s, 64, "\033[0;38;2;%u;%u;%u;48;2;%u;%u;%um", RGB(fg), RGB(bg));
}

static unsigned blend(unsigned a, unsigned b, unsigned pct)
{
    unsigned result = 0;
    for (int i = 0; i <= 16; i += 8)
        result |= ((((a >> i) & 255) * (100 - pct) + ((b >> i) & 255) * pct) / 100) << i;
    return result;
}

void term_theme_set(TermTheme *t, int index)
{
    t->index = (index % COUNT + COUNT) % COUNT;
    if (!t->index) return;
    const Palette *p = &palettes[t->index - 1];
    t->dark = (p->paper >> 16) < 128;
    pair(t->paper, p->ink, p->paper);
    pair(t->panel, p->ink, blend(p->paper, p->accent, 8));
    pair(t->status, p->paper, p->accent);
    unsigned bg = blend(p->paper, p->ink, 5);
    snprintf(t->code, sizeof t->code, "\033[48;2;%u;%u;%um", RGB(bg));
    unsigned colors[] = {p->ink,    p->accent, p->keyword,  p->type,    p->function,
                         p->number, p->string, p->property, p->keyword, p->comment};
    for (int i = 0; i <= SYNTAX_COMMENT; i++)
        snprintf(t->role[i], sizeof t->role[i], "\033[38;2;%u;%u;%um", RGB(colors[i]));
    strcpy(t->accent, t->role[SYNTAX_OPERATOR]);
}

char *term_preference_file(const char *name)
{
    char *dir = tui_config_directory();
    char *file = dir ? note_join(dir, strlen(dir), name) : NULL;
    free(dir);
    return file;
}

static int load_choice(const char *filename, int count, const char *(*choice)(int))
{
    char *file = term_preference_file(filename);
    FILE *io = file ? note_open(file) : NULL;
    free(file);
    if (!io) return 0;
    char buf[64];
    size_t n = fread(buf, 1, sizeof buf, io);
    int ok = !ferror(io);
    fclose(io);
    if (ok)
        for (int i = 1; i < count; i++) {
            const char *name = choice(i);
            if (strlen(name) == n && !memcmp(buf, name, n)) return i;
        }
    return 0;
}

int term_save_choice(const char *filename, const char *value)
{
    char *file = term_preference_file(filename);
    if (!file) return 0;
    size_t cap = strlen(file) + 16;
    char *tmp = malloc(cap);
    FILE *io = NULL;
    for (int i = 0; tmp && !io && i < 32; i++) {
        snprintf(tmp, cap, "%s.%d.tmp", file, i);
        io = note_create(tmp);
    }
    int ok = 0;
    if (io) {
        ok = fputs(value, io) >= 0;
        if (fclose(io)) ok = 0;
        if (ok) ok = atomic_replace_file(tmp, file, note_exists(file));
        if (!ok) atomic_discard_temp(tmp);
    }
    free(tmp);
    free(file);
    return ok;
}

/* Only the root display keys are managed here. Keep comments, other keys
   and subsequent TOML sections byte-for-byte when changing a preference. */
enum {
    THEME,
    NUMBERS,
    TREE,
    SIDE,
    SEARCH,
    MATH_MODE,
    TABLE_MODE,
    TEXT_WIDTH,
    TREE_WIDTH,
    HYBRID_DEFAULT,
    MERMAID_HEIGHT,
    MATH_HEIGHT,
    MERMAID_MODE,
    MERMAID_LAYOUT,
    KEYS,
    CONFIG_LIMIT = 16384
};
static const char *const keys[KEYS] = {"theme",
                                       "show_line_numbers",
                                       "show_file_tree",
                                       "tree_position",
                                       "search_preview",
                                       "math_mode",
                                       "table_mode",
                                       "text_width",
                                       "tree_width",
                                       "use_hybrid_by_default",
                                       "mermaid_max_height",
                                       "math_max_height",
                                       "mermaid_mode",
                                       "mermaid_layout"};

typedef struct {
    char data[CONFIG_LIMIT + 1];
    size_t start[KEYS], end[KEYS];
    int value[KEYS];
} Preferences;

static const char *table_mode(int compact)
{
    return compact ? "compact" : "wrap";
}

const char *term_mermaid_name(int mode)
{
    static const char *const names[MERMAID_MODES] = {"auto", "text", "image"};
    return names[mode];
}

const char *term_layout_name(int layout)
{
    static const char *const names[LAYOUT_COUNT] = {"auto", "canonical", "compact"};
    return names[layout];
}

static void preference_value(char *out, int key, int value)
{
    if (key == THEME) {
        const char *name = term_theme_name(value);
        *out++ = '"';
        while (*name) {
            char ch = *name++;
            *out++ = ch == ' ' ? '_' : ch >= 'A' && ch <= 'Z' ? ch + 32 : ch;
        }
        *out++ = '"';
        *out = 0;
    } else if (key == SIDE)
        strcpy(out, value ? "\"right\"" : "\"left\"");
    else if (key == SEARCH)
        strcpy(out, value ? "\"full_line\"" : "\"snippet\"");
    else if (key == MERMAID_LAYOUT)
        snprintf(out, 64, "\"%s\"", term_layout_name(value));
    else if (key == MERMAID_MODE)
        snprintf(out, 64, "\"%s\"", term_mermaid_name(value));
    else if (key == MATH_MODE)
        snprintf(out, 64, "\"%s\"", term_math_name(value));
    else if (key == TABLE_MODE)
        snprintf(out, 64, "\"%s\"", table_mode(value));
    else if (key == TEXT_WIDTH || key == TREE_WIDTH)
        snprintf(out, 64, "%d", value);
    else
        strcpy(out, value ? "true" : "false");
}

static int preferences_read(Preferences *prefs)
{
    char *file = term_preference_file("config.toml");
    if (!file) return 0;
    FILE *io = note_open(file);
    int absent = !io && !note_exists(file);
    free(file);
    if (!io) return absent;
    char *data = prefs->data;
    size_t n = fread(data, 1, sizeof prefs->data, io);
    int ok = !ferror(io);
    fclose(io);
    if (!ok || n > CONFIG_LIMIT || memchr(data, 0, n)) return 0;
    data[n] = 0;
    for (char *line = data; *line;) {
        char *end = line + strcspn(line, "\n");
        char *key = line + strspn(line, " \t");
        line = end + (*end != 0);
        if (key == end || *key == '\r' || *key == '#') continue;
        if (*key == '[') break;
        char *sep = key + strcspn(key, " \t=\n");
        char *eq = sep + strspn(sep, " \t");
        if (*eq != '=' || eq == key) return 0;
        char *v = eq + 1 + strspn(eq + 1, " \t");
        /* Do not mistake a multiline string's contents for root keys. */
        if (!strncmp(v, "\"\"\"", 3) || !strncmp(v, "'''", 3)) return 0;
        int k = 0;
        while (k < KEYS && (strlen(keys[k]) != (size_t)(sep - key) ||
                            memcmp(keys[k], key, (size_t)(sep - key))))
            k++;
        if (k == KEYS) continue;
        if (prefs->end[k]) return 0;
        char *tail = v + strcspn(v, " \t\r\n#");
        char *rest = tail + strspn(tail, " \t\r");
        if (rest != end && *rest != '#') return 0;
        if (k == TEXT_WIDTH || k == TREE_WIDTH || k == MERMAID_HEIGHT || k == MATH_HEIGHT) {
            int min_width = k == TREE_WIDTH ? 12 : 0;
            int max_width = k == TREE_WIDTH ? 120 : 10000;
            if (tail == v || (tail - v > 1 && *v == '0')) return 0;
            int width = 0;
            for (char *s = v; s < tail; s++) {
                if (*s < '0' || *s > '9') return 0;
                width = width * 10 + (*s - '0');
                if (width > max_width) return 0;
            }
            if (width < min_width) return 0;
            prefs->start[k] = (size_t)(v - data);
            prefs->end[k] = (size_t)(tail - data);
            prefs->value[k] = width;
            continue;
        }
        if (k == MATH_MODE && tail - v == 6 &&
            (!memcmp(v, "\"text\"", 6) || !memcmp(v, "'text'", 6))) {
            prefs->start[k] = (size_t)(v - data);
            prefs->end[k] = (size_t)(tail - data);
            prefs->value[k] = MATH_UNICODE;
            continue;
        }
        int count = k == THEME            ? COUNT
                    : k == MATH_MODE      ? MATH_MODES
                    : k == MERMAID_MODE   ? MERMAID_MODES
                    : k == MERMAID_LAYOUT ? LAYOUT_COUNT
                                          : 2;
        int i = 0;
        for (; i < count; i++) {
            char expected[64];
            preference_value(expected, k, i);
            size_t len = strlen(expected);
            if (len != (size_t)(tail - v)) continue;
            if (!memcmp(v, expected, len) || (*expected == '"' && *v == '\'' && tail[-1] == '\'' &&
                                              !memcmp(v + 1, expected + 1, len - 2)))
                break;
        }
        if (i == count) return 0;
        prefs->start[k] = (size_t)(v - data);
        prefs->end[k] = (size_t)(tail - data);
        prefs->value[k] = i;
    }
    return 1;
}

int term_updates_enabled(void)
{
    Preferences prefs = {0};
    if (!preferences_read(&prefs)) return 0;
    int section = 0, seen = 0, enabled = 0;
    for (char *line = prefs.data; *line;) {
        char *end = line + strcspn(line, "\n");
        char *s = line + strspn(line, " \t");
        line = end + (*end != 0);
        *end = 0;
        if (!*s || *s == '#' || *s == '\r') continue;
        /* Never take an example in a multiline string as network consent. */
        if (strstr(s, "\"\"\"") || strstr(s, "'''")) return 0;
        if (*s == '[') {
            section = !strncmp(s, "[updates]", 9);
            if (section) {
                s += 9;
                s += strspn(s, " \t\r");
                if (seen++ || (*s && *s != '#')) return 0;
            }
        } else if (section && !strncmp(s, "check_for_updates", 17)) {
            s += 17;
            s += strspn(s, " \t");
            if (enabled || *s != '=') return 0;
            s++;
            s += strspn(s, " \t");
            if (strncmp(s, "true", 4)) return 0;
            s += 4;
            s += strspn(s, " \t\r");
            if (*s && *s != '#') return 0;
            enabled = 1;
        }
    }
    return enabled;
}

void term_preferences_load(Project *p)
{
    Preferences prefs = {0};
    p->theme = load_choice("theme.txt", COUNT, term_theme_name);
    p->math_mode = load_choice("math.txt", MATH_MODES, term_math_name);
    p->compact = load_choice("tables.txt", 2, table_mode);
    if (!preferences_read(&prefs)) return;
    if (prefs.end[THEME]) p->theme = prefs.value[THEME];
    if (prefs.end[MATH_MODE]) p->math_mode = prefs.value[MATH_MODE];
    p->mermaid_mode = prefs.value[MERMAID_MODE];
    p->mermaid_layout = prefs.value[MERMAID_LAYOUT];
    if (prefs.end[TABLE_MODE]) p->compact = prefs.value[TABLE_MODE];
    if (prefs.end[TEXT_WIDTH]) p->width = prefs.value[TEXT_WIDTH];
    if (prefs.end[TREE_WIDTH]) p->tree_width = prefs.value[TREE_WIDTH];
    p->source_first = prefs.end[HYBRID_DEFAULT] && !prefs.value[HYBRID_DEFAULT];
    if (prefs.end[MERMAID_HEIGHT])
        p->mermaid_height = prefs.value[MERMAID_HEIGHT] < 8 ? 8 : prefs.value[MERMAID_HEIGHT];
    if (prefs.end[MATH_HEIGHT])
        p->math_height = prefs.value[MATH_HEIGHT] < 4 ? 4 : prefs.value[MATH_HEIGHT];
    p->numbers = prefs.value[NUMBERS];
    p->tree = prefs.value[TREE];
    p->right = prefs.value[SIDE];
    p->full_line = prefs.value[SEARCH];
}

int term_preferences_save(const Project *before, const Project *after)
{
    int old[KEYS] = {
        before->theme,   before->numbers,   before->tree,
        before->right,   before->full_line, before->math_mode,
        before->compact, before->width,     before->tree_width ? before->tree_width : 24};
    int next[KEYS] = {after->theme,   after->numbers,   after->tree,
                      after->right,   after->full_line, after->math_mode,
                      after->compact, after->width,     after->tree_width ? after->tree_width : 24};
    old[MERMAID_MODE] = before->mermaid_mode;
    next[MERMAID_MODE] = after->mermaid_mode;
    old[MERMAID_LAYOUT] = before->mermaid_layout;
    next[MERMAID_LAYOUT] = after->mermaid_layout;
    if (!memcmp(old, next, sizeof old)) return 1;
    Preferences prefs = {0};
    if (!preferences_read(&prefs)) return 0;

    xie_buffer out = {0};
    int ok = 0;
    if (xie_buf_insert(&out, 0, prefs.data, strlen(prefs.data))) goto done;
    /* Replace from right to left, then prepend missing keys before any section. */
    for (;;) {
        int k = -1;
        for (int i = 0; i < KEYS; i++)
            if (next[i] != old[i] && (k < 0 || prefs.start[i] > prefs.start[k])) k = i;
        if (k < 0) break;
        char value[64], line[128];
        preference_value(value, k, next[k]);
        if (prefs.end[k]) {
            if (xie_buf_delete(&out, prefs.start[k], prefs.end[k] - prefs.start[k])) goto done;
            if (xie_buf_insert(&out, prefs.start[k], value, strlen(value))) goto done;
        } else {
            snprintf(line, sizeof line, "%s = %s\n", keys[k], value);
            if (xie_buf_insert(&out, 0, line, strlen(line))) goto done;
        }
        old[k] = next[k];
    }
    ok = out.len <= CONFIG_LIMIT && term_save_choice("config.toml", out.data);
done:
    xie_buf_free(&out);
    return ok;
}

const char *term_math_name(int mode)
{
    static const char *names[MATH_MODES] = {"auto", "unicode", "image"};
    return names[mode];
}
