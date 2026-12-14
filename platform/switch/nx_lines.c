/* line_workers.h on the Switch: the jobs run on the calling thread (the
 * game's, core 0) and on two worker threads, one on each of the other
 * application cores (1 and 2).
 *
 * line_workers_start wakes the workers and returns; line_workers_finish
 * takes the jobs still left on the calling thread, then waits for the jobs
 * the workers are still running (spinning: a job is a PPU line, tens of
 * microseconds). Each thread takes the next job from a shared counter until
 * none is left, so a worker that wakes late only takes fewer jobs. The workers sleep on a condition variable between
 * calls, woken by a call number that changes.
 * They run at the game's priority, below the audio thread on core 1 (0x2A)
 * and above the log writer on core 2 (0x30).
 *
 * A worker counts itself busy before it takes a job, so once the caller has
 * seen every job taken and no worker busy, no job of this call is running
 * or will start. A worker woken for an earlier call that takes a job of a
 * later one runs it correctly: the jobs are published before the counter is
 * reset.
 */
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#include <switch.h>

#include "line_workers.h"
#include "nx_host.h"

#define WORKERS 2
#define WORKER_STACK 0x10000
#define WORKER_PRIORITY 0x2C /* the main thread's */

static struct {
    Thread thread[WORKERS];
    Mutex lock;
    CondVar wake;
    uint64_t call; /* under lock: line_workers_start calls so far */
    bool quit;     /* under lock */
    int started;   /* workers running; -1: they failed to start */
    atomic_uint taken[WORKERS]; /* jobs each worker ran, for the exit log */
    void (*job)(unsigned i);
    unsigned count;
    atomic_uint next;
    atomic_uint busy;
    _Atomic uint64_t busy_ticks; /* system ticks the workers spent in calls, for frames.csv */
} s;

static unsigned take_jobs(void)
{
    unsigned ran = 0;

    for (;; ran++) {
        unsigned i = atomic_fetch_add(&s.next, 1);
        if (i >= s.count)
            return ran;
        s.job(i);
    }
}

static void worker_main(void *arg)
{
    const unsigned n = (unsigned)(uintptr_t)arg;
    uint64_t seen = 0;

    for (;;) {
        mutexLock(&s.lock);
        while (s.call == seen && !s.quit)
            condvarWait(&s.wake, &s.lock);
        seen = s.call;
        const bool quit = s.quit;
        mutexUnlock(&s.lock);
        if (quit)
            return;
        const uint64_t t = armGetSystemTick();
        atomic_fetch_add(&s.busy, 1);
        atomic_fetch_add(&s.taken[n], take_jobs());
        atomic_fetch_sub(&s.busy, 1);
        atomic_fetch_add(&s.busy_ticks, armGetSystemTick() - t);
    }
}

static void start_workers(void)
{
    int n = 0;

    mutexInit(&s.lock);
    condvarInit(&s.wake);
    s.quit = false;
    for (; n < WORKERS; n++) {
        Result rc = threadCreate(&s.thread[n], worker_main, (void *)(uintptr_t)n, NULL, WORKER_STACK,
                                 WORKER_PRIORITY, 1 + n);
        if (R_FAILED(rc)) {
            nx_host_log("lines: worker %d on core %d failed rc=0x%x", n, 1 + n, (unsigned)rc);
            break;
        }
        rc = threadStart(&s.thread[n]);
        if (R_FAILED(rc)) {
            threadClose(&s.thread[n]);
            nx_host_log("lines: worker %d start failed rc=0x%x", n, (unsigned)rc);
            break;
        }
    }
    s.started = n > 0 ? n : -1;
    nx_host_log("lines: %d worker thread(s) on cores 1-%d, with the game's on core 0", n, n);
}

void line_workers_start(void (*job)(unsigned i), unsigned count)
{
    if (s.started == 0)
        start_workers();
    s.job = job;
    s.count = count;
    atomic_store(&s.next, 0);
    if (s.started > 0) {
        mutexLock(&s.lock);
        s.call++;
        condvarWakeAll(&s.wake);
        mutexUnlock(&s.lock);
    }
}

void line_workers_finish(void)
{
    take_jobs();
    while (atomic_load(&s.busy) != 0) {
    }
}

bool line_workers_async(void)
{
    return s.started > 0;
}

uint64_t line_workers_busy_ns(void)
{
    return armTicksToNs(atomic_exchange(&s.busy_ticks, 0));
}

void line_workers_shutdown(void)
{
    if (s.started <= 0) {
        s.started = 0;
        return;
    }
    mutexLock(&s.lock);
    s.quit = true;
    condvarWakeAll(&s.wake);
    mutexUnlock(&s.lock);
    for (int n = 0; n < s.started; n++) {
        Result wait = threadWaitForExit(&s.thread[n]);
        Result close = threadClose(&s.thread[n]);
        nx_host_log("exit: line worker %d ran %u jobs, joined (rc=0x%x) and closed (rc=0x%x)", n,
                    atomic_load(&s.taken[n]), (unsigned)wait, (unsigned)close);
    }
    s.started = 0;
}
