/*
 * ppu.c: the LCD controller's drawing, one line at a time: the orchestration
 * and the composition of the layers.
 *
 * Stands in for the GBA's LCD video controller as GBATEK "LCD Video
 * Controller" describes it
 * (https://problemkaputt.de/gbatek.htm#gbalcdvideocontroller): for each
 * visible line it reads the LCD I/O registers as they are at that moment,
 * draws the enabled backgrounds (ppu_bg.c) and OBJs (ppu_obj.c), works out
 * the window region of each dot (ppu_window.c), finds the top-most and the
 * next visible pixel of each dot by priority and applies the colour special
 * effects (ppu_blend.c). It also owns the BG2/BG3 internal reference points,
 * latched at VBlank and stepped after each line. What it does not do, and
 * why: ppu.h. Clean room from GBATEK; the reference ports' renderers were not
 * read.
 *
 * PRIORITY (GBATEK "LCD I/O BG Control", "LCD OBJ - OAM Attributes"): a lower
 * priority value is in front; among BGs of equal priority the lower-numbered
 * BG is in front; an OBJ is in front of a BG of the same priority. The OBJ
 * layer offers one pixel per dot (ppu_obj.c), so OBJs never blend with each
 * other. The backdrop, BG palette colour 0, is behind everything.
 *
 * THE REFERENCE POINTS (GBATEK "LCD I/O BG Rotation/Scaling", Internal
 * Reference Point Registers): copied from BGxX/BGxY by ppu_latch_vblank(),
 * re-copied when the registers change before a line (a write, see
 * ppu_affine_reference_pick_up_writes), stepped by PB/PD after every line.
 * Interpretation: they step after every line, in any mode, during forced
 * blank and with the BG off, as GBATEK states it without conditions (mGBA
 * steps only an enabled BG in modes 1-5 outside forced blank). The game
 * latches anew every VBlank, so this can differ only within a frame in which
 * BG2 is switched on or forced blank ends mid-frame.
 *
 * THE WIDE VIEW (ppu.h; an esmeralda-nx extension). Line 0 decides whether
 * the frame is wide, from the wide maps the game showed and the registers
 * then; a wide frame draws PPU_VIEW_WIDTH dots through the same layer,
 * window and blend steps, a narrow one the GBA's 240 between black bars.
 *
 * DEFERRED LINES (ppu.h). ppu_capture_line keeps what a line reads from the
 * registers (the register snapshot and the reference points it starts from)
 * and ppu_draw_captured_line draws it later from that copy. Drawing reads
 * only the copy, the frame's view, VRAM and palette RAM (the copy that
 * ppu_draw_begin takes) and the OAM table read at line 0, and writes only
 * its output line, so lines can be drawn on several threads at once. All
 * of that is kept for two frames, so one frame can be drawn while the next
 * one's lines are captured.
 *
 * State: the module's only state is `ppu` below (whether it is initialised,
 * the two reference points, the captured lines, and the wide view). Every
 * line buffer is on the stack.
 */
#include "ppu.h"
#include "ppu_internal.h"

/* GBATEK "GBA I/O Map", LCD I/O Registers: offsets from 04000000. */
#define REG_DISPCNT 0x000u
#define REG_BG0CNT 0x008u /* BGnCNT at + 2n */
#define REG_BGCNT_STRIDE 2u
#define REG_BG0HOFS 0x010u /* BGnHOFS at + 4n, BGnVOFS two bytes after it */
#define REG_BG0VOFS 0x012u
#define REG_BG_SCROLL_STRIDE 4u
#define REG_BG2PA 0x020u /* BG2PA, PB, PC, PD, then BG2X and BG2Y; BG3's at + 0x10 */
#define REG_AFFINE_PB 0x2u
#define REG_AFFINE_PC 0x4u
#define REG_AFFINE_PD 0x6u
#define REG_AFFINE_X 0x8u
#define REG_AFFINE_Y 0xCu
#define REG_AFFINE_STRIDE 0x10u
#define REG_WIN0H 0x040u /* WIN1H two bytes after */
#define REG_WIN0V 0x044u /* WIN1V two bytes after */
#define REG_WINDOW_STRIDE 2u
#define REG_WININ 0x048u
#define REG_WINOUT 0x04Au
#define REG_MOSAIC 0x04Cu
#define REG_BLDCNT 0x050u
#define REG_BLDALPHA 0x052u
#define REG_BLDY 0x054u
#define REG_HIGH_HALF 2u /* a 32-bit register's upper halfword */
#define HALFWORD_BITS 16u

enum bg_mode { MODE_0 = 0, MODE_1 = 1 }; /* the modes drawn; 2-7 are not */

/* GBATEK "LCD I/O Display Control", Blanking Bits: forced blank "display[s]
 * white lines". An unsupported mode is drawn black. */
#define FORCED_BLANK_COLOUR PPU_COLOUR_MASK
#define UNSUPPORTED_MODE_COLOUR 0x0000u

/* BGxCNT bits 8-12 (screen base) and 14-15 (size): which map a BG shows. */
#define BGCNT_MAP_BITS 0xDF00u
#define BGCNT_SIZE_SHIFT 14u
#define BGCNT_SIZE_TALL 0x2u /* sizes 2 and 3 are 512 dots tall */
/* The bars beside a narrow frame's 240 dots. */
#define PILLARBOX_COLOUR 0x0000u

static struct {
    bool initialized;
    struct ppu_affine_reference reference[PPU_AFFINE_BG_COUNT]; /* BG2, BG3 */
    /* The wide view. */
    bool widescreen;
    bool debug;
    bool shown;                         /* a wide view shown and not hidden or run out since */
    bool until_vblank;                  /* it runs out at the next ppu_latch_vblank */
    enum ppu_margin margin[PPU_BG_COUNT];
    uint16_t map_bgcnt[PPU_BG_COUNT];   /* a wide-mapped BG's BGxCNT & BGCNT_MAP_BITS when shown */
    uint16_t hofs_bias[PPU_BG_COUNT][2];
    uint16_t wrap[PPU_BG_COUNT];
    /* Two sets: line 0 latches set `shown_set` into the frame's view, and
     * ppu_wide_show writes the other one, so a draw of the latched set can
     * run while the game shows the next maps. */
    uint16_t maps[2][PPU_BG_COUNT][PPU_WIDE_MAP_ROWS_MAX * PPU_WIDE_MAP_COLUMNS];
    unsigned shown_set;   /* the set ppu_wide_show wrote last */
    unsigned latched_set; /* the set the frame's view reads */
    struct ppu_view frame_view;         /* this frame's, latched at line 0, live memory */
    /* What the deferred lines read, twice: lines are captured into
     * frames[capture] while frames[capture ^ 1] may still be drawn. */
    struct ppu_frame {
        struct captured_line {
            struct ppu_regs regs;
            struct ppu_affine_reference reference[PPU_AFFINE_BG_COUNT];
        } lines[PPU_SCREEN_HEIGHT];
        struct ppu_obj_table objs; /* OAM at the frame's line 0 */
        struct ppu_view view;      /* the frame's view, reading vram and pltt */
        unsigned char vram[GBA_VRAM_SIZE];
        unsigned char pltt[GBA_PALETTE_RAM_SIZE];
    } frames[2];
    unsigned capture; /* the frame lines are captured into */
    unsigned draw;    /* the frame ppu_draw_captured_line draws */
} ppu;

void ppu_draw_begin(void)
{
    struct ppu_frame *f = &ppu.frames[ppu.capture];
    memcpy(f->vram, gPlatformVram, sizeof f->vram);
    memcpy(f->pltt, gPlatformPltt, sizeof f->pltt);
    f->view = ppu.frame_view;
    f->view.vram = f->vram;
    f->view.pltt = f->pltt;
    ppu.draw = ppu.capture;
    ppu.capture ^= 1u;
}

/* ---- the registers ---- */

static uint32_t io_word(uint32_t offset)
{
    return (uint32_t)ppu_io_halfword(offset) | (uint32_t)ppu_io_halfword(offset + REG_HIGH_HALF) << HALFWORD_BITS;
}

static void read_regs(struct ppu_regs *regs)
{
    regs->dispcnt = ppu_io_halfword(REG_DISPCNT);
    for (uint32_t bg = 0; bg < PPU_BG_COUNT; bg++) {
        regs->bgcnt[bg] = ppu_io_halfword(REG_BG0CNT + bg * REG_BGCNT_STRIDE);
        regs->hofs[bg] = ppu_io_halfword(REG_BG0HOFS + bg * REG_BG_SCROLL_STRIDE);
        regs->vofs[bg] = ppu_io_halfword(REG_BG0VOFS + bg * REG_BG_SCROLL_STRIDE);
    }
    for (uint32_t i = 0; i < PPU_AFFINE_BG_COUNT; i++) {
        const uint32_t base = REG_BG2PA + i * REG_AFFINE_STRIDE;
        struct ppu_affine_regs *affine = &regs->affine[i];
        affine->pa = ppu_signed_halfword(ppu_io_halfword(base));
        affine->pb = ppu_signed_halfword(ppu_io_halfword(base + REG_AFFINE_PB));
        affine->pc = ppu_signed_halfword(ppu_io_halfword(base + REG_AFFINE_PC));
        affine->pd = ppu_signed_halfword(ppu_io_halfword(base + REG_AFFINE_PD));
        affine->x = io_word(base + REG_AFFINE_X);
        affine->y = io_word(base + REG_AFFINE_Y);
    }
    for (uint32_t w = 0; w < PPU_WINDOW_COUNT; w++) {
        regs->winh[w] = ppu_io_halfword(REG_WIN0H + w * REG_WINDOW_STRIDE);
        regs->winv[w] = ppu_io_halfword(REG_WIN0V + w * REG_WINDOW_STRIDE);
    }
    regs->winin = ppu_io_halfword(REG_WININ);
    regs->winout = ppu_io_halfword(REG_WINOUT);
    regs->mosaic = ppu_io_halfword(REG_MOSAIC);
    regs->bldcnt = ppu_io_halfword(REG_BLDCNT);
    regs->bldalpha = ppu_io_halfword(REG_BLDALPHA);
    regs->bldy = ppu_io_halfword(REG_BLDY);
}

/* ---- the layers of a line ---- */

struct line_layers {
    uint16_t bg_dots[PPU_BG_COUNT][PPU_LINE_MAX];
    unsigned bg_priority[PPU_BG_COUNT];
    unsigned order[PPU_BG_COUNT]; /* the drawn BGs, front to back */
    unsigned bg_count;
    struct ppu_obj_line obj;
    uint8_t window[PPU_LINE_MAX];
};

/* GBATEK "LCD I/O Display Control", the mode table: mode 0 has four text
 * BGs, mode 1 text BG0 and BG1 and rotation/scaling BG2 ("012-"). */
#define MODE_1_BG_COUNT 3u

static bool bg_in_mode(unsigned bg, enum bg_mode mode)
{
    return mode == MODE_0 || bg < MODE_1_BG_COUNT;
}

/* False when every dot of the BG's line is transparent. */
static bool draw_bg(const struct captured_line *state, const struct ppu_view *view, enum bg_mode mode, unsigned bg,
                    uint16_t line, uint16_t dots[PPU_LINE_MAX])
{
    const struct ppu_regs *regs = &state->regs;
    if (mode == MODE_1 && bg >= PPU_AFFINE_BG_FIRST)
        return ppu_bg_render_affine(regs, view, bg, &state->reference[bg - PPU_AFFINE_BG_FIRST], line, dots);
    return ppu_bg_render_text(regs, view, bg, line, dots);
}

/* Draws the enabled BGs and lists them front to back: by priority, then by
 * BG number (the insertion keeps equal priorities in BG order). A BG line
 * with no visible dot is left out: it covers nothing in any composition. */
static void draw_bgs(const struct captured_line *state, const struct ppu_view *view, enum bg_mode mode,
                     uint16_t line, struct line_layers *layers)
{
    const struct ppu_regs *regs = &state->regs;
    layers->bg_count = 0;
    for (unsigned bg = 0; bg < PPU_BG_COUNT; bg++) {
        if (!(regs->dispcnt & (PPU_DISPCNT_BG0_ON << bg)) || !bg_in_mode(bg, mode))
            continue;
        if (!draw_bg(state, view, mode, bg, line, layers->bg_dots[bg]))
            continue;
        const unsigned priority = regs->bgcnt[bg] & PPU_PRIORITY_MASK;
        layers->bg_priority[bg] = priority;
        unsigned slot = layers->bg_count++;
        for (; slot > 0 && layers->bg_priority[layers->order[slot - 1]] > priority; slot--)
            layers->order[slot] = layers->order[slot - 1];
        layers->order[slot] = bg;
    }
}

/* ---- composition ---- */

/* ---- the dots' targets ----
 *
 * GBATEK "LCD I/O Color Special Effects": effects look at the top-most
 * visible pixel of a dot (1st target) and the one directly under it (2nd
 * target), the backdrop under everything and no layer (PPU_LAYER_NONE)
 * under the backdrop. A whole line is found at once, drawn back to front:
 * the backdrop, then for each priority from 3 to 0 the BGs of that priority
 * (the higher BG number first, as it is behind) and then the OBJ dots of that
 * priority, which are in front of BGs of the same priority. A layer's dot
 * covers what is under it where it is not transparent and its window bit is
 * set, and what it covers becomes the pixel under it. Eight dots at a time in
 * GCC vector types (NEON on the Switch, SSE2 on x86-64), the rest one at a
 * time. Lines without a blend keep only the top pixels. */
typedef uint16_t dots8 __attribute__((vector_size(16)));
typedef uint8_t bytes8 __attribute__((vector_size(8)));
#define DOTS8 8u

static dots8 load_dots(const uint16_t *p)
{
    dots8 v;
    memcpy(&v, p, sizeof v);
    return v;
}

static void store_dots(uint16_t *p, dots8 v)
{
    memcpy(p, &v, sizeof v);
}

static dots8 load_bytes(const uint8_t *p)
{
    bytes8 v;
    memcpy(&v, p, sizeof v);
    return __builtin_convertvector(v, dots8);
}

/* A line's targets: colours and layers (enum ppu_layer); below and its
 * layers, and top_layer, are NULL when only the top colours are kept. */
struct line_targets {
    uint16_t *top, *top_layer;
    uint16_t *below, *below_layer;
};

static dots8 select_dots(dots8 mask, dots8 a, dots8 b)
{
    return (a & mask) | (b & ~mask);
}

/* Layer `layer`'s dots cover dots x..x+7 where `shows`. */
static void cover8(const struct line_targets *t, unsigned x, dots8 shows, dots8 dot, uint16_t layer)
{
    const dots8 top = load_dots(t->top + x);
    if (t->below != NULL) {
        const dots8 top_layer = load_dots(t->top_layer + x);
        store_dots(t->below + x, select_dots(shows, top, load_dots(t->below + x)));
        store_dots(t->below_layer + x, select_dots(shows, top_layer, load_dots(t->below_layer + x)));
        store_dots(t->top_layer + x, select_dots(shows, (dots8){0} + layer, top_layer));
    }
    store_dots(t->top + x, select_dots(shows, dot, top));
}

static void cover1(const struct line_targets *t, unsigned x, uint16_t dot, uint16_t layer)
{
    if (t->below != NULL) {
        t->below[x] = t->top[x];
        t->below_layer[x] = t->top_layer[x];
        t->top_layer[x] = layer;
    }
    t->top[x] = dot;
}

/* BG `bg`'s dots: they show where not transparent and window bit `bg` is
 * set (every bit when the line has no window). */
static void cover_with_bg(const struct line_targets *t, const uint16_t *dots, const uint8_t *window, bool windowed,
                          unsigned bg, unsigned count)
{
    const unsigned bit = 1u << bg;
    unsigned x = 0;
    for (; x + DOTS8 <= count; x += DOTS8) {
        const dots8 dot = load_dots(dots + x);
        dots8 shows = (dots8)(dot != PPU_TRANSPARENT);
        if (windowed)
            shows &= (dots8)((load_bytes(window + x) & (uint16_t)bit) != 0);
        cover8(t, x, shows, dot, (uint16_t)bg);
    }
    for (; x < count; x++)
        if (dots[x] != PPU_TRANSPARENT && (window[x] & bit))
            cover1(t, x, dots[x], (uint16_t)bg);
}

/* The OBJ dots of priority p, the same way. */
static void cover_with_obj(const struct line_targets *t, const struct ppu_obj_line *obj, unsigned p,
                           const uint8_t *window, bool windowed, unsigned count)
{
    const unsigned bit = 1u << PPU_LAYER_OBJ;
    unsigned x = 0;
    for (; x + DOTS8 <= count; x += DOTS8) {
        const dots8 dot = load_dots(obj->colour + x);
        dots8 shows = (dots8)(dot != PPU_TRANSPARENT) & (dots8)(load_bytes(obj->priority + x) == (uint16_t)p);
        if (windowed)
            shows &= (dots8)((load_bytes(window + x) & (uint16_t)bit) != 0);
        cover8(t, x, shows, dot, PPU_LAYER_OBJ);
    }
    for (; x < count; x++)
        if (obj->colour[x] != PPU_TRANSPARENT && obj->priority[x] == p && (window[x] & bit))
            cover1(t, x, obj->colour[x], PPU_LAYER_OBJ);
}

static void fill(uint16_t *out, unsigned count, uint16_t colour);

static void find_targets(const struct line_layers *layers, bool windowed, unsigned count, uint16_t backdrop,
                         const struct line_targets *t)
{
    const struct ppu_obj_line *obj = &layers->obj;
    fill(t->top, count, backdrop);
    if (t->below != NULL) {
        fill(t->top_layer, count, PPU_LAYER_BACKDROP);
        fill(t->below, count, 0);
        fill(t->below_layer, count, PPU_LAYER_NONE);
    }
    unsigned level = PPU_PRIORITY_MASK + 1;
    for (unsigned i = layers->bg_count; i-- > 0;) {
        const unsigned bg = layers->order[i];
        for (; level > layers->bg_priority[bg] + 1; level--)
            if (obj->priorities & (1u << (level - 1)))
                cover_with_obj(t, obj, level - 1, layers->window, windowed, count);
        cover_with_bg(t, layers->bg_dots[bg], layers->window, windowed, bg, count);
    }
    for (; level > 0; level--)
        if (obj->priorities & (1u << (level - 1)))
            cover_with_obj(t, obj, level - 1, layers->window, windowed, count);
}

/* BLDCNT bits 6-7, the effect, and 8-13, the 2nd targets. With no effect and
 * no 2nd target, ppu_blend_pixel returns the top pixel's colour, whatever
 * the dot (a semi-transparent OBJ blends only onto a 2nd target). */
#define BLDCNT_EFFECT_BITS 0x00C0u
#define BLDCNT_SECOND_TARGET_BITS 0x3F00u

static void fill(uint16_t *out, unsigned count, uint16_t colour)
{
    for (unsigned x = 0; x < count; x++)
        out[x] = colour;
}

static int draw_line(const struct captured_line *state, const struct ppu_view *view, uint16_t line,
                     const struct ppu_obj_table *objs, uint16_t out[PPU_LINE_MAX])
{
    const struct ppu_regs *regs = &state->regs;
    if (regs->dispcnt & PPU_DISPCNT_FORCED_BLANK) {
        fill(out, view->count, FORCED_BLANK_COLOUR);
        return PPU_OK;
    }
    const unsigned mode = regs->dispcnt & PPU_DISPCNT_MODE_MASK;
    if (mode != MODE_0 && mode != MODE_1) {
        fill(out, view->count, UNSUPPORTED_MODE_COLOUR);
        return PPU_ERR_UNSUPPORTED_MODE;
    }
    struct line_layers layers;
    draw_bgs(state, view, (enum bg_mode)mode, line, &layers);
    if (regs->dispcnt & PPU_DISPCNT_OBJ_ON)
        ppu_obj_render_line(regs, view, line, objs, &layers.obj);
    else
        ppu_obj_clear_line(&layers.obj);
    ppu_window_render_line(regs, view, line, &layers.obj, layers.window);
    const uint16_t backdrop = ppu_palette_colour(view->pltt, PPU_BACKDROP_COLOUR_INDEX);
    /* ppu_blend_pixel returns the top colour where the window turns effects
     * off, and everywhere when BLDCNT can change nothing. */
    const bool line_blends = (regs->bldcnt & (BLDCNT_EFFECT_BITS | BLDCNT_SECOND_TARGET_BITS)) != 0;
    const bool windowed = (regs->dispcnt & (PPU_DISPCNT_WIN0_ON | PPU_DISPCNT_WIN1_ON | PPU_DISPCNT_OBJWIN_ON)) != 0;
    if (!line_blends) {
        find_targets(&layers, windowed, view->count, backdrop, &(struct line_targets){.top = out});
        return PPU_OK;
    }
    uint16_t top_layer[PPU_LINE_MAX], below[PPU_LINE_MAX], below_layer[PPU_LINE_MAX];
    find_targets(&layers, windowed, view->count, backdrop,
                 &(struct line_targets){.top = out, .top_layer = top_layer, .below = below, .below_layer = below_layer});
    for (unsigned x = 0; x < view->count; x++) {
        if (layers.window[x] & PPU_WINDOW_EFFECTS_ENABLE) {
            const struct ppu_pixel_targets targets = {
                .top = {out[x], (enum ppu_layer)top_layer[x]},
                .below = {below[x], (enum ppu_layer)below_layer[x]},
                .top_is_semi_transparent = top_layer[x] == PPU_LAYER_OBJ && layers.obj.semi_transparent[x],
            };
            out[x] = ppu_blend_pixel(regs, &targets, true);
        }
    }
    return PPU_OK;
}

/* ---- the wide view ---- */

static const struct ppu_view gba_view = {
    .x0 = 0,
    .count = PPU_SCREEN_WIDTH,
    .obj_x_first_negative = PPU_OBJ_X_FIRST_NEGATIVE,
    .vram = gPlatformVram,
    .pltt = gPlatformPltt,
};

/* The view of the frame line 0 starts: wide if the game's wide view is
 * shown, the BG mode is 0 (the only one with margins) and a BG still draws
 * margins. A wide-mapped BG whose screen base or size has changed since
 * draws none. */
static struct ppu_view frame_view(const struct ppu_regs *regs)
{
    struct ppu_view view = gba_view;
    if (!ppu.widescreen || !ppu.shown || (regs->dispcnt & PPU_DISPCNT_MODE_MASK) != MODE_0)
        return view;
    bool any = false;
    for (unsigned bg = 0; bg < PPU_BG_COUNT; bg++) {
        if (ppu.margin[bg] == PPU_MARGIN_WIDE_MAP) {
            if ((regs->bgcnt[bg] & BGCNT_MAP_BITS) != ppu.map_bgcnt[bg])
                continue;
            view.wide_map[bg] = ppu.maps[ppu.shown_set][bg];
        }
        view.margin[bg] = ppu.margin[bg];
        any |= ppu.margin[bg] != PPU_MARGIN_NONE;
    }
    if (!any)
        return gba_view;
    view.x0 = -PPU_VIEW_MARGIN;
    view.count = PPU_VIEW_WIDTH;
    view.obj_x_first_negative = PPU_OBJ_X_FIRST_NEGATIVE_WIDE;
    memcpy(view.wide_hofs_bias, ppu.hofs_bias, sizeof view.wide_hofs_bias);
    memcpy(view.wide_wrap, ppu.wrap, sizeof view.wide_wrap);
    view.wide_debug = ppu.debug;
    ppu.latched_set = ppu.shown_set;
    return view;
}

/* A line of the frame's view, into out[ppu_line_width()]: a narrow view
 * between the pillarbox bars when the line is wider. */
static int render_view_line(const struct captured_line *state, const struct ppu_view *view, uint16_t line,
                            const struct ppu_obj_table *objs, uint16_t *out)
{
    const unsigned width = ppu_line_width();
    if (view->count == width)
        return draw_line(state, view, line, objs, out);
    const unsigned bar = (width - view->count) / 2;
    fill(out, bar, PILLARBOX_COLOUR);
    fill(out + bar + view->count, width - bar - view->count, PILLARBOX_COLOUR);
    return draw_line(state, view, line, objs, out + bar);
}

/* ---- the interface ---- */

int ppu_init(void)
{
    ppu.initialized = true;
    ppu.frame_view = gba_view;
    ppu_wide_hide();
    ppu_latch_vblank();
    return PPU_OK;
}

void ppu_shutdown(void)
{
    ppu.initialized = false;
}

void ppu_latch_vblank(void)
{
    struct ppu_regs regs;
    read_regs(&regs);
    for (unsigned i = 0; i < PPU_AFFINE_BG_COUNT; i++)
        ppu_affine_reference_latch(&ppu.reference[i], &regs.affine[i]);
    if (ppu.until_vblank)
        ppu.shown = false;
}

int ppu_capture_line(uint16_t line)
{
    if (!ppu.initialized)
        return PPU_ERR_NOT_INITIALIZED;
    if (line >= PPU_SCREEN_HEIGHT)
        return PPU_ERR_BAD_LINE;
    struct captured_line *state = &ppu.frames[ppu.capture].lines[line];
    read_regs(&state->regs);
    for (unsigned i = 0; i < PPU_AFFINE_BG_COUNT; i++) {
        ppu_affine_reference_pick_up_writes(&ppu.reference[i], &state->regs.affine[i]);
        state->reference[i] = ppu.reference[i];
        /* GBATEK: the internal registers "are then incremented by dmx and
         * dmy after each scanline". */
        ppu_affine_reference_step(&ppu.reference[i], &state->regs.affine[i]);
    }
    if (line == 0) {
        ppu.frame_view = frame_view(&state->regs);
        ppu_obj_table_read(&ppu.frame_view, &ppu.frames[ppu.capture].objs);
    }
    return PPU_OK;
}

int ppu_draw_captured_line(uint16_t line, uint16_t *out)
{
    if (!ppu.initialized)
        return PPU_ERR_NOT_INITIALIZED;
    if (out == NULL)
        return PPU_ERR_NULL_OUTPUT;
    if (line >= PPU_SCREEN_HEIGHT)
        return PPU_ERR_BAD_LINE;
    const struct ppu_frame *f = &ppu.frames[ppu.draw];
    return render_view_line(&f->lines[line], &f->view, line, &f->objs, out);
}

/* Reads OAM at the line's moment, not the frame's table: what
 * ESMERALDA_PPU_CHECK compares the deferred lines with (frame.c). */
int ppu_render_line(uint16_t line, uint16_t *out)
{
    if (out == NULL && ppu.initialized && line < PPU_SCREEN_HEIGHT)
        return PPU_ERR_NULL_OUTPUT; /* nothing captured, as before */
    const int status = ppu_capture_line(line);
    return status != PPU_OK ? status
                            : render_view_line(&ppu.frames[ppu.capture].lines[line], &ppu.frame_view, line, NULL, out);
}

void ppu_set_widescreen(bool on)
{
    ppu.widescreen = on;
}

unsigned ppu_line_width(void)
{
    return ppu.widescreen ? PPU_VIEW_WIDTH : PPU_SCREEN_WIDTH;
}

void ppu_wide_show(const struct ppu_wide_view *view)
{
    const unsigned set = ppu.latched_set ^ 1u;
    for (unsigned bg = 0; bg < PPU_BG_COUNT; bg++) {
        ppu.margin[bg] = view->margin[bg];
        if (view->margin[bg] != PPU_MARGIN_WIDE_MAP)
            continue;
        const uint16_t bgcnt = ppu_io_halfword(REG_BG0CNT + bg * REG_BGCNT_STRIDE);
        const unsigned rows = (bgcnt >> BGCNT_SIZE_SHIFT) & BGCNT_SIZE_TALL ? PPU_WIDE_MAP_ROWS_MAX : PPU_WIDE_MAP_ROWS;
        memcpy(ppu.maps[set][bg], view->map[bg], sizeof ppu.maps[set][bg][0] * rows * PPU_WIDE_MAP_COLUMNS);
        ppu.map_bgcnt[bg] = bgcnt & BGCNT_MAP_BITS;
    }
    memcpy(ppu.hofs_bias, view->hofs_bias, sizeof ppu.hofs_bias);
    memcpy(ppu.wrap, view->wrap, sizeof ppu.wrap);
    ppu.until_vblank = view->until_vblank;
    ppu.shown_set = set;
    ppu.shown = true;
}

void ppu_wide_hide(void)
{
    ppu.shown = false;
}

bool ppu_frame_is_wide(void)
{
    return ppu.frame_view.count == PPU_VIEW_WIDTH;
}

void ppu_set_wide_debug(bool on)
{
    ppu.debug = on;
}
