/*
 * video_none.c: video.h without SDL2; only --headless runs.
 */
#include <stdio.h>

#include "video.h"

int video_init(unsigned width)
{
    (void)width;
    (void)fprintf(stderr, "video: built without SDL2; run with --headless\n");
    return -1;
}

void video_shutdown(void)
{
}

bool video_present(const uint16_t *pixels, unsigned width, uint16_t *held)
{
    (void)pixels;
    (void)width;
    *held = 0;
    return true;
}

void video_set_sharp_filter(bool sharp)
{
    (void)sharp;
}

void video_picture_start(void)
{
}

void video_line_drawn(unsigned line, const uint16_t *row, unsigned width)
{
    (void)line;
    (void)row;
    (void)width;
}

void video_pace(void)
{
}
