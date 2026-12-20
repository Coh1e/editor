#include "browser_download.h"
#include "browser_abi.h"
#include <emscripten/eventloop.h>

DESCRIPTOR(method0, "v1t00");
DESCRIPTOR(method1, "v1t01");
DESCRIPTOR(construct2, "v2t02");

static int value, bytes;
static Handle method[2], push_bytes, make_blob;

static void init(void)
{
    if (make_blob) return;
    _embind_register_emval(&value);
    _embind_register_memory_view(&bytes, 1, "Uint8Array");
    const void *types[] = {&value, &value, &value};
    for (int i = 0; i < 2; i++) method[i] = _emval_create_invoker(i + 1, types, 1);
    make_blob = _emval_create_invoker(3, types, 2);
    const void *push[] = {&value, &bytes};
    push_bytes = _emval_create_invoker(2, push, 1);
}

static Handle invoke(Handle fn, Handle object, const char *name, const void *args)
{
    Handle cleanup = 0;
    Handle result = (Handle)_emval_invoke(fn, object, name, &cleanup, args);
    if (cleanup) _emval_run_destructors(cleanup);
    return result;
}

static void property(Handle obj, const char *name, Handle data)
{
    Handle key = _emval_new_u8string(name);
    _emval_set_property(obj, key, data);
    _emval_decref(key);
    _emval_decref(data);
}

static void revoke(void *arg)
{
    uint64_t url = (uintptr_t)arg;
    Handle api = _emval_get_global("URL");
    _emval_decref(invoke(method[1], api, "revokeObjectURL", &url));
    _emval_decref(api);
    _emval_decref((Handle)url);
}

bool browser_download(const char *name, const void *data, size_t size)
{
    if (!name || !*name || (!data && size)) return false;
    init();
    Handle doc = _emval_get_global("document");
    Handle ctor = _emval_get_global("Blob");
    Handle api = _emval_get_global("URL");
    bool ok = !_emval_not(doc) && !_emval_not(ctor) && !_emval_not(api);
    if (ok) {
        uint64_t tag = _emval_new_u8string("a");
        Handle link = invoke(method[1], doc, "createElement", &tag);
        _emval_decref((Handle)tag);
        property(link, "download", _emval_new_u8string(name));
        Handle options = _emval_new_object();
        property(options, "type", _emval_new_u8string("text/markdown;charset=utf-8"));
        Handle parts = _emval_new_array();
        /* wasm32 memory_view is a length and a byte address. Blob copies the
           bytes synchronously, including BOM, CRLF and embedded zero bytes. */
        uint32_t view[] = {size, (uintptr_t)data};
        _emval_decref(invoke(push_bytes, parts, "push", view));
        uint64_t args[] = {parts, options};
        uint64_t blob = invoke(make_blob, ctor, NULL, args);
        _emval_decref(parts);
        _emval_decref(options);
        Handle url = invoke(method[1], api, "createObjectURL", &blob);
        _emval_decref((Handle)blob);
        Handle key = _emval_new_u8string("href");
        _emval_set_property(link, key, url);
        _emval_decref(key);
        _emval_decref(invoke(method[0], link, "click", NULL));
        _emval_decref(link);
        /* Navigation can begin after the click handler returns. */
        emscripten_set_timeout(revoke, 60000, (void *)(uintptr_t)url);
    }
    _emval_decref(api);
    _emval_decref(ctor);
    _emval_decref(doc);
    return ok;
}
