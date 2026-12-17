#include "theme.h"
#include <string.h>
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

#include "palettes.h"

static SDL_Color rgb(unsigned value)
{
    return (SDL_Color){(Uint8)(value >> 16), (Uint8)(value >> 8), (Uint8)value, 255};
}

static SDL_Color mix(SDL_Color a, SDL_Color b, int percent)
{
    int p = 100 - percent;
    return (SDL_Color){(Uint8)((a.r * p + b.r * percent) / 100),
                       (Uint8)((a.g * p + b.g * percent) / 100),
                       (Uint8)((a.b * p + b.b * percent) / 100), 255};
}

int theme_count(void)
{
    return (int)SDL_arraysize(palettes);
}

const char *theme_name(int index)
{
    return palettes[index].name;
}

int theme_find(const char *name)
{
    if (name)
        for (int i = 0; i < theme_count(); i++)
            if (!SDL_strcasecmp(name, theme_name(i))) return i;
    return 0;
}

Theme theme_get(int index)
{
    const Palette *p = &palettes[index];
    Theme t = {.index = index,
               .paper = rgb(p->paper),
               .ink = rgb(p->ink),
               .accent = rgb(p->accent),
               .muted = rgb(p->comment)};
    t.dark = t.paper.g < t.ink.g;
    t.panel = mix(t.paper, t.accent, 8);
    t.code = mix(t.paper, t.ink, 5);
    t.border = mix(t.paper, t.ink, 24);
    t.selected = mix(t.paper, t.accent, 22);
    t.mark = mix(t.paper, rgb(0xf0a000), 40);
    t.syntax[SYNTAX_PLAIN] = t.ink;
    t.syntax[SYNTAX_OPERATOR] = t.accent;
    t.syntax[SYNTAX_KEYWORD] = rgb(p->keyword);
    t.syntax[SYNTAX_TYPE] = rgb(p->type);
    t.syntax[SYNTAX_FUNCTION] = rgb(p->function);
    t.syntax[SYNTAX_CONSTANT] = rgb(p->number);
    t.syntax[SYNTAX_STRING] = rgb(p->string);
    t.syntax[SYNTAX_PROPERTY] = rgb(p->property);
    t.syntax[SYNTAX_ESCAPE] = rgb(p->keyword);
    t.syntax[SYNTAX_COMMENT] = t.muted;
    return t;
}

#ifdef __EMSCRIPTEN__
static void (*restore_callback)(int);
static void restored(void *ctx, void *data, int n)
{
    (void)ctx;
    if (n == 1 && *(Uint8 *)data < theme_count()) restore_callback(*(Uint8 *)data);
}
static void store_error(void *ctx)
{
    (void)ctx;
    SDL_Log("Cannot store theme");
}
#else
static char *settings_path(void)
{
    char *dir = SDL_GetPrefPath("xie", "desktop"), *path = NULL;
    if (dir) SDL_asprintf(&path, "%stheme.txt", dir);
    SDL_free(dir);
    return path;
}
#endif

void theme_restore(void (*ready)(int))
{
#ifdef __EMSCRIPTEN__
    restore_callback = ready;
    emscripten_idb_async_load("xie-notes", "theme-1", NULL, restored, NULL);
#else
    char *path = settings_path();
    char *name = path ? SDL_LoadFile(path, NULL) : NULL;
    if (name) ready(theme_find(name));
    SDL_free(name);
    SDL_free(path);
#endif
}

bool theme_save(int index)
{
#ifdef __EMSCRIPTEN__
    Uint8 value = (Uint8)index;
    emscripten_idb_async_store("xie-notes", "theme-1", &value, 1, NULL, NULL, store_error);
    return true;
#else
    char *path = settings_path();
    bool ok = path && SDL_SaveFile(path, theme_name(index), strlen(theme_name(index)));
    SDL_free(path);
    return ok;
#endif
}
