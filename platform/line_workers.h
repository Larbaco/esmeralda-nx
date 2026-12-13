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

/* Calls job(i) once for every i in [0, count), in any order and possibly at
 * once on several threads, and returns when every call has returned. Call
 * it from one thread only. */
void line_workers_run(void (*job)(unsigned i), unsigned count);

/* Stops and closes the worker threads, if any. line_workers_run starts them
 * again when it is next called. */
void line_workers_shutdown(void);

#endif /* LINE_WORKERS_H */
