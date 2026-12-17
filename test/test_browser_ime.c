/* Run the SDK's real event wrappers in Node with a stand-in DOM element. */
#include "../src/app/browser_ime.c"
extern Handle _emval_new_object(void);
DESCRIPTOR(dispatch_method, "v1f01");
DESCRIPTOR(new_target, "v2t00");
DESCRIPTOR(new_event, "v2t01");
static int calls, commits;
static char received[80];

static void receive(const char *text, bool commit)
{
    calls++;
    commits += commit;
    snprintf(received, sizeof received, "%s", text);
}

static void dispatch(Handle method, const char *name, const char *text)
{
    Handle ctor = _emval_get_global("Event"), cleanup = 0;
    const void *signature[] = {&type_value, &type_value};
    Handle create = _emval_create_invoker(2, signature, 2);
    uint64_t type = _emval_new_u8string(name + 2);
    Handle event = (Handle)_emval_invoke(create, ctor, NULL, &cleanup, &type);
    if (cleanup) _emval_run_destructors(cleanup);
    _emval_decref((Handle)type);
    _emval_decref(ctor);
    set(event, "data", _emval_new_u8string(text));
    uint64_t arg = event;
    _emval_invoke(method, input, "dispatchEvent", NULL, &arg);
    _emval_decref(event);
}

int main(void)
{
    _embind_register_emval(&type_value);
    const void *result[] = {&type_value};
    Handle ctor = _emval_get_global("EventTarget"), cleanup = 0;
    Handle create = _emval_create_invoker(1, result, 2);
    Handle field = (Handle)_emval_invoke(create, ctor, NULL, &cleanup, NULL);
    if (cleanup) _emval_run_destructors(cleanup);
    _emval_decref(ctor);
    set(field, "style", _emval_new_object());
    install(field, receive);
    const void *types[] = {&type_void, &type_value};
    Handle method = _emval_create_invoker(2, types, 1);
    for (int i = 0; i < 100; i++) {
        calls = commits = 0;
        dispatch(method, "oncompositionstart", "");
        dispatch(method, "oncompositionupdate", "pin");
        if (calls != 1 || commits || strcmp(received, "pin")) return 1;
        dispatch(method, "oncompositionend", "拼音😀");
        dispatch(method, "oncompositionend", "duplicate");
        dispatch(method, "oninput", "拼音😀");
        if (calls != 2 || commits != 1 || strcmp(received, "拼音😀")) return 2;
        dispatch(method, "oncompositionstart", "");
        dispatch(method, "oncompositionupdate", "qu");
        dispatch(method, "oncompositionend", "");
        if (calls != 4 || commits != 1 || *received) return 3;
    }
    browser_ime_position(59, 80, 20);
    Handle css = get(style, "cssText"),
           expected = _emval_new_u8string("left:59px;top:80px;height:20px");
    extern int _emval_strictly_equals(Handle, Handle);
    int ok = _emval_strictly_equals(css, expected);
    _emval_decref(css);
    _emval_decref(expected);
    _emval_decref(style);
    _emval_decref(input);
    return !ok;
}
