/* C port of the copy listener, see LICENSE.
   https://github.com/Armchair-Software/emscripten-browser-clipboard/blob/a3c74d1bfd9e9bc72d68af8f0747382f8a7aa1a0/emscripten_browser_clipboard.h */
/* Adapted with Sokol add/remove listener pair from ../sokol/clipboard.h.
   The Sokol notice and license in that header apply to this excerpt. */
typedef const char *(*copy_handler)(void *);
EM_JS(void, copy_js, (copy_handler callback, void *callback_data), {
    Module.sokol_copy = (event) => {
        const content = Module["ccall"]('emscripten_browser_clipboard_detail_copy_return', 'string', ['pointer', 'pointer'], [callback, callback_data]);
        event.clipboardData.setData('text/plain', content);
        event.preventDefault();
    };
    window.addEventListener('copy', Module.sokol_copy);
})

EM_JS(void, remove_copy_js, (void), {
    window.removeEventListener('copy', Module.sokol_copy);
})
