/*
 * frame.h: one frame of GBA hardware time, run at the game's frame boundary.
 *
 * The game calls VBlankIntrWait once per frame (main.c's WaitForVBlank);
 * bios_control.c calls frame_run until the V-Blank handler has run. A frame
 * runs lines 0-159 (each line's VCount match, the PPU drawing the line,
 * H-Blank DMA and the H-Blank interrupt), the timers for a frame of cycles,
 * V-Blank (DMA, interrupt, the game's VBlankIntr) and line 161, where game
 * code runs. Then the host part: present or capture the picture, read the
 * keys, store the save, pace. The order follows uehlbran's frame.c (MIT;
 * THIRD_PARTY.md), which follows GBATEK "LCD Dimensions and Timings".
 */
#ifndef FRAME_H
#define FRAME_H

#include <stdbool.h>
#include <stdint.h>

#define FRAME_HEIGHT 160

/* Called after each frame, with the frame's number (1 = the first frame)
 * and its picture (BGR555, width x FRAME_HEIGHT: ppu_line_width(), 240, or
 * the wide view's 284), or NULL when the frame ran without drawing it
 * (frame_skip_next_picture). It returns false to end the run. */
typedef bool (*frame_host_hook)(uint32_t frame, const uint16_t *pixels, unsigned width);

/* GBATEK SOUNDBIAS mode 1: the sound unit samples at 65536 Hz. */
#define FRAME_AUDIO_RATE_HZ 65536u

/* Starts the frame loop. audio_to_device: play the sound (else it is mixed
 * and dropped, or only recorded); audio_dump_path: also write it as a WAV
 * file, or NULL. 0, or -1 if the sound could not start. */
int frame_init(frame_host_hook host, bool audio_to_device, const char *audio_dump_path);

/* Ends the WAV recording and the audio output. */
void frame_shutdown(void);

/* What the hardware shows before the game's first instruction: VCOUNT in
 * V-Blank, no keys held. */
void frame_power_on(void);

/* Fast-forward: the next frame runs without drawing its picture (the host
 * shows at most one frame per display refresh). Interrupts, DMA, timers
 * and sound run as usual, and the PPU keeps no state from line to line that
 * V-Blank does not latch again, so the frame after draws correctly. The
 * host hook then gets no picture. */
void frame_skip_next_picture(bool skip);

/* Whether the host hook reads the next frame's pixels itself (a screenshot,
 * a replay's check). If not, they may still be being drawn on other threads
 * when the hook runs: the hook passes them on (video_present) without
 * reading them, and the frame after next does not start drawing until they
 * are done. */
void frame_sync_next_picture(bool sync);

/* Widescreen on or off (ppu_set_widescreen) from the next frame on. The
 * frame being drawn keeps its width: the change waits for its lines. */
void frame_set_widescreen(bool on);

/* One frame (bios_control.c's frame hook). */
void frame_run(void);

/* Where the last frame's time went, in nanoseconds (CLOCK_MONOTONIC). Read
 * in the host hook, they are the frame being presented. */
enum frame_stage {
    FRAME_STAGE_GAME,   /* game code since the previous frame's host hook returned */
    FRAME_STAGE_LINES,  /* lines 0-159: V-Count and H-Blank handlers, H-Blank DMA, line capture */
    FRAME_STAGE_PPU,    /* this thread's part of drawing the captured lines: finishing the
                         * previous frame's, the copy of VRAM and palette RAM, starting the
                         * workers, and when the hook reads the pixels the lines still left
                         * and the wait for the workers */
    FRAME_STAGE_VBLANK, /* timers, V-Blank DMA and handlers (the game's VBlankIntr) */
    FRAME_STAGE_MIX,    /* the frame's sound on the 65536 Hz grid, queued to the host */
    FRAME_STAGE_COUNT
};
const uint64_t *frame_stage_ns(void);

uint32_t frame_count(void);

/* The game's question (include/platform/port_sound.h, patch 0180): non-zero
 * when this frame runs the sound engine, every frame at 1x and the first of
 * each N at speed N. Its V-Count and V-Blank handlers then run m4a and the
 * frame mixes its sound; the other frames make no sound, so the sound keeps
 * the GBA's tempo in real time. */
int PlatformSoundEngineRuns(void);

#endif /* FRAME_H */
