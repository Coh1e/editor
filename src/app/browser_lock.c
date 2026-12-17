#include "browser_lock.h"
#include "browser_abi.h"
#include <stddef.h>

DESCRIPTOR(lock_callback, "ftf01");
DESCRIPTOR(no_args, "v1t00");
DESCRIPTOR(one_arg, "v1t01");
DESCRIPTOR(two_args, "v1t02");

static int value;
static Handle method[3], manager, promise;
static BrowserLock *pending[2];
static const char *names[] = {"xieAcquire", "xieDenied", "xiePeerAcquire", "xiePeerDenied"};

static Handle call(Handle object, const char *name, unsigned count, uint64_t *args)
{
    Handle cleanup = 0;
    Handle result = (Handle)_emval_invoke(method[count], object, name, &cleanup, args);
    if (cleanup) _emval_run_destructors(cleanup);
    return result;
}

/* The browser holds the exclusive lock until the returned promise settles.
   Ownership of the returned handle passes to Embind. */
static Handle acquired(int action, Handle arg)
{
    _emval_decref(arg);
    BrowserLock *lock = pending[action / 2];
    if (action & 1) {
        pending[action / 2] = NULL;
        if (lock) lock->fail(lock->context);
        return _emval_get_global("undefined");
    }
    lock->gate = call(promise, "withResolvers", 0, NULL);
    Handle result = get(lock->gate, "promise");
    lock->start(lock->context);
    return result;
}

static bool supported(void)
{
    static bool checked;
    if (checked) return manager != 0;
    checked = true;
    Handle navigator = _emval_get_global("navigator");
    if (_emval_not(navigator)) {
        _emval_decref(navigator);
        return false;
    }
    Handle locks = get(navigator, "locks");
    _emval_decref(navigator);
    promise = _emval_get_global("Promise");
    Handle create = get(promise, "withResolvers");
    bool ok = !_emval_not(locks) && !_emval_not(create);
    _emval_decref(create);
    if (!ok) {
        _emval_decref(locks);
        _emval_decref(promise);
        return false;
    }
    manager = locks;
    _embind_register_emval(&value);
    const void *types[] = {&value, &value, &value};
    for (int i = 0; i < 3; i++) method[i] = _emval_create_invoker(i + 1, types, 1);
    for (int i = 0; i < 4; i++)
        _embind_register_function(names[i], 2, types, "iii", (Callback)acquired, i, 0, 0);
    return true;
}

bool browser_lock(BrowserLock *lock, const char *name)
{
    if (!supported()) return false;
    int slot = pending[0] ? 1 : 0;
    if (pending[slot]) {
        lock->fail(lock->context);
        return true;
    }
    pending[slot] = lock;
    uint64_t args[] = {_emval_new_u8string(name), _emval_get_module_property(names[2 * slot])};
    Handle request = call(manager, "request", 2, args);
    _emval_decref((Handle)args[0]);
    _emval_decref((Handle)args[1]);
    uint64_t failed = _emval_get_module_property(names[2 * slot + 1]);
    _emval_decref(call(request, "catch", 1, &failed));
    _emval_decref((Handle)failed);
    _emval_decref(request);
    return true;
}

void browser_unlock(BrowserLock *lock)
{
    if (!lock->gate) return;
    _emval_decref(call(lock->gate, "resolve", 0, NULL));
    _emval_decref(lock->gate);
    lock->gate = 0;
    pending[pending[0] == lock ? 0 : 1] = NULL;
}
