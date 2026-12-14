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

/* Starts calling job(i) once for every i in [0, count), in any order and
 * possibly at once on several threads, and returns: on the Switch at once,
 * with the workers running the jobs; elsewhere after running them all.
 * line_workers_finish runs the jobs not yet taken and returns when every
 * call has returned; the caller may do other work in between. Call both
 * from one thread only, in turn. */
void line_workers_start(void (*job)(unsigned i), unsigned count);
void line_workers_finish(void);

/* Stops and closes the worker threads, if any. line_workers_start starts
 * them again when it is next called. */
void line_workers_shutdown(void);

#endif /* LINE_WORKERS_H */
