#pragma once
#include "platform/worker.h"
#include <stdatomic.h>
#include <time.h>

typedef struct {
    Worker *worker;
    int (*fetch)(char tag[64]);
    atomic_int ready;
    time_t checked;
    char cached[64], received[64];
} UpdateCheck;

/* The check must outlive the process if the user quits during a request. */
void update_start(UpdateCheck *check, time_t now, int (*fetch)(char tag[64]));
const char *update_notice(UpdateCheck *check, const char *installed);
