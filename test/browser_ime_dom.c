/* Browser-only probe: exercise actual DOM dispatch and focus without a
 * hand-written script or an installed OS input method. */
#include "../src/app/browser_ime.c"
extern Handle _emval_new_object(void);
extern int _emval_strictly_equals(Handle, Handle);
DESCRIPTOR(constructor, "v2t02");
DESCRIPTOR(dispatch, "v1f01");

static unsigned stage;
static void receive(const char *text, bool commit)
{
    if (!stage && !commit && !strcmp(text, "pin"))
        stage++;
    else if (stage == 1 && commit && !strcmp(text, "拼音😀"))
        stage++;
    else if (stage == 2 && !commit && !*text)
        stage++;
    else
        stage = 100;
}

static void send_event(Handle ctor, Handle create, Handle send, const char *name, const char *text)
{
    Handle options = _emval_new_object(), type = _emval_new_u8string(name);
    set(options, "data", _emval_new_u8string(text));
    uint64_t args[] = {type, options};
    Handle cleanup = 0;
    uint64_t event = (Handle)_emval_invoke(create, ctor, NULL, &cleanup, args);
    _emval_invoke(send, input, "dispatchEvent", NULL, &event);
    _emval_decref((Handle)event);
    if (cleanup) _emval_run_destructors(cleanup);
    _emval_decref(type);
    _emval_decref(options);
}

int main(void)
{
    if (!browser_ime_start(receive)) return 1;
    Handle document = _emval_get_global("document"), canvas = _emval_get_global("canvas");
    _emval_invoke(focus, canvas, "focus", NULL, NULL);
    Handle active = get(document, "activeElement");
    bool focused = _emval_strictly_equals(input, active);
    _emval_decref(active);
    browser_ime_position(60, 80, 24);
    const void *types[] = {&type_value, &type_value, &type_value};
    const void *handler[] = {&type_void, &type_value};
    Handle ctor = _emval_get_global("CompositionEvent");
    Handle create = _emval_create_invoker(3, types, 2);
    Handle send = _emval_create_invoker(2, handler, 1);
    send_event(ctor, create, send, "compositionstart", "");
    send_event(ctor, create, send, "compositionupdate", "pin");
    send_event(ctor, create, send, "compositionend", "拼音😀");
    send_event(ctor, create, send, "compositionend", "duplicate");
    send_event(ctor, create, send, "compositionstart", "");
    send_event(ctor, create, send, "compositionend", "");
    bool ok = focused && stage == 3;
    const char *result = !focused ? "IME focus failed"
                         : ok     ? "IME DOM OK: pin → 拼音😀"
                                  : "IME dispatch failed";
    set(document, "title", _emval_new_u8string(result));
    Handle body = get(document, "body");
    set(body, "textContent", _emval_new_u8string(result));
    _emval_decref(body);
    _emval_decref(ctor);
    _emval_decref(canvas);
    _emval_decref(document);
    return !ok;
}
