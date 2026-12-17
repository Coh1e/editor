#pragma once
#include <stdint.h>

typedef struct Worker Worker;
Worker *worker_start(void (*task)(void *), void *context);
/* A watch task publishes completion before releasing thread-bound watches.
   Collect once, then join the returned owner when closing the watches. */
Worker *worker_start_watch(void (*task)(void *), void *context);
Worker *worker_collect_watch(Worker *job);
intptr_t worker_event(const Worker *worker);
void worker_join(Worker *worker);
