/*
 * trace.c: --trace PATH, a line for every frame in which what the game is
 * doing changed: the main callback (by symbol name; the executable exports
 * its symbols), the map, the player's map position, whether field controls
 * are locked, and whether the frame was wide (ppu.h). For writing scripted
 * runs (tools/evidence/g3.sh) and checking them, without screenshots.
 */
#define _GNU_SOURCE
#ifndef __SWITCH__
#include <dlfcn.h>
#endif
#include <stdio.h>
#include <string.h>

#include "global.h"
#include "main.h"
#include "script.h"

#include "ppu.h"
#include "trace.h"

static struct {
    FILE *out;
    char last[160];
} trace;

int trace_open(const char *path)
{
    trace.out = fopen(path, "w");
    if (trace.out == NULL) {
        (void)fprintf(stderr, "esmeralda: cannot write the trace %s\n", path);
        return -1;
    }
#ifdef __SWITCH__
    /* Written at the end: a write to sdmc: is a file-system call that would
     * stall the frame it lands in (tools/nx-g2.sh measures those frames). */
    (void)setvbuf(trace.out, NULL, _IOFBF, 64 * 1024);
#else
    /* A line at a time, so a run the watchdog or a crash ends keeps it. */
    (void)setvbuf(trace.out, NULL, _IOLBF, 0);
#endif
    (void)fputs("# frame callback2 map(group.num) x y locked wide\n", trace.out);
    return 0;
}

void trace_close(void)
{
    if (trace.out != NULL)
        (void)fclose(trace.out);
    trace.out = NULL;
}

void trace_frame(uint32_t frame)
{
    char line[sizeof trace.last];

    if (trace.out == NULL)
        return;
    const char *callback = "-";
    if (gMain.callback2 != NULL) {
#ifdef __SWITCH__
        callback = "?"; /* no dladdr in libnx */
#else
        Dl_info info;
        callback = dladdr((void *)gMain.callback2, &info) && info.dli_sname != NULL ? info.dli_sname : "?";
#endif
    }
    if (gSaveBlock1Ptr == NULL) /* before the save blocks are placed */
        (void)snprintf(line, sizeof line, "%s - - - - %d", callback, ppu_frame_is_wide());
    else
        (void)snprintf(line, sizeof line, "%s %u.%u %d %d %d %d", callback, gSaveBlock1Ptr->location.mapGroup,
                       gSaveBlock1Ptr->location.mapNum, gSaveBlock1Ptr->pos.x, gSaveBlock1Ptr->pos.y,
                       ArePlayerFieldControlsLocked(), ppu_frame_is_wide());
    if (strcmp(line, trace.last) == 0)
        return;
    (void)strcpy(trace.last, line);
    (void)fprintf(trace.out, "%u %s\n", frame, line);
}
