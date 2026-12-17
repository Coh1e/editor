#include "browser_ime.h"
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "browser_abi.h"
DESCRIPTOR(text_method, "v1t00");
DESCRIPTOR(focus_method, "v1f00");
DESCRIPTOR(event_handler, "fff01");
DESCRIPTOR(listen_method, "v1f02");

static int type_void, type_value, type_string;
static Handle input, style, read_string, focus;
static BrowserImeText deliver;
static bool composing;
enum { BEGIN, UPDATE, END, FOCUS, CLEAR };

static void set(Handle object, const char *name, Handle value)
{
    Handle key = _emval_new_u8string(name);
    _emval_set_property(object, key, value);
    _emval_decref(key);
    _emval_decref(value);
}

static void handle_event(int action, Handle event)
{
    if (action == FOCUS) {
        _emval_invoke(focus, input, "focus", NULL, NULL);
    } else if (action == CLEAR) {
        if (!composing) set(input, "value", _emval_new_u8string(""));
    } else if (action == BEGIN) {
        composing = true;
    } else if (composing) {
        Handle data = get(event, "data"), cleanup = 0;
        /* std::string wire data is an owned size_t followed by UTF-8 and NUL. */
        size_t *wire = NULL;
        if (_emval_is_string(data))
            wire =
                (size_t *)(uintptr_t)_emval_invoke(read_string, data, "toString", &cleanup, NULL);
        const char *text = wire ? (const char *)(wire + 1) : "";
        if (wire && strlen(text) != *wire) text = "";
        if (action == END) composing = false;
        deliver(text, action == END && *text);
        free(wire);
        if (cleanup) _emval_run_destructors(cleanup);
        _emval_decref(data);
        if (!composing) set(input, "value", _emval_new_u8string(""));
    }
    _emval_decref(event);
}

static void bind_event(Handle object, const char *property, const char *name, int action)
{
    const void *types[] = {&type_void, &type_value};
    _embind_register_function(name, 2, types, "vii", (Callback)handle_event, action, 0, 0);
    /* Composition events need listeners even on browsers without oncomposition* properties. */
    const void *signature[] = {&type_void, &type_value, &type_value};
    Handle listen = _emval_create_invoker(3, signature, 1);
    uint64_t args[] = {_emval_new_u8string(property + 2), _emval_get_module_property(name)};
    _emval_invoke(listen, object, "addEventListener", NULL, args);
    _emval_decref((Handle)args[0]);
    _emval_decref((Handle)args[1]);
}

static void install(Handle field, BrowserImeText receive)
{
    input = field;
    style = get(input, "style");
    deliver = receive;
    _embind_register_void(&type_void, "void");
    _embind_register_std_string(&type_string, "std::string");

    const void *result[] = {&type_string}, *nothing[] = {&type_void};
    read_string = _emval_create_invoker(1, result, 1);
    focus = _emval_create_invoker(1, nothing, 1);
    bind_event(input, "oncompositionstart", "xieImeBegin", BEGIN);
    bind_event(input, "oncompositionupdate", "xieImeUpdate", UPDATE);
    bind_event(input, "oncompositionend", "xieImeEnd", END);
    bind_event(input, "oninput", "xieImeClear", CLEAR);
}

bool browser_ime_start(BrowserImeText receive)
{
    Handle field = _emval_get_global("xieIme");
    if (_emval_not(field)) {
        _emval_decref(field);
        return false;
    }
    _embind_register_emval(&type_value);
    install(field, receive);
    Handle canvas = _emval_get_global("canvas");
    bind_event(canvas, "onfocus", "xieImeFocus", FOCUS);
    _emval_decref(canvas);
    _emval_invoke(focus, input, "focus", NULL, NULL);
    return true;
}

void browser_ime_position(int x, int y, int height)
{
    static int last_x, last_y, last_height;
    if (!input || (x == last_x && y == last_y && height == last_height)) return;
    last_x = x;
    last_y = y;
    last_height = height;
    char css[96];
    snprintf(css, sizeof css, "left:%dpx;top:%dpx;height:%dpx", x, y, height);
    set(style, "cssText", _emval_new_u8string(css));
}
