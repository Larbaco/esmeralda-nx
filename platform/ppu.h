/*
 * ppu.h: the GBA LCD video controller's drawing, one scanline at a time.
 *
 * Stands in for the picture-processing half of the GBA's LCD controller,
 * GBATEK "LCD Video Controller"
 * (https://problemkaputt.de/gbatek.htm#gbalcdvideocontroller). The hardware
 * composes each of the 160 visible lines from up to four backgrounds, the 128
 * OBJs in OAM, the windows and the colour special effects, reading VRAM,
 * palette RAM, OAM and the LCD I/O registers as it goes. This module does the
 * same from the mapped GBA regions (gba_memmap.h), one line per call, so a
 * register the game changes between lines (HBlank DMA to BGxHOFS, an HBlank
 * handler writing WIN0H) takes effect on the next line as on hardware.
 *
 * Supported: BG modes 0 and 1, the only modes the game sets (src/ sets
 * DISPCNT_MODE_0 and DISPCNT_MODE_1 only). Modes 2 to 7 draw a black line
 * and return PPU_ERR_UNSUPPORTED_MODE. Written from GBATEK, clean room; the
 * reference ports' renderers are derived from GPL code and were not read
 * (docs/C-RULES.md, licensing). Where GBATEK is silent or ambiguous the
 * choice made is written next to the code that makes it.
 *
 * WHO DOES WHAT. The frame loop owns time: it sets VCOUNT and the DISPSTAT
 * H-Blank, V-Blank and V-Counter flags, runs HBlank DMA and the HBlank and
 * VCount handlers between lines, and calls ppu_latch_vblank() at the start of
 * each VBlank. This module owns drawing only: ppu_render_line() reads the
 * registers and never writes any GBA region (in particular not VCOUNT or
 * DISPSTAT). Call order per frame: ppu_render_line(0) .. ppu_render_line(159),
 * each exactly once and in order, then ppu_latch_vblank(); the BG2/BG3
 * internal affine reference points advance once per rendered line, as on
 * hardware.
 *
 * Single-threaded, except ppu_draw_captured_line (below): call from the
 * thread that runs the game.
 */
#ifndef PPU_H
#define PPU_H

#include <stdbool.h>
#include <stdint.h>

/* GBATEK "LCD Dimensions and Timings": 240 visible dots per line, 160 visible lines. */
#define PPU_SCREEN_WIDTH 240
#define PPU_SCREEN_HEIGHT 160

enum ppu_error {
    PPU_OK = 0,
    PPU_ERR_NOT_INITIALIZED = -1, /* ppu_render_line() before ppu_init() or after ppu_shutdown() */
    PPU_ERR_BAD_LINE = -2,        /* line >= PPU_SCREEN_HEIGHT; nothing is written */
    PPU_ERR_NULL_OUTPUT = -3,     /* out is NULL; nothing is written */
    PPU_ERR_UNSUPPORTED_MODE = -4 /* DISPCNT BG mode 2 to 7; the line is written black */
};

/* Resets the module and latches the affine reference points from the
 * registers as a VBlank would. Returns PPU_OK. Calling it again resets again. */
int ppu_init(void);

/* Ends the module; ppu_render_line() fails until the next ppu_init(). Safe
 * to call at any time, including before init and more than once. Owns no
 * resource. */
void ppu_shutdown(void);

/* Called by the frame loop at the start of VBlank, before any line of the
 * next frame: copies the BG2X, BG2Y, BG3X and BG3Y reference points to the
 * internal registers the next frame's line 0 starts from, as the hardware
 * does (GBATEK "LCD I/O BG Rotation/Scaling", Internal Reference Point
 * Registers). A write to one of those registers after this call and before
 * line 0 (the game's VBlank handler flushing its buffered registers) is
 * picked up at line 0 as well. Writes are noticed by their value changing
 * (the registers are plain memory): rewriting the value already there is not
 * a re-copy, as it is on hardware. The game never does that mid-frame; a
 * future H-Blank effect that needs it wants a write hook in the I/O write
 * path (DMA to 0x04000028-0x0400003C), not this comparison. A wide view
 * shown until V-Blank ends here (ppu_wide_show). */
void ppu_latch_vblank(void);

/* Renders one line (0..159) into out[ppu_line_width()] as BGR555 with bit 15
 * clear, reading the registers, VRAM, palette RAM and OAM as they are at the
 * moment of the call. Forced blank (DISPCNT bit 7) is not an error: the line
 * is white. Returns PPU_OK, or a ppu_error. Does not touch VCOUNT or
 * DISPSTAT: those belong to the frame loop. */
int ppu_render_line(uint16_t line, uint16_t *out);

/*
 * Deferred lines. ppu_render_line(line, out) is ppu_capture_line(line) then
 * ppu_draw_captured_line(line, out). The capture is what has to happen at the
 * line's moment: it copies the registers and steps the reference points, in
 * the same order and with the same rules as ppu_render_line. The drawing can
 * come later, from that copy, on any thread and in any order, as long as
 * VRAM, palette RAM and OAM still hold what they held at the capture and the
 * line is not captured again meanwhile. Drawing two lines at once is safe:
 * it writes only out. Errors as ppu_render_line (the capture never fails on
 * a missing out).
 */
int ppu_capture_line(uint16_t line);
int ppu_draw_captured_line(uint16_t line, uint16_t *out);

/* After line 159: hands the frame's captured lines to ppu_draw_captured_line,
 * with a copy of VRAM and palette RAM taken now, the OAM read at line 0 and
 * the wide maps latched then (ppu_wide_show writes the other of two sets),
 * and captures the next frame's lines apart. So a frame can be drawn on
 * other threads while the game's thread runs V-Blank and the next frame,
 * until the next frame's ppu_draw_begin: that frame's drawing must be done
 * by then. Call from the game's thread. */
void ppu_draw_begin(void);

/*
 * ---- The wide view: an esmeralda-nx extension, not GBA hardware ----
 *
 * With widescreen on, every line is PPU_VIEW_WIDTH dots: PPU_VIEW_MARGIN dots
 * left of screen x 0 and as many right of x 239. 284 x 160 is 16:9 to the
 * nearest even width (160 * 16 / 9 = 284.4), and scales to 1278 x 720 on a
 * 1280 x 720 panel.
 *
 * A frame is wide when, at its line 0, the game has shown a wide view
 * (ppu_wide_show) that has not been hidden or run out since, the BG mode is
 * 0, and every BG with a wide map still has the screen base and size it had
 * when shown. In a wide frame the margins are drawn as the screen is: each
 * text BG draws in them what the view gives it (enum ppu_margin), OBJs are
 * drawn across the whole line, and each window covers a margin dot if it
 * covers the nearest screen edge dot. Any other frame is narrow: the 240 dots
 * the GBA draws, between black bars.
 *
 * Either way, screen dots 0-239 are exactly what the GBA draws: the OBJ
 * cycle budget is counted as on a 240-dot line, and an OAM X of 256 or more
 * that the wide frame reads as a right margin position draws nothing on the
 * GBA's screen in either reading (ppu_obj.c).
 *
 * A wide map is PPU_WIDE_MAP_COLUMNS entries across and as many rows as its
 * BG's map (32 or 64). A left margin dot x (-22 to -1) reads its entry
 * ((x + BGxHOFS + hofs_bias[bg][0]) mod 512) / 8 of row ((line + BGxVOFS) mod
 * the BG's height) / 8, a right margin dot (240 to 261) the same with
 * hofs_bias[bg][1], so the BG's H-Blank scroll effects carry into the
 * margins. Two biases let each margin start its tiles at its own outer edge:
 * 22 dots is not a whole number of tiles. An entry of PPU_WIDE_MAP_UNDRAWN is
 * a cell the game has not drawn: transparent, or magenta with
 * ppu_set_wide_debug. A BG drawing its own map in the margins reads it at
 * x + BGxHOFS + its bias too, wrapping at the map's width.
 */
#define PPU_VIEW_MARGIN 22
#define PPU_VIEW_WIDTH (PPU_SCREEN_WIDTH + 2 * PPU_VIEW_MARGIN)
#define PPU_BG_LAYERS 4
#define PPU_WIDE_MAP_COLUMNS 64
#define PPU_WIDE_MAP_ROWS 32      /* a 256-dot-tall BG's */
#define PPU_WIDE_MAP_ROWS_MAX 64  /* a 512-dot-tall BG's */
#define PPU_WIDE_MAP_UNDRAWN 0xFFFFu
#define PPU_WIDE_DEBUG_COLOUR 0x7C1Fu /* magenta */

/* Lines are PPU_VIEW_WIDTH dots from the next frame on (off: 240, the
 * default). */
void ppu_set_widescreen(bool on);

/* The dots ppu_render_line writes: PPU_VIEW_WIDTH or PPU_SCREEN_WIDTH. */
unsigned ppu_line_width(void);

/* What a text BG draws in a wide frame's margins. */
enum ppu_margin {
    PPU_MARGIN_NONE = 0, /* nothing: transparent */
    PPU_MARGIN_WIDE_MAP, /* its wide map */
    PPU_MARGIN_OWN_MAP,  /* its own map in VRAM, read on past the screen's edges as
                          * the GBA reads it across the screen, wrapping at the
                          * map's width */
    PPU_MARGIN_OWN_WRAP, /* the same, but across only the first screen block of
                          * each row of blocks, repeating every wrap[bg] dots from
                          * the block's x 0 (a multiple of 8, at most 256) */
    PPU_MARGIN_OWN_MIRROR, /* the screen mirrored at its edges: margin dot x shows
                            * what screen dot -1 - x (left) or 479 - x (right)
                            * shows of this BG's own map, without the bias */
};

/* A wide view: what each BG draws in the margins, and how long it lasts. */
struct ppu_wide_view {
    enum ppu_margin margin[PPU_BG_LAYERS];
    const uint16_t *map[PPU_BG_LAYERS]; /* the PPU_MARGIN_WIDE_MAP BGs' wide maps */
    uint16_t hofs_bias[PPU_BG_LAYERS][2]; /* each BG's: the left margin's, the right margin's */
    uint16_t wrap[PPU_BG_LAYERS];         /* a PPU_MARGIN_OWN_WRAP BG's period, in dots */
    /* Off: until ppu_wide_hide. On: until the next V-Blank (ppu_latch_vblank),
     * for a screen that shows it again from each of its V-Blank handlers. */
    bool until_vblank;
};

/* Copies the view and its wide maps, and notes each wide-mapped BG's screen
 * base and size. Call between frames (the game calls it from its V-Blank
 * handler, where it updates the BG scroll registers). */
void ppu_wide_show(const struct ppu_wide_view *view);

/* No wide maps: frames are narrow until the next ppu_wide_show. */
void ppu_wide_hide(void);

/* Whether the frame being drawn (or the last one) is wide. */
bool ppu_frame_is_wide(void);

/* Undrawn wide map cells draw PPU_WIDE_DEBUG_COLOUR instead of nothing. */
void ppu_set_wide_debug(bool on);

#endif /* PPU_H */
