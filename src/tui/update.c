#include "update.h"
#include "theme.h"
#include "platform/notes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char cache_file[] = "release-check.txt";

/* Compare decimal components by length, without integer overflow. */
static int newer(const char *a, const char *b)
{
    if (*a == 'v') a++;
    int order = 0;
    for (int i = 0; i < 3; i++) {
        size_t x = strspn(a, "0123456789"), y = strspn(b, "0123456789");
        if (!x || !y || (x > 1 && *a == '0') || (y > 1 && *b == '0')) return 0;
        if (!order) order = x == y ? memcmp(a, b, x) : x > y ? 1 : -1;
        a += x;
        b += y;
        if (i == 2) return !*a && !*b && order > 0;
        if (*a++ != '.' || *b++ != '.') return 0;
    }
    return 0;
}

static void request(void *context)
{
    UpdateCheck *check = context;
    if (!check->fetch(check->received)) check->received[0] = 0;
    atomic_store(&check->ready, 1);
}

static int remember(UpdateCheck *check)
{
    char data[96];
    snprintf(data, sizeof data, "%lld %s\n", (long long)check->checked, check->cached);
    return term_save_choice(cache_file, data);
}

void update_start(UpdateCheck *check, time_t now, int (*fetch)(char tag[64]))
{
    if (now <= 0 || !term_updates_enabled()) return;
    char *path = term_preference_file(cache_file);
    FILE *fp = path ? note_open(path) : NULL;
    free(path);
    if (fp) {
        char buf[96];
        size_t n = fread(buf, 1, sizeof buf - 1, fp);
        fclose(fp);
        buf[n] = 0;
        char *end;
        long long stamp = strtoll(buf, &end, 10);
        if (*end == ' ' && stamp > 0 && stamp <= (long long)now) {
            char *tag = end + 1;
            tag[strcspn(tag, "\r\n")] = 0;
            if (strlen(tag) < sizeof check->cached && newer(tag, "0.0.0"))
                strcpy(check->cached, tag);
            if ((long long)now - stamp < 86400) return;
        }
    }
    /* Record attempts even on failure or early exit. Never pass editor data to the worker. */
    check->checked = now;
    check->fetch = fetch;
    atomic_init(&check->ready, 0);
    if (remember(check)) check->worker = worker_start(request, check);
}

const char *update_notice(UpdateCheck *check, const char *installed)
{
    if (check->worker && atomic_load(&check->ready)) {
        worker_join(check->worker);
        check->worker = NULL;
        if (newer(check->received, "0.0.0")) {
            strcpy(check->cached, check->received);
            remember(check);
        }
    }
    return newer(check->cached, installed) ? check->cached : NULL;
}
