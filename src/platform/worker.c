#include "worker.h"
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#endif

struct Worker {
    void (*task)(void *);
    void *context;
#ifdef _WIN32
    HANDLE thread, ready, stop;
#else
    pthread_t thread;
    int pipefd[2];
#endif
};

#ifdef _WIN32
static unsigned __stdcall run(void *owner)
#else
static void *run(void *owner)
#endif
{
    Worker *job = owner;
    job->task(job->context);
#ifdef _WIN32
    if (job->ready) {
        SetEvent(job->ready);
        WaitForSingleObject(job->stop, INFINITE);
    }
#else
    while (write(job->pipefd[1], "!", 1) < 0 && errno == EINTR) {
    }
#endif
    return 0;
}

static Worker *start(void (*task)(void *), void *context, int watch)
{
    Worker *job = calloc(1, sizeof *job);
    if (!job) return NULL;
    job->task = task;
    job->context = context;
#ifdef _WIN32
    if (watch) {
        job->ready = CreateEventW(NULL, TRUE, FALSE, NULL);
        job->stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    }
    if (!watch || (job->ready && job->stop))
        job->thread = (HANDLE)_beginthreadex(NULL, 0, run, job, 0, NULL);
    if (!job->thread) {
        if (job->ready) CloseHandle(job->ready);
        if (job->stop) CloseHandle(job->stop);
        free(job);
        return NULL;
    }
#else
    (void)watch;
    if (pipe(job->pipefd)) {
        free(job);
        return NULL;
    }
    /* Keep resize and termination signals on the terminal thread. */
    sigset_t block, old;
    sigemptyset(&block);
    sigaddset(&block, SIGWINCH);
    sigaddset(&block, SIGTERM);
    sigaddset(&block, SIGHUP);
    sigaddset(&block, SIGINT);
    int masked = !pthread_sigmask(SIG_BLOCK, &block, &old);
    int failed = pthread_create(&job->thread, NULL, run, job);
    if (masked) pthread_sigmask(SIG_SETMASK, &old, NULL);
    if (failed) {
        close(job->pipefd[0]);
        close(job->pipefd[1]);
        free(job);
        return NULL;
    }
#endif
    return job;
}

Worker *worker_start(void (*task)(void *), void *context)
{
    return start(task, context, 0);
}

Worker *worker_start_watch(void (*task)(void *), void *context)
{
    return start(task, context, 1);
}

Worker *worker_collect_watch(Worker *job)
{
#ifdef _WIN32
    /* FindFirstChangeNotification needs the issuing thread to stay alive.
       The waiting thread never touches the published task context again. */
    if (job && job->ready) {
        WaitForSingleObject(job->ready, INFINITE);
        return job;
    }
#endif
    worker_join(job);
    return NULL;
}

intptr_t worker_event(const Worker *job)
{
    if (!job) return -1;
#ifdef _WIN32
    return (intptr_t)(job->ready ? job->ready : job->thread);
#else
    return job->pipefd[0];
#endif
}

void worker_join(Worker *job)
{
    if (!job) return;
#ifdef _WIN32
    if (job->stop) SetEvent(job->stop);
    WaitForSingleObject(job->thread, INFINITE);
    CloseHandle(job->thread);
    if (job->ready) CloseHandle(job->ready);
    if (job->stop) CloseHandle(job->stop);
#else
    pthread_join(job->thread, NULL);
    close(job->pipefd[0]);
    close(job->pipefd[1]);
#endif
    free(job);
}
