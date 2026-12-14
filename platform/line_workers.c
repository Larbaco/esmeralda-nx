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

void line_workers_shutdown(void)
{
}
