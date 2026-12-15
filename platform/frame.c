/*
 * frame.c: one frame of GBA hardware time (frame.h).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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
#include "line_workers.h"
#include "m4a_output.h"
#include "ppu.h"
#include "psg.h"
#include "sound_grid.h"
#include "sound_mix.h"
#include "timer.h"
#include "video.h"
#ifdef __SWITCH__
#include "switch/nx_host.h"
#endif

/* Frames of sound queued before playback starts, so the device does not
 * starve on the first frames (uehlbran's frame.c). */
#define AUDIO_PREROLL_FRAMES 3u

static struct {
    frame_host_hook host;
    uint32_t frames;
    bool reported_render_error;
    bool skip_picture;
    bool sync_picture;   /* the host hook reads this frame's pixels (frame_sync_next_picture) */
    bool drawing;        /* a frame's lines are being drawn (draw_lines_start) */
    unsigned drawn;      /* the pixels[] they are drawn into */
    bool recording;
    bool check_lines; /* ESMERALDA_PPU_CHECK: deferred lines vs drawn at their moment */
    int widescreen_next; /* frame_set_widescreen's, -1 when none is waiting */
    uint32_t check_failures;
    uint32_t audio_frames_queued;
    int sound_speed;    /* the speed the sound clock last saw */
    int sound_phase;    /* frames since the sound engine last ran, mod sound_speed */
    bool sound_runs;    /* this frame runs the sound engine (PlatformSoundEngineRuns) */
    uint64_t stage_ns[FRAME_STAGE_COUNT];
    uint64_t hook_returned_ns; /* 0 before the first frame */
    struct sound_grid grid;
    struct sound_mix_state mix;
    uint16_t pixels[2][PPU_VIEW_WIDTH * FRAME_HEIGHT];
    uint16_t check_pixels[PPU_VIEW_WIDTH * FRAME_HEIGHT];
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
    frame.sound_speed = 1;
    frame.sound_phase = 0;
    frame.sound_runs = true;
    frame.check_lines = getenv("ESMERALDA_PPU_CHECK") != NULL;
    frame.sync_picture = true; /* until the host says what it reads */
    frame.widescreen_next = -1;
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

static void draw_lines_finish(void);

void frame_shutdown(void)
{
    draw_lines_finish();
    line_workers_shutdown();
    if (frame.check_lines)
        (void)fprintf(stderr, "frame: ESMERALDA_PPU_CHECK: %u frame(s) where a deferred line differed\n",
                      frame.check_failures);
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

/* The sound clock (include/platform/port_sound.h, patch 0180): at speed N
 * the sound engine and the mix run in the first of each N frames, so the
 * sound keeps the GBA's tempo and pitch in real time. A new speed starts a
 * new group at once. At 1x every frame runs them, as before. */
static void sound_clock_next_frame(void)
{
    const int speed = input_speed();

    if (speed != frame.sound_speed) {
        frame.sound_speed = speed;
        frame.sound_phase = 0;
#ifdef __SWITCH__
        nx_host_log("audio: tempo locked at speed %dx at frame %u", speed, (unsigned)frame.frames);
#else
        (void)fprintf(stderr, "audio: tempo locked at speed %dx at frame %u\n", speed, (unsigned)frame.frames);
#endif
    }
    frame.sound_runs = frame.sound_phase == 0;
    frame.sound_phase = (frame.sound_phase + 1) % speed;
}

int PlatformSoundEngineRuns(void)
{
    return frame.sound_runs;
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

static void report_render_error(const char *what, unsigned line, int result)
{
    if (result != PPU_OK && !frame.reported_render_error) {
        (void)fprintf(stderr, "frame: %s(%u) failed with %d (reported once)\n", what, line, result);
        frame.reported_render_error = true;
    }
}

/* A line's registers are captured at its moment in the frame and the line
 * is drawn after the last one (draw_lines_start). The pixels are the same:
 * between the lines only H-Blank DMA and the H-Blank and V-Count handlers
 * run, and in pret they write I/O registers only (the scanline effects, the
 * battle transitions), which the capture holds. VRAM, palette RAM and OAM
 * change at V-Blank and in game code; the lines are drawn from a copy of
 * VRAM and palette RAM taken after line 159 (ppu_draw_begin) and the OAM
 * read at line 0, so the workers draw them while V-Blank, the sound mix and,
 * unless the host hook reads the frame's pixels, the next frame run on this
 * thread: draw_lines_finish joins them before the next frame's lines are
 * drawn, or before the hook. Two pixel buffers keep the two frames apart.
 * ESMERALDA_PPU_CHECK=1 also draws each line at its moment and reports a
 * frame where the two differ. */
static void capture_line(uint16_t line)
{
    uint16_t *row = &frame.check_pixels[(size_t)line * ppu_line_width()];

    if (frame.check_lines)
        report_render_error("ppu_render_line", line, ppu_render_line(line, row));
    else
        report_render_error("ppu_capture_line", line, ppu_capture_line(line));
}

static void draw_captured(unsigned line)
{
    uint16_t *row = &frame.pixels[frame.drawn][(size_t)line * ppu_line_width()];

    report_render_error("ppu_draw_captured_line", line, ppu_draw_captured_line((uint16_t)line, row));
    video_line_drawn(line, row, ppu_line_width());
}

static void draw_lines_start(void)
{
    frame.drawn ^= 1u;
    ppu_draw_begin();
    video_picture_start();
    line_workers_start(draw_captured, LCD_VISIBLE_LINES);
    frame.drawing = true;
}

/* Takes the lines still left and waits for the rest; nothing when no frame
 * is being drawn. */
static void draw_lines_finish(void)
{
    if (!frame.drawing)
        return;
    line_workers_finish();
    frame.drawing = false;
    if (frame.check_lines
        && memcmp(frame.pixels[frame.drawn], frame.check_pixels,
                  sizeof frame.pixels[0][0] * ppu_line_width() * LCD_VISIBLE_LINES)) {
        if (frame.check_failures++ == 0)
            (void)fprintf(stderr, "frame: ESMERALDA_PPU_CHECK: frame %u differs\n", frame.frames + 1);
    }
}

void frame_skip_next_picture(bool skip)
{
    frame.skip_picture = skip;
}

void frame_sync_next_picture(bool sync)
{
    frame.sync_picture = sync;
}

void frame_set_widescreen(bool on)
{
    frame.widescreen_next = on;
}

static uint64_t now_ns(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

const uint64_t *frame_stage_ns(void)
{
    return frame.stage_ns;
}

void frame_run(void)
{
    const uint64_t start = now_ns();
    uint64_t t = start;

    frame.stage_ns[FRAME_STAGE_GAME] = frame.hook_returned_ns != 0 ? start - frame.hook_returned_ns : 0;
    sound_clock_next_frame();
    if (frame.widescreen_next >= 0) {
        draw_lines_finish();
        ppu_set_widescreen(frame.widescreen_next);
        frame.widescreen_next = -1;
    }
    for (uint16_t line = 0; line < LCD_VISIBLE_LINES; line++) {
        raise_and_dispatch(lcd_status_begin_line(line));
        if (!frame.skip_picture)
            capture_line(line);
        unsigned hblank = lcd_status_begin_hblank();
        (void)dma_run_timing(DMA_TIMING_HBLANK);
        raise_and_dispatch(hblank);
    }
    frame.stage_ns[FRAME_STAGE_LINES] = now_ns() - t;
    t += frame.stage_ns[FRAME_STAGE_LINES];
    draw_lines_finish(); /* the previous frame's, if it is still drawn */
    if (!frame.skip_picture)
        draw_lines_start();
    const uint64_t draw_start_ns = now_ns() - t;
    t += draw_start_ns;
    timer_advance(GBA_CYCLES_PER_FRAME);
    raise_and_dispatch(0);

    unsigned vblank = lcd_status_begin_line(LCD_LINE_VBLANK_START);
    ppu_latch_vblank();
    (void)dma_run_timing(DMA_TIMING_VBLANK);
    raise_and_dispatch(vblank);
    raise_and_dispatch(lcd_status_begin_line(LCD_LINE_GAME_LOGIC));
    frame.stage_ns[FRAME_STAGE_VBLANK] = now_ns() - t;
    t += frame.stage_ns[FRAME_STAGE_VBLANK];
    if (frame.sound_runs)
        mix_sound();
    frame.stage_ns[FRAME_STAGE_MIX] = now_ns() - t;
    t += frame.stage_ns[FRAME_STAGE_MIX];
    /* The hook reads the pixels, or the jobs ran inside start (no workers):
     * the frame is drawn before the hook. */
    if (frame.sync_picture || frame.check_lines || !line_workers_async())
        draw_lines_finish();
    frame.stage_ns[FRAME_STAGE_PPU] = draw_start_ns + (now_ns() - t);

    frame.frames++;
    if (interrupt_halted()) {
        (void)fprintf(stderr, "frame: the interrupt controller halted on a Game Pak interrupt, as the GBA hangs\n");
        exit(1);
    }
    if (frame.host != NULL
        && !frame.host(frame.frames, frame.skip_picture ? NULL : frame.pixels[frame.drawn], ppu_line_width()))
        frame.host = NULL;
    frame.hook_returned_ns = now_ns();
}
