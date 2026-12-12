/*
 * frame.c: one frame of GBA hardware time (frame.h).
 */
#include <stdio.h>
#include <stdlib.h>

#include "audio.h"
#include "audio_dump.h"
#include "dma.h"
#include "frame.h"
#include "gba_irq.h"
#include "gba_memmap.h"
#include "gba_timing.h"
#include "input.h"
#include "interrupt.h"
#include "lcd_status.h"
#include "m4a_output.h"
#include "ppu.h"
#include "psg.h"
#include "sound_grid.h"
#include "sound_mix.h"
#include "timer.h"

/* Frames of sound queued before playback starts, so the device does not
 * starve on the first frames (uehlbran's frame.c). */
#define AUDIO_PREROLL_FRAMES 3u

static struct {
    frame_host_hook host;
    uint32_t frames;
    bool reported_render_error;
    bool skip_picture;
    bool recording;
    uint32_t audio_frames_queued;
    struct sound_grid grid;
    struct sound_mix_state mix;
    uint16_t pixels[PPU_VIEW_WIDTH * FRAME_HEIGHT];
    int8_t fifo_a[SOUND_GRID_MAX_SAMPLES_PER_FRAME];
    int8_t fifo_b[SOUND_GRID_MAX_SAMPLES_PER_FRAME];
    int16_t psg[SOUND_GRID_MAX_SAMPLES_PER_FRAME * 2];
    int16_t mixed[SOUND_GRID_MAX_SAMPLES_PER_FRAME * 2];
} frame;

int frame_init(frame_host_hook host, bool audio_to_device, const char *audio_dump_path)
{
    frame.host = host;
    frame.frames = 0;
    frame.audio_frames_queued = 0;
    if (psg_init(FRAME_AUDIO_RATE_HZ) != PSG_OK) {
        (void)fprintf(stderr, "frame: psg_init failed\n");
        return -1;
    }
    if (audio_init(FRAME_AUDIO_RATE_HZ, audio_to_device ? AUDIO_DEVICE : AUDIO_SILENT) != 0) {
        (void)fprintf(stderr, "frame: audio_init failed\n");
        return -1;
    }
    if (audio_dump_path != NULL) {
        if (audio_dump_start(audio_dump_path, FRAME_AUDIO_RATE_HZ) != 0)
            return -1;
        frame.recording = true;
    }
    return 0;
}

void frame_shutdown(void)
{
    if (frame.recording)
        (void)audio_dump_finish();
    frame.recording = false;
    audio_shutdown();
    psg_shutdown();
}

/* One frame of sound on the 65536 Hz grid: the FIFOs read the m4a engine's
 * PCM ring as their DMAs would, the PSG renders the four GB channels from
 * their registers, and SOUNDCNT_H/X mix them (uehlbran's frame.c). */
static void mix_sound(void)
{
    const struct sound_grid_frame grid = sound_grid_next_frame(&frame.grid);
    struct m4a_output_frame fifo;
    const bool has_fifo = m4a_output_current_frame(&fifo);

    if (has_fifo) {
        sound_grid_hold_fifo(&grid, fifo.fifo_a, fifo.samples, frame.fifo_a);
        sound_grid_hold_fifo(&grid, fifo.fifo_b, fifo.samples, frame.fifo_b);
    }
    if (psg_generate(frame.psg, grid.samples) != grid.samples) {
        (void)fprintf(stderr, "frame: psg_generate did not produce %zu samples\n", grid.samples);
        exit(1);
    }
    struct sound_mix_registers registers = {
        .soundcnt_h = *gba_io_u16(GBA_SOUNDCNT_H_OFFSET),
        .soundcnt_x = *gba_io_u16(GBA_SOUNDCNT_X_OFFSET),
    };
    sound_mix(&frame.mix, &registers, has_fifo ? frame.fifo_a : NULL, has_fifo ? frame.fifo_b : NULL, frame.psg,
              frame.mixed, grid.samples);
    if (audio_queue(frame.mixed, grid.samples) != 0)
        (void)fprintf(stderr, "frame: audio_queue failed\n");
    if (frame.recording && audio_dump_append(frame.mixed, grid.samples) != 0)
        frame.recording = false;
    if (++frame.audio_frames_queued == AUDIO_PREROLL_FRAMES)
        (void)audio_set_paused(false);
}

void frame_power_on(void)
{
    /* The wide view is the game's to show again (power-on and SoftReset). */
    ppu_wide_hide();
    (void)lcd_status_begin_line(LCD_LINE_GAME_LOGIC);
    /* KEYINPUT reads "no key": a zeroed register would be every key held,
     * and the first ReadKeys would see A+B+Start+Select (soft reset). */
    input_write_keyinput(0);
}

uint32_t frame_count(void)
{
    return frame.frames;
}

/* Raises the interrupts in `requested` (1u << enum gba_irq each) and runs
 * the handlers, as the CPU would take them here. */
static void raise_and_dispatch(unsigned requested)
{
    for (unsigned source = 0; source < GBA_IRQ_COUNT; source++) {
        if (requested & (1u << source))
            interrupt_raise((enum gba_irq)source);
    }
    (void)interrupt_dispatch();
}

static void draw_line(uint16_t line)
{
    int result = ppu_render_line(line, &frame.pixels[(size_t)line * ppu_line_width()]);

    if (result != PPU_OK && !frame.reported_render_error) {
        (void)fprintf(stderr, "frame: ppu_render_line(%u) failed with %d (reported once)\n", line, result);
        frame.reported_render_error = true;
    }
}

void frame_skip_next_picture(bool skip)
{
    frame.skip_picture = skip;
}

void frame_run(void)
{
    for (uint16_t line = 0; line < LCD_VISIBLE_LINES; line++) {
        raise_and_dispatch(lcd_status_begin_line(line));
        if (!frame.skip_picture)
            draw_line(line);
        unsigned hblank = lcd_status_begin_hblank();
        (void)dma_run_timing(DMA_TIMING_HBLANK);
        raise_and_dispatch(hblank);
    }
    timer_advance(GBA_CYCLES_PER_FRAME);
    raise_and_dispatch(0);

    unsigned vblank = lcd_status_begin_line(LCD_LINE_VBLANK_START);
    ppu_latch_vblank();
    (void)dma_run_timing(DMA_TIMING_VBLANK);
    raise_and_dispatch(vblank);
    raise_and_dispatch(lcd_status_begin_line(LCD_LINE_GAME_LOGIC));
    mix_sound();

    frame.frames++;
    if (interrupt_halted()) {
        (void)fprintf(stderr, "frame: the interrupt controller halted on a Game Pak interrupt, as the GBA hangs\n");
        exit(1);
    }
    if (frame.host != NULL
        && !frame.host(frame.frames, frame.skip_picture ? NULL : frame.pixels, ppu_line_width()))
        frame.host = NULL;
}
