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

int video_init(void);
void video_shutdown(void);

/* Shows a 240x160 BGR555 frame and reads the keyboard: held gets the GBA
 * keys down (input.h bits). False when the user closed the window. */
bool video_present(const uint16_t *pixels, uint16_t *held);

/* Waits out the rest of the frame period, GBATEK's 59.7275 Hz. */
void video_pace(void);

#endif /* VIDEO_H */
