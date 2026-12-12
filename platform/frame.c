/*
 * frame.c: one frame of GBA hardware time (frame.h).
 */
#include <stdio.h>
#include <stdlib.h>

#include "dma.h"
#include "frame.h"
#include "gba_irq.h"
#include "gba_memmap.h"
#include "gba_timing.h"
#include "input.h"
#include "interrupt.h"
#include "lcd_status.h"
#include "ppu.h"
#include "timer.h"

static struct {
    frame_host_hook host;
    uint32_t frames;
    bool reported_render_error;
    uint16_t pixels[FRAME_WIDTH * FRAME_HEIGHT];
} frame;

void frame_init(frame_host_hook host)
{
    frame.host = host;
    frame.frames = 0;
}

void frame_power_on(void)
{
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
    int result = ppu_render_line(line, &frame.pixels[(size_t)line * FRAME_WIDTH]);

    if (result != PPU_OK && !frame.reported_render_error) {
        (void)fprintf(stderr, "frame: ppu_render_line(%u) failed with %d (reported once)\n", line, result);
        frame.reported_render_error = true;
    }
}

void frame_run(void)
{
    for (uint16_t line = 0; line < LCD_VISIBLE_LINES; line++) {
        raise_and_dispatch(lcd_status_begin_line(line));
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

    frame.frames++;
    if (interrupt_halted()) {
        (void)fprintf(stderr, "frame: the interrupt controller halted on a Game Pak interrupt, as the GBA hangs\n");
        exit(1);
    }
    if (frame.host != NULL && !frame.host(frame.frames, frame.pixels))
        frame.host = NULL;
}
