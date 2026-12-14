/*
 * line_workers.h: runs a frame's independent line jobs, on several cores
 * where the host has them to spare.
 *
 * The Switch build (platform/switch/nx_lines.c) runs them on this thread and
 * on worker threads on the other two application cores; every other build
 * (line_workers.c) runs them on this thread, in order.
 */
#ifndef LINE_WORKERS_H
#define LINE_WORKERS_H

#include <stdbool.h>
#include <stdint.h>

/* Starts calling job(i) once for every i in [0, count), in any order and
 * possibly at once on several threads, and returns: on the Switch at once,
 * with the workers running the jobs; elsewhere after running them all.
 * line_workers_finish runs the jobs not yet taken and returns when every
 * call has returned; the caller may do other work in between. Call both
 * from one thread only, in turn. */
void line_workers_start(void (*job)(unsigned i), unsigned count);
void line_workers_finish(void);

/* True when line_workers_start returns while the jobs run on other threads
 * (the Switch's workers started), false when it runs them itself. */
bool line_workers_async(void);

/* Nanoseconds the worker threads spent running jobs since the last call
 * (0 where the jobs run on the calling thread). */
uint64_t line_workers_busy_ns(void);

/* Stops and closes the worker threads, if any. line_workers_start starts
 * them again when it is next called. */
void line_workers_shutdown(void);

#endif /* LINE_WORKERS_H */
