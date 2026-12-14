/*
 * trace.c: --trace PATH, a line for every frame in which what the game is
 * doing changed: the main callback (by name, replay_symbols.h), the map, the player's map position, whether field controls
 * are locked, and whether the frame was wide (ppu.h). For writing scripted
 * runs (tools/evidence/g3.sh) and checking them, without screenshots.
 *
 * On the Switch every run also logs a "scene:" line in boot.log whenever the
 * main callback, the map or the frame's width changes (not the position),
 * with or without --trace. A test on the console then shows which frames of
 * frames.csv were a battle, a menu or the field. boot.log is written by the
 * log thread and survives the game being closed from HOME; a buffered
 * --trace file does not.
 */
#include <stdio.h>
#include <string.h>

#include "global.h"
#include "main.h"
#include "script.h"

#include "ppu.h"
#include "replay_symbols.h"
#include "trace.h"
#ifdef __SWITCH__
#include "switch/nx_host.h"
#endif

static struct {
    FILE *out;
    char last[160];
    char last_scene[160];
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

#ifndef __SWITCH__
    if (trace.out == NULL)
        return;
#endif
    const char *callback = "-";
    if (gMain.callback2 != NULL) {
        callback = replay_symbol_name((const void *)gMain.callback2);
        if (callback == NULL)
            callback = "?";
    }
    if (gSaveBlock1Ptr == NULL) /* before the save blocks are placed */
        (void)snprintf(line, sizeof line, "%s - - - - %d", callback, ppu_frame_is_wide());
    else
        (void)snprintf(line, sizeof line, "%s %u.%u %d %d %d %d", callback, gSaveBlock1Ptr->location.mapGroup,
                       gSaveBlock1Ptr->location.mapNum, gSaveBlock1Ptr->pos.x, gSaveBlock1Ptr->pos.y,
                       ArePlayerFieldControlsLocked(), ppu_frame_is_wide());
#ifdef __SWITCH__
    {
        char scene[sizeof trace.last_scene];

        if (gSaveBlock1Ptr == NULL)
            (void)snprintf(scene, sizeof scene, "%s - wide=%d", callback, ppu_frame_is_wide());
        else
            (void)snprintf(scene, sizeof scene, "%s map=%u.%u wide=%d", callback, gSaveBlock1Ptr->location.mapGroup,
                           gSaveBlock1Ptr->location.mapNum, ppu_frame_is_wide());
        if (strcmp(scene, trace.last_scene) != 0) {
            (void)strcpy(trace.last_scene, scene);
            nx_host_log("scene: frame %u %s", frame, scene);
        }
    }
    if (trace.out == NULL)
        return;
#endif
    if (strcmp(line, trace.last) == 0)
        return;
    (void)strcpy(trace.last, line);
    (void)fprintf(trace.out, "%u %s\n", frame, line);
}
