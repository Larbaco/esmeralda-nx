/*
 * video.h: the window (SDL2), its keyboard, and real-time pacing.
 *
 * With no SDL2 (ESMERALDA_SDL off) video_init fails and only --headless
 * runs work.
 */
#ifndef VIDEO_H
#define VIDEO_H

#include <stdbool.h>
#include <stdint.h>

/* A window for width x 160 frames (240, or the wide view's 284). */
int video_init(unsigned width);
void video_shutdown(void);

/* Shows a BGR555 frame of video_init's size and reads the keyboard: held
 * gets the GBA keys down (input.h bits). False when the user closed the
 * window. */
bool video_present(const uint16_t *pixels, uint16_t *held);

/* Line `line` (width dots, BGR555) of the picture the next video_present
 * shows has been drawn. The line workers call it, on any thread and for
 * distinct lines at once, so a host can convert the picture for its texture
 * while it is drawn. */
void video_line_drawn(unsigned line, const uint16_t *row, unsigned width);

/* Waits out the rest of the frame period, GBATEK's 59.7275 Hz. */
void video_pace(void);

#endif /* VIDEO_H */
