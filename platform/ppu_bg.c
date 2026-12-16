/*
 * ppu_bg.c: the LCD controller's backgrounds.
 *
 * Stands in for the GBA's background units, GBATEK "LCD I/O BG Control",
 * "LCD I/O BG Scrolling", "LCD I/O BG Rotation/Scaling", "LCD I/O Mosaic
 * Function", "LCD VRAM Character Data" and "LCD VRAM BG Screen Data Format
 * (BG Map)" (https://problemkaputt.de/gbatek.htm#lcdiobgcontrol and the
 * sections after it). A text BG is a 256 or 512 dot square or oblong map of
 * 32x32-entry screen blocks, scrolled by BGxHOFS/BGxVOFS and always wrapping;
 * each entry names a 4bpp or 8bpp tile, its flips and (4bpp) its palette. A
 * rotation/scaling BG (BG2 in mode 1) is a 128 to 1024 dot square map of
 * one-byte tile numbers, 8bpp tiles, sampled at (X + PA*x, Y + PC*x) from an
 * internal reference point (X, Y) that the hardware copies from BGxX/BGxY at
 * VBlank, steps by (PB, PD) after each line, and re-copies at once when the
 * game writes BGxX or BGxY mid-frame. Outside the map it wraps or is
 * transparent (BGxCNT bit 13). Mosaic repeats the first dot of each block of
 * the screen. Clean room from GBATEK.
 *
 * esmeralda-nx wide view (ppu.h): a text BG's dot outside the GBA screen
 * reads the BG's wide map, scrolled by the same BGxHOFS/BGxVOFS plus its
 * margin's bias, or the BG's own map as a dot of the screen would, or is
 * transparent, as the view says; on a rotation/scaling BG it is
 * transparent. A mosaic block's first dot decides which map it reads.
 *
 * VRAM reads go through ppu_bg_vram_byte()/ppu_bg_vram_halfword() (and a tile
 * row's four bytes, read together), which read 0 beyond the 64 KiB BG area
 * (ppu_internal.h). Arithmetic on the signed reference point stays within int32_t (|X| < 2^27, |PA * 239| < 2^23) and
 * the 28-bit wrap is done in uint32_t; no right shift of a negative value.
 */
#include "ppu_internal.h"

/* GBATEK "LCD I/O BG Control", BGxCNT. */
#define BGCNT_CHAR_BASE_SHIFT 2u
#define BGCNT_CHAR_BASE_MASK 0x3u
#define BGCNT_MOSAIC 0x0040u
#define BGCNT_8BPP 0x0080u
#define BGCNT_SCREEN_BASE_SHIFT 8u
#define BGCNT_SCREEN_BASE_MASK 0x1Fu
#define BGCNT_OVERFLOW_WRAP 0x2000u
#define BGCNT_SIZE_SHIFT 14u
#define BGCNT_SIZE_MASK 0x3u
#define CHAR_BLOCK_BYTES 0x4000u   /* "in units of 16 KBytes" */
#define SCREEN_BLOCK_BYTES 0x0800u /* "in units of 2 KBytes" */

/* GBATEK "LCD I/O BG Scrolling": "Offset (0-511)", bits 9-15 not used. */
#define SCROLL_MASK 0x01FFu

/* GBATEK "LCD I/O BG Control", text sizes 0-3: 256x256, 512x256, 256x512,
 * 512x512, made of 256x256-dot screen blocks of 32x32 two-byte entries (SC0,
 * SC1 at +2K, SC2 at +4K, SC3 at +6K). */
#define TEXT_SIZE_WIDE 0x1u
#define TEXT_SIZE_TALL 0x2u
#define SCREEN_BLOCK_DOTS 256u
#define TWO_SCREEN_BLOCKS_DOTS 512u /* a wide map's width, a tall map's height */
#define SCREEN_BLOCK_ENTRIES_ACROSS 32u
#define TEXT_ENTRY_BYTES 2u

/* GBATEK "LCD VRAM BG Screen Data Format (BG Map)", text entry. */
#define MAP_TILE_MASK 0x03FFu
#define MAP_HFLIP 0x0400u
#define MAP_VFLIP 0x0800u
#define MAP_PALETTE_SHIFT 12u

/* GBATEK "LCD I/O BG Control", rotation/scaling sizes 0-3: 128 << size dots. */
#define AFFINE_SMALLEST_DOTS 128u

/* GBATEK "LCD I/O BG Rotation/Scaling": reference points use bits 0-27,
 * bit 27 the sign. */
#define REFERENCE_SIGN 0x08000000u

#define TILE_LAST_DOT (PPU_TILE_SIZE - 1u)

/* ---- the reference point ---- */

int32_t ppu_affine_sign_extend(uint32_t raw)
{
    return (int32_t)(raw & (REFERENCE_SIGN - 1u)) - (int32_t)(raw & REFERENCE_SIGN);
}

void ppu_affine_reference_latch(struct ppu_affine_reference *ref, const struct ppu_affine_regs *regs)
{
    ref->x = ppu_affine_sign_extend(regs->x);
    ref->y = ppu_affine_sign_extend(regs->y);
    ref->written_x = regs->x;
    ref->written_y = regs->y;
}

void ppu_affine_reference_pick_up_writes(struct ppu_affine_reference *ref, const struct ppu_affine_regs *regs)
{
    if (regs->x != ref->written_x) {
        ref->x = ppu_affine_sign_extend(regs->x);
        ref->written_x = regs->x;
    }
    if (regs->y != ref->written_y) {
        ref->y = ppu_affine_sign_extend(regs->y);
        ref->written_y = regs->y;
    }
}

/* value + step in 28-bit two's complement, as the internal register wraps
 * (the sum is formed in uint32_t, where wrapping is defined). */
static int32_t add_28_bit(int32_t value, int32_t step)
{
    return ppu_affine_sign_extend((uint32_t)value + (uint32_t)step);
}

void ppu_affine_reference_step(struct ppu_affine_reference *ref, const struct ppu_affine_regs *regs)
{
    ref->x = add_28_bit(ref->x, regs->pb);
    ref->y = add_28_bit(ref->y, regs->pd);
}

/* ---- shared ---- */

/* The mosaic block size along one axis for a BG: 1 unless BGxCNT enables it. */
static uint32_t mosaic_size(uint16_t bgcnt, uint16_t mosaic, unsigned shift)
{
    return (bgcnt & BGCNT_MOSAIC) ? ppu_mosaic_block(mosaic, shift) : 1u;
}

static uint32_t char_base(uint16_t bgcnt)
{
    return ((uint32_t)(bgcnt >> BGCNT_CHAR_BASE_SHIFT) & BGCNT_CHAR_BASE_MASK) * CHAR_BLOCK_BYTES;
}

static uint32_t screen_base(uint16_t bgcnt)
{
    return ((uint32_t)(bgcnt >> BGCNT_SCREEN_BASE_SHIFT) & BGCNT_SCREEN_BASE_MASK) * SCREEN_BLOCK_BYTES;
}

static uint32_t size_field(uint16_t bgcnt)
{
    return (uint32_t)(bgcnt >> BGCNT_SIZE_SHIFT) & BGCNT_SIZE_MASK;
}

/* The colour of 8bpp dot (col, row) of tile, or PPU_TRANSPARENT for index 0. */
static uint16_t dot_8bpp(const unsigned char *vram, const unsigned char *pltt, uint32_t chars, uint32_t tile,
                         uint32_t col, uint32_t row)
{
    const uint8_t index =
        ppu_bg_vram_byte(vram, chars + tile * PPU_TILE_BYTES_8BPP + row * PPU_TILE_ROW_BYTES_8BPP + col);
    return index == 0 ? PPU_TRANSPARENT : ppu_palette_colour(pltt, index);
}

/* ---- text backgrounds ---- */

struct text_layout {
    const unsigned char *vram, *pltt; /* the view's */
    uint32_t chars, screens;
    uint32_t width_mask, height_mask; /* map size in dots, minus 1 */
    uint32_t blocks_across;           /* screen blocks per row of the map: 1 or 2 */
    bool eight_bpp;
};

static struct text_layout text_layout(const struct ppu_view *view, uint16_t bgcnt)
{
    const uint32_t size = size_field(bgcnt);
    const uint32_t width = (size & TEXT_SIZE_WIDE) ? TWO_SCREEN_BLOCKS_DOTS : SCREEN_BLOCK_DOTS;
    const uint32_t height = (size & TEXT_SIZE_TALL) ? TWO_SCREEN_BLOCKS_DOTS : SCREEN_BLOCK_DOTS;
    return (struct text_layout){
        .vram = view->vram,
        .pltt = view->pltt,
        .chars = char_base(bgcnt),
        .screens = screen_base(bgcnt),
        .width_mask = width - 1,
        .height_mask = height - 1,
        .blocks_across = width / SCREEN_BLOCK_DOTS,
        .eight_bpp = (bgcnt & BGCNT_8BPP) != 0,
    };
}

/* The colour of map entry `entry` at map dot (mx, my) (only the dot's
 * position within its tile counts), or PPU_TRANSPARENT. */
static uint16_t entry_dot(const struct text_layout *bg, uint16_t entry, uint32_t mx, uint32_t my)
{
    const uint32_t tile = entry & MAP_TILE_MASK;
    uint32_t col = mx % PPU_TILE_SIZE, row = my % PPU_TILE_SIZE;
    if (entry & MAP_HFLIP)
        col = TILE_LAST_DOT - col;
    if (entry & MAP_VFLIP)
        row = TILE_LAST_DOT - row;
    if (bg->eight_bpp) /* the entry's palette number is not used */
        return dot_8bpp(bg->vram, bg->pltt, bg->chars, tile, col, row);
    const uint8_t pair = ppu_bg_vram_byte(bg->vram, bg->chars + tile * PPU_TILE_BYTES_4BPP
                                                        + row * PPU_TILE_ROW_BYTES_4BPP + col / PPU_DOTS_PER_BYTE_4BPP);
    const uint32_t index = ppu_4bpp_index(pair, col);
    if (index == 0)
        return PPU_TRANSPARENT;
    return ppu_palette_colour_4bpp(bg->pltt, PPU_BACKDROP_COLOUR_INDEX, (uint32_t)(entry >> MAP_PALETTE_SHIFT), index);
}

/* The colour at map dot (mx, my), or PPU_TRANSPARENT. */
static uint16_t text_dot(const struct text_layout *bg, uint32_t mx, uint32_t my)
{
    const uint32_t block = mx / SCREEN_BLOCK_DOTS + (my / SCREEN_BLOCK_DOTS) * bg->blocks_across;
    const uint32_t entry_index = ((my % SCREEN_BLOCK_DOTS) / PPU_TILE_SIZE) * SCREEN_BLOCK_ENTRIES_ACROSS
                                 + (mx % SCREEN_BLOCK_DOTS) / PPU_TILE_SIZE;
    const uint16_t entry = ppu_bg_vram_halfword(bg->vram, bg->screens + block * SCREEN_BLOCK_BYTES
                                                              + entry_index * TEXT_ENTRY_BYTES);
    return entry_dot(bg, entry, mx, my);
}

/* esmeralda-nx wide view (ppu.h): a wide map's width in dots, minus 1. */
#define WIDE_MAP_WIDTH_MASK (PPU_WIDE_MAP_COLUMNS * PPU_TILE_SIZE - 1u)

/* A whole 4bpp tile row, the eight dots of `dots` (dot c in bits 4c-4c+3,
 * mirrored when hflip) in palette bank `bank`, at once: entry_row's colours,
 * looked up as a shuffle of the bank's 16 palette entries. GCC vector types:
 * NEON on the Switch, generic code on other hosts. */
typedef uint16_t u16x8 __attribute__((vector_size(16)));
typedef uint32_t u32x8 __attribute__((vector_size(32)));

static inline __attribute__((always_inline)) void tile_row_4bpp(const unsigned char *pltt, uint32_t dots,
                                                                 uint32_t bank, bool hflip,
                                                                 uint16_t out[PPU_TILE_SIZE])
{
    static const u32x8 shifts = {0, 4, 8, 12, 16, 20, 24, 28};
    static const u32x8 mirrored = {28, 24, 20, 16, 12, 8, 4, 0};
    const u32x8 nibbles = (((u32x8){0} + dots) >> (hflip ? mirrored : shifts)) & PPU_NIBBLE_MASK;
    const u16x8 index = __builtin_convertvector(nibbles, u16x8);
    u16x8 low, high; /* colours 0-7 and 8-15 of the bank */
    memcpy(&low, pltt + bank * PPU_PALETTE_BANK_COLOURS * PPU_COLOUR_BYTES, sizeof low);
    memcpy(&high, pltt + (bank * PPU_PALETTE_BANK_COLOURS + 8u) * PPU_COLOUR_BYTES, sizeof high);
    const u16x8 colours = __builtin_shuffle(low, high, index) & PPU_COLOUR_MASK;
    const u16x8 transparent = (u16x8)(index == 0);
    const u16x8 dot = (colours & ~transparent) | (PPU_TRANSPARENT & transparent);
    memcpy(out, &dot, sizeof dot);
}

/* Dots first..first+count-1 (count <= 8 - first) of the row of map entry
 * `entry` that map line my shows, into out: entry_dot for each, with the
 * tile row read once. */
static bool entry_row(const struct text_layout *bg, uint16_t entry, uint32_t my, uint32_t first, uint32_t count,
                      uint16_t *out)
{
    const uint32_t tile = entry & MAP_TILE_MASK;
    uint32_t row = my % PPU_TILE_SIZE;
    if (entry & MAP_VFLIP)
        row = TILE_LAST_DOT - row;
    const uint32_t flip = (entry & MAP_HFLIP) ? TILE_LAST_DOT : 0;
    if (bg->eight_bpp) {
        const uint32_t base = bg->chars + tile * PPU_TILE_BYTES_8BPP + row * PPU_TILE_ROW_BYTES_8BPP;
        uint32_t any = 0;
        for (uint32_t k = 0; k < count; k++) {
            const uint8_t index = ppu_bg_vram_byte(bg->vram, base + ((first + k) ^ flip));
            out[k] = index == 0 ? PPU_TRANSPARENT : ppu_palette_colour(bg->pltt, index);
            any |= index;
        }
        return any != 0;
    }
    const uint32_t base = bg->chars + tile * PPU_TILE_BYTES_4BPP + row * PPU_TILE_ROW_BYTES_4BPP;
    /* The row's eight 4-bit dots, dot c in bits 4c-4c+3: four bytes from a
     * multiple of 4, so all inside the BG area or all beyond it (0). */
    uint32_t dots = 0;
    if (base < PPU_BG_VRAM_SIZE) {
        const unsigned char *row_bytes = bg->vram + base;
        dots = (uint32_t)row_bytes[0] | (uint32_t)row_bytes[1] << 8 | (uint32_t)row_bytes[2] << 16
               | (uint32_t)row_bytes[3] << 24;
    }
    if (dots == 0) {
        for (uint32_t k = 0; k < count; k++)
            out[k] = PPU_TRANSPARENT;
        return false;
    }
    if (first == 0 && count == PPU_TILE_SIZE) {
        tile_row_4bpp(bg->pltt, dots, (uint32_t)(entry >> MAP_PALETTE_SHIFT), flip != 0, out);
        return true;
    }
    const uint32_t palette = (uint32_t)(entry >> MAP_PALETTE_SHIFT) * PPU_PALETTE_BANK_COLOURS;
    for (uint32_t k = 0; k < count; k++) {
        const uint32_t index = (dots >> (PPU_NIBBLE_BITS * ((first + k) ^ flip))) & PPU_NIBBLE_MASK;
        out[k] = index == 0 ? PPU_TRANSPARENT : ppu_palette_colour(bg->pltt, palette + index);
    }
    return true; /* some of the row's dots may show */
}

/* entry_row for a whole row of a 4bpp tile (first 0, count 8), inlined in
 * the runs below: most of a line's tiles are whole. */
static inline __attribute__((always_inline)) bool whole_row_4bpp(const struct text_layout *bg, uint16_t entry,
                                                                  uint32_t my, uint16_t out[PPU_TILE_SIZE])
{
    uint32_t row = my % PPU_TILE_SIZE;
    if (entry & MAP_VFLIP)
        row = TILE_LAST_DOT - row;
    const uint32_t base = bg->chars + (entry & MAP_TILE_MASK) * PPU_TILE_BYTES_4BPP + row * PPU_TILE_ROW_BYTES_4BPP;
    uint32_t dots = 0;
    if (base < PPU_BG_VRAM_SIZE) {
        const unsigned char *row_bytes = bg->vram + base;
        dots = (uint32_t)row_bytes[0] | (uint32_t)row_bytes[1] << 8 | (uint32_t)row_bytes[2] << 16
               | (uint32_t)row_bytes[3] << 24;
    }
    if (dots == 0) {
        for (uint32_t k = 0; k < PPU_TILE_SIZE; k++)
            out[k] = PPU_TRANSPARENT;
        return false;
    }
    tile_row_4bpp(bg->pltt, dots, (uint32_t)(entry >> MAP_PALETTE_SHIFT), (entry & MAP_HFLIP) != 0, out);
    return true;
}

/* count dots of the screen from map dot (mx, my), mx wrapping: text_dot for
 * each, a map entry and a tile row at a time. False when all are transparent. */
static bool text_run(const struct text_layout *bg, uint32_t mx, uint32_t my, uint32_t count, uint16_t *out)
{
    const uint32_t block_row = (my / SCREEN_BLOCK_DOTS) * bg->blocks_across;
    const uint32_t entry_row_index = ((my % SCREEN_BLOCK_DOTS) / PPU_TILE_SIZE) * SCREEN_BLOCK_ENTRIES_ACROSS;
    bool any = false;
    while (count > 0) {
        mx &= bg->width_mask;
        const uint32_t block = mx / SCREEN_BLOCK_DOTS + block_row;
        const uint32_t entry_index = entry_row_index + (mx % SCREEN_BLOCK_DOTS) / PPU_TILE_SIZE;
        const uint16_t entry = ppu_bg_vram_halfword(bg->vram, bg->screens + block * SCREEN_BLOCK_BYTES
                                                                  + entry_index * TEXT_ENTRY_BYTES);
        const uint32_t first = mx % PPU_TILE_SIZE;
        const uint32_t n = count < PPU_TILE_SIZE - first ? count : PPU_TILE_SIZE - first;
        if (n == PPU_TILE_SIZE && !bg->eight_bpp)
            any |= whole_row_4bpp(bg, entry, my, out);
        else
            any |= entry_row(bg, entry, my, first, n, out);
        out += n;
        mx += n;
        count -= n;
    }
    return any;
}

/* count margin dots from wide map dot (wx, my), my within the BG's height (a
 * wide map has as many rows as its BG): the BG's tiles and colours, an entry
 * at a time; an undrawn entry is transparent, or PPU_WIDE_DEBUG_COLOUR. False
 * when all are transparent. */
static bool wide_run(const struct text_layout *bg, const struct ppu_view *view, const uint16_t *map, uint32_t wx,
                     uint32_t my, uint32_t count, uint16_t *out)
{
    const uint16_t *map_row = &map[(my / PPU_TILE_SIZE) * PPU_WIDE_MAP_COLUMNS];
    bool any = false;
    while (count > 0) {
        wx &= WIDE_MAP_WIDTH_MASK;
        const uint16_t entry = map_row[wx / PPU_TILE_SIZE];
        const uint32_t first = wx % PPU_TILE_SIZE;
        const uint32_t n = count < PPU_TILE_SIZE - first ? count : PPU_TILE_SIZE - first;
        if (entry == PPU_WIDE_MAP_UNDRAWN) {
            for (uint32_t k = 0; k < n; k++)
                out[k] = view->wide_debug ? PPU_WIDE_DEBUG_COLOUR : PPU_TRANSPARENT;
            any |= view->wide_debug;
        } else if (n == PPU_TILE_SIZE && !bg->eight_bpp) {
            any |= whole_row_4bpp(bg, entry, my, out);
        } else {
            any |= entry_row(bg, entry, my, first, n, out);
        }
        out += n;
        wx += n;
        count -= n;
    }
    return any;
}

/* count margin dots of BG bg from screen x (outside the GBA screen), as the
 * view says: its wide map or its own map at x + hofs + the margin's bias, or
 * nothing. False when all are transparent. */
static bool margin_run(const struct text_layout *bg_layout, const struct ppu_view *view, unsigned bg, int32_t x,
                       uint32_t hofs, uint32_t my, uint32_t count, uint16_t *out)
{
    const uint32_t mx = (uint32_t)x + hofs + view->wide_hofs_bias[bg][x >= 0];
    switch ((enum ppu_margin)view->margin[bg]) {
    case PPU_MARGIN_WIDE_MAP:
        return wide_run(bg_layout, view, view->wide_map[bg], mx, my, count, out);
    case PPU_MARGIN_OWN_MAP:
        return text_run(bg_layout, mx, my, count, out);
    case PPU_MARGIN_OWN_WRAP: {
        /* The first block only: x within [0, wrap), tile by tile (wrap is
         * whole tiles, so a run never crosses it). */
        struct text_layout block = *bg_layout;
        block.width_mask = SCREEN_BLOCK_DOTS - 1u;
        const int32_t wrap = view->wide_wrap[bg];
        int32_t wx = ppu_floor_mod(x + (int32_t)hofs + (int32_t)view->wide_hofs_bias[bg][x >= 0], wrap);
        bool any = false;
        while (count > 0) {
            const uint32_t n = count < PPU_TILE_SIZE - (uint32_t)wx % PPU_TILE_SIZE
                                   ? count : PPU_TILE_SIZE - (uint32_t)wx % PPU_TILE_SIZE;
            any |= text_run(&block, (uint32_t)wx, my, n, out);
            out += n;
            count -= n;
            wx = (wx + (int32_t)n) % wrap;
        }
        return any;
    }
    case PPU_MARGIN_OWN_MIRROR: {
        bool any = false;
        for (uint32_t i = 0; i < count; i++) {
            const int32_t sx = x + (int32_t)i;
            const int32_t mirrored = sx < 0 ? -1 - sx : 2 * PPU_SCREEN_WIDTH - 1 - sx;
            any |= text_run(bg_layout, (uint32_t)(mirrored + (int32_t)hofs), my, 1, out + i);
        }
        return any;
    }
    case PPU_MARGIN_NONE:
        break;
    }
    for (uint32_t i = 0; i < count; i++)
        out[i] = PPU_TRANSPARENT;
    return false;
}

bool ppu_bg_render_text(const struct ppu_regs *regs, const struct ppu_view *view, unsigned bg, uint16_t line,
                        uint16_t out[PPU_LINE_MAX])
{
    const uint16_t bgcnt = regs->bgcnt[bg];
    const struct text_layout layout = text_layout(view, bgcnt);
    const int32_t mosaic_w = (int32_t)mosaic_size(bgcnt, regs->mosaic, PPU_MOSAIC_BG_H_SHIFT);
    const uint32_t mosaic_h = mosaic_size(bgcnt, regs->mosaic, PPU_MOSAIC_BG_V_SHIFT);
    const uint32_t hofs = regs->hofs[bg] & SCROLL_MASK, vofs = regs->vofs[bg] & SCROLL_MASK;
    const uint32_t screen_y = line - line % mosaic_h;
    const uint32_t my = (screen_y + vofs) & layout.height_mask;
    if (mosaic_w == 1) {
        /* No horizontal mosaic: the view is a left margin, the screen and a
         * right margin, each drawn a tile at a time. */
        const uint32_t left = view->x0 < 0 ? (uint32_t)-view->x0 : 0;
        const uint32_t right = view->count - left - PPU_SCREEN_WIDTH;
        bool any = false;
        if (left > 0)
            any |= margin_run(&layout, view, bg, view->x0, hofs, my, left, out);
        any |= text_run(&layout, hofs, my, PPU_SCREEN_WIDTH, out + left);
        if (right > 0)
            any |= margin_run(&layout, view, bg, PPU_SCREEN_WIDTH, hofs, my, right, out + left + PPU_SCREEN_WIDTH);
        return any;
    }
    for (uint32_t i = 0; i < view->count; i++) {
        const int32_t x = view->x0 + (int32_t)i;
        const int32_t screen_x = x - ppu_floor_mod(x, mosaic_w);
        if (ppu_on_gba_screen(screen_x))
            out[i] = text_dot(&layout, ((uint32_t)screen_x + hofs) & layout.width_mask, my);
        else
            (void)margin_run(&layout, view, bg, screen_x, hofs, my, 1, &out[i]);
    }
    return true;
}

/* ---- rotation/scaling backgrounds ---- */

struct affine_layout {
    const unsigned char *vram, *pltt; /* the view's */
    uint32_t chars, screens;
    uint32_t size; /* dots per side, a power of two */
    bool wrap;
};

/* The colour at texel coordinates (tx, ty) in 1/256 dots, or PPU_TRANSPARENT. */
static uint16_t affine_dot(const struct affine_layout *bg, int32_t tx, int32_t ty)
{
    uint32_t mx, my;
    if (bg->wrap) {
        /* Two's complement: (uint32_t)t >> 8 is floor(t / 256) modulo 2^24,
         * and size divides 2^24. */
        mx = ((uint32_t)tx >> PPU_FRACTION_BITS) & (bg->size - 1);
        my = ((uint32_t)ty >> PPU_FRACTION_BITS) & (bg->size - 1);
    } else {
        if (tx < 0 || ty < 0)
            return PPU_TRANSPARENT;
        mx = (uint32_t)tx >> PPU_FRACTION_BITS;
        my = (uint32_t)ty >> PPU_FRACTION_BITS;
        if (mx >= bg->size || my >= bg->size)
            return PPU_TRANSPARENT;
    }
    const uint32_t tiles_across = bg->size / PPU_TILE_SIZE;
    const uint8_t tile =
        ppu_bg_vram_byte(bg->vram, bg->screens + (my / PPU_TILE_SIZE) * tiles_across + mx / PPU_TILE_SIZE);
    return dot_8bpp(bg->vram, bg->pltt, bg->chars, tile, mx % PPU_TILE_SIZE, my % PPU_TILE_SIZE);
}

bool ppu_bg_render_affine(const struct ppu_regs *regs, const struct ppu_view *view, unsigned bg,
                          const struct ppu_affine_reference *ref, uint16_t line, uint16_t out[PPU_LINE_MAX])
{
    const uint16_t bgcnt = regs->bgcnt[bg];
    const struct ppu_affine_regs *params = &regs->affine[bg - PPU_AFFINE_BG_FIRST];
    const struct affine_layout layout = {
        .vram = view->vram,
        .pltt = view->pltt,
        .chars = char_base(bgcnt),
        .screens = screen_base(bgcnt),
        .size = AFFINE_SMALLEST_DOTS << size_field(bgcnt),
        .wrap = (bgcnt & BGCNT_OVERFLOW_WRAP) != 0,
    };
    const uint32_t mosaic_w = mosaic_size(bgcnt, regs->mosaic, PPU_MOSAIC_BG_H_SHIFT);
    const uint32_t mosaic_h = mosaic_size(bgcnt, regs->mosaic, PPU_MOSAIC_BG_V_SHIFT);
    /* Vertical mosaic: the reference point of the block's first line, from
     * the steps taken since (interpretation; mGBA does the same). */
    const int32_t lines_back = (int32_t)(line % mosaic_h);
    const int32_t origin_x = ref->x - lines_back * params->pb;
    const int32_t origin_y = ref->y - lines_back * params->pd;
    for (uint32_t i = 0; i < view->count; i++) {
        const int32_t x = view->x0 + (int32_t)i;
        if (!ppu_on_gba_screen(x)) {
            out[i] = PPU_TRANSPARENT; /* the wide view has no affine margins */
            continue;
        }
        const int32_t screen_x = (int32_t)((uint32_t)x - (uint32_t)x % mosaic_w);
        out[i] = affine_dot(&layout, origin_x + params->pa * screen_x, origin_y + params->pc * screen_x);
    }
    return true;
}
