#include "app/browser_download.h"
#include <emscripten/emscripten.h>
#include <stdio.h>
#include <string.h>

static const char text[] = "\xef\xbb\xbf# 中文 😀\r\n\r\n**draft**\r\n";

static void received(void *arg, void *data, int size)
{
    (void)arg;
    if (size != sizeof text - 1 || memcmp(data, text, size)) emscripten_force_exit(1);
    puts("XIE_DOWNLOAD_OK");
    emscripten_force_exit(0);
}

static void check(void *arg);
static void pending(void *arg)
{
    static int tries;
    if (++tries >= 80) {
        puts("Download missing");
        emscripten_force_exit(1);
    }
    emscripten_async_call(check, arg, 100);
}

static void check(void *arg)
{
    emscripten_async_wget_data("drop/%E8%AE%A1%E5%88%92.md", arg, received, pending);
}

int main(void)
{
    if (!browser_download("计划.md", text, sizeof text - 1)) return 1;
    pending(NULL);
    emscripten_exit_with_live_runtime();
}
