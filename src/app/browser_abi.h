#pragma once
#include <stdint.h>

/* C bindings for the wasm32 wire ABI of Emscripten 7.0.5. Keep the internal
 * SDK symbols and linker descriptors isolated here. See val.h, wire.h,
 * libembind.js and libemval.js in that SDK. All event code lives in C. */
typedef unsigned Handle;
typedef void (*Callback)(void);
extern Handle _emval_get_global(const char *);
extern Handle _emval_new_array(void);
extern Handle _emval_new_object(void);
extern void _embind_register_memory_view(const void *, int, const char *);
extern Handle _emval_get_module_property(const char *);
extern Handle _emval_get_property(Handle, Handle);
extern void _emval_set_property(Handle, Handle, Handle);
extern Handle _emval_new_u8string(const char *);
extern void _emval_decref(Handle);
extern int _emval_not(Handle);
extern int _emval_is_string(Handle);
extern void _emval_run_destructors(Handle);
extern Handle _emval_create_invoker(int, const void **, int);
extern double _emval_invoke(Handle, Handle, const char *, Handle *, const void *);
extern void _embind_register_void(const void *, const char *);
extern void _embind_register_std_string(const void *, const char *);
extern void _embind_register_emval(const void *);
extern void _embind_register_function(const char *, int, const void **, const char *, Callback, int,
                                      int, int);

#define DESCRIPTOR(name, s)                                                                        \
    __attribute__((section("em_embind"), aligned(1), used)) static const char name[] = s

static inline Handle get(Handle object, const char *name)
{
    Handle key = _emval_new_u8string(name);
    Handle result = _emval_get_property(object, key);
    _emval_decref(key);
    return result;
}
