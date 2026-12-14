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

/* Shows a BGR555 frame, width x 160 (video_init's width, or another after
 * frame_set_widescreen), and reads the keyboard: held gets the GBA keys
 * down (input.h bits). False when the user closed the window. */
bool video_present(const uint16_t *pixels, unsigned width, uint16_t *held);

/* The Switch scales the picture sharp (integer, then bilinear) or nearest;
 * other hosts have no choice and ignore it. */
void video_set_sharp_filter(bool sharp);
/* The pixels may still be being drawn when video_present is called (frame.h,
 * frame_sync_next_picture), on a host whose video_line_drawn takes the lines
 * as they come (the Switch's); a host that reads pixels itself has every line
 * drawn before (line_workers_async is false there). */

/* The lines of the picture the next video_present shows are about to be
 * drawn (video_line_drawn). Called on the game's thread. */
void video_picture_start(void);

/* Line `line` (width dots, BGR555) of the picture the next video_present
 * shows has been drawn. The line workers call it, on any thread and for
 * distinct lines at once, so a host can convert the picture for its texture
 * while it is drawn. */
void video_line_drawn(unsigned line, const uint16_t *row, unsigned width);

/* Waits out the rest of the frame period, GBATEK's 59.7275 Hz. */
void video_pace(void);

#endif /* VIDEO_H */
