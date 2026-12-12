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

/* Waits out the rest of the frame period, GBATEK's 59.7275 Hz. */
void video_pace(void);

#endif /* VIDEO_H */
