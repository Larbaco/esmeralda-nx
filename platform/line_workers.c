/*
 * line_workers.c: line_workers.h on the Linux host: every job on the calling
 * thread, in order. The Switch's is platform/switch/nx_lines.c.
 */
#include "line_workers.h"

void line_workers_start(void (*job)(unsigned i), unsigned count)
{
    for (unsigned i = 0; i < count; i++)
        job(i);
}

void line_workers_finish(void)
{
}

bool line_workers_async(void)
{
    return false;
}

uint64_t line_workers_busy_ns(void)
{
    return 0;
}

void line_workers_shutdown(void)
{
}
