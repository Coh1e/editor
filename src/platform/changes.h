#pragma once
#include <stdint.h>
#include "worker.h"

/* One-shot notification. Each scan subscribes before enumerating directories
   and hands the completed set of subscriptions to the input loop. */
typedef struct Changes Changes;
Changes *changes_open(const char *root, int recursive);
Changes *changes_group(void);
void changes_include(Changes *changes, const char *path, int folder);
intptr_t changes_event(const Changes *changes);
int changes_partial(const Changes *changes);
/* Collect a scan before accessing its result. On Windows the subscription
   retains the sleeping issuer until changes_close. */
void changes_collect(Worker *worker, Changes **result);
void changes_close(Changes *changes);
