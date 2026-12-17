/* Temporary workaround for two Rust 1.100.1 fat-LTO staticlibs. llvm-objcopy
 * cannot rename wasm symbols. Only operate on a copy and preserve every offset.
 * Re-index the result with the target's ranlib before linking. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int isolate(unsigned char *p, size_t size)
{
    const char personality[] = "rust_eh_personality";
    const char prefix[] = "_RNvNtCs";
    const char suffix[] = "_3std9panicking11EMPTY_PANIC";
    size_t eh = 0, panic = 0;
    if (size < 8 || memcmp(p, "!<arch>\n", 8)) return 0;
    for (size_t i = 8; i < size; i++) {
        if (p[i] == 'r' && size - i >= sizeof personality - 1 &&
            !memcmp(p + i, personality, sizeof personality - 1)) {
            memcpy(p + i, "ratx", 4);
            eh++;
        } else if (p[i] == '_' && size - i >= sizeof prefix - 1 &&
                   !memcmp(p + i, prefix, sizeof prefix - 1)) {
            size_t j = i + sizeof prefix - 1;
            while (j < size && j - i < 32 && p[j] &&
                   strchr("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", p[j]))
                j++;
            if (size - j >= sizeof suffix - 1 && !memcmp(p + j, suffix, sizeof suffix - 1)) {
                memcpy(p + i, "RT", 2);
                panic++;
            }
        }
    }
    return eh && panic;
}

int main(int argc, char **argv)
{
    if (argc != 3 || !strcmp(argv[1], argv[2])) return 1;
    FILE *in = fopen(argv[1], "rb");
    if (!in || fseek(in, 0, SEEK_END)) return 1;
    long len = ftell(in);
    if (len <= 0 || fseek(in, 0, SEEK_SET)) return 1;
    size_t n = (size_t)len;
    unsigned char *data = malloc(n);
    if (!data || fread(data, 1, n, in) != n || fclose(in)) return 1;
    if (!isolate(data, n)) {
        fputs("Unrecognized Rust archive. Supply a compatible XIE_RATEX_ARCHIVE.\n", stderr);
        return 1;
    }
    FILE *out = fopen(argv[2], "wb");
    if (!out || fwrite(data, 1, n, out) != n || fclose(out)) return 1;
    free(data);
    return 0;
}
