/*
 * ppu_obj.c: the LCD controller's OBJ (sprite) unit.
 *
 * Copied from uehlbran/pokeemerald-expansion-native (MIT, scoped;
 * THIRD_PARTY.md) and adapted for esmeralda-nx: the OBJ cycle budget follows
 * mGBA where GBATEK is silent (below).
 *
 * Stands in for the GBA's OBJ engine, GBATEK "LCD OBJ - Overview", "LCD OBJ -
 * OAM Attributes", "LCD OBJ - OAM Rotation/Scaling Parameters" and "LCD OBJ -
 * VRAM Character (Tile) Mapping" (https://problemkaputt.de/gbatek.htm#lcdobjoverview
 * and the sections after it). For each line the hardware walks OAM from OBJ 0
 * to OBJ 127, renders every OBJ that covers the line into a line buffer
 * (regular OBJs flipped or not, rotation/scaling OBJs through one of 32 PA-PD
 * groups in a normal or double-size area; 4bpp or 8bpp tiles in 1D or 2D
 * mapping), and runs out of time when the OBJs cost more rendering cycles
 * than the line has. The line buffer keeps, per dot, the first-drawn pixel
 * of the best (lowest) priority: so a lower OAM index wins at equal priority.
 * OBJs in OBJ window mode mark the OBJ window instead of drawing. Clean room
 * from GBATEK; the reference ports had no cycle budget and no 2D mapping.
 *
 * Here: one pass over OAM per line builds the list of OBJs on the line and
 * how many of their columns the budget lets through; then each is drawn.
 *
 * THE CYCLE BUDGET (GBATEK "Maximum Number of Sprites per Line"): 1210
 * cycles a line, 954 with H-Blank Interval Free. A regular OBJ costs its
 * width, a rotation/scaling OBJ 10 + 2 x its area width (doubled for double
 * size). Choices where GBATEK is silent or mGBA differs:
 *   - only OBJs covering the line cost (GBATEK leaves vertically off-screen
 *     OBJs open; mGBA agrees); esmeralda-nx: OBJs wholly off screen
 *     horizontally cost nothing either, as in mGBA, the oracle (uehlbran
 *     charged them, after GBATEK's caution);
 *   - disabled OBJs and the prohibited shape and mode cost nothing;
 *   - esmeralda-nx: the OBJ the budget runs out in is drawn whole, as in
 *     mGBA (uehlbran drew only the columns the remaining cycles paid for);
 *     later OBJs are not drawn. The intro's water ripples (frames 587-605)
 *     match mGBA only this way;
 *   - the OAM fetch time GBATEK's formula omits is not modelled.
 *
 * OTHER INTERPRETATIONS. Y: an OBJ whose area would cross line 255 starts at
 * Y - 256 (GBATEK's caution about 128-dot OBJs below Y=128 is this rule). X:
 * nine bits, 256-511 are -256..-1. OBJ mosaic: blocks in screen space as for
 * BGs; a block that starts left of or above the OBJ uses its first column or
 * row (mGBA does the same). Tile data beyond the 32 KiB OBJ area wraps
 * (ppu_obj_vram_byte). Shape 3 and mode 3, "Prohibited", draw nothing.
 * Modes 3-5, where tiles 0-511 are not displayed, are not supported (ppu.h).
 * Not reproduced: the "garbage" GBATEK warns of when a lower-numbered OBJ has
 * a lower priority than a later one that overlaps it; here the line buffer
 * simply keeps the best-priority pixel.
 */
#include "ppu_internal.h"

/* GBATEK "LCD OBJ - OAM Attributes": 128 entries of 8 bytes, attributes 0-2. */
#define OAM_OBJ_COUNT 128u
#define OAM_OBJ_BYTES 8u
#define ATTR1_OFFSET 2u
#define ATTR2_OFFSET 4u

#define ATTR0_Y_MASK 0x00FFu
#define ATTR0_AFFINE 0x0100u
#define ATTR0_DOUBLE_SIZE 0x0200u /* with ATTR0_AFFINE */
#define ATTR0_DISABLE 0x0200u     /* without ATTR0_AFFINE */
#define ATTR0_MODE_SHIFT 10u
#define ATTR0_MODE_MASK 0x3u
#define ATTR0_MOSAIC 0x1000u
#define ATTR0_8BPP 0x2000u
#define ATTR0_SHAPE_SHIFT 14u
enum obj_mode { MODE_NORMAL = 0, MODE_SEMI_TRANSPARENT = 1, MODE_OBJ_WINDOW = 2, MODE_PROHIBITED = 3 };
#define SHAPE_PROHIBITED 3u

#define ATTR1_X_MASK 0x01FFu
#define ATTR1_GROUP_SHIFT 9u
#define ATTR1_GROUP_MASK 0x1Fu
#define ATTR1_HFLIP 0x1000u
#define ATTR1_VFLIP 0x2000u
#define ATTR1_SIZE_SHIFT 14u

#define ATTR2_TILE_MASK 0x03FFu
#define ATTR2_PRIORITY_SHIFT 10u
#define ATTR2_PALETTE_SHIFT 12u

/* Y is 8 bits, wrapping at 256; X is 9 bits, 256-511 being negative
 * (PPU_OBJ_X_FIRST_NEGATIVE; the wide view moves that line, ppu_view). */
#define Y_RANGE 256
#define X_RANGE 512

/* GBATEK "LCD OBJ - OAM Rotation/Scaling Parameters": group n's PA at OAM
 * 6 + 32n, PB, PC, PD 8 bytes apart. */
#define GROUP_BYTES 32u
#define GROUP_PA_OFFSET 6u
#define GROUP_PB_OFFSET 8u  /* from PA */
#define GROUP_PC_OFFSET 16u /* from PA */
#define GROUP_PD_OFFSET 24u /* from PA */

/* GBATEK "LCD OBJ - VRAM Character (Tile) Mapping": tile numbers count 32
 * bytes; in 2D mapping a row of the 32x32 tile matrix is 32 tiles. 8bpp tiles
 * take two numbers, and in 2D mapping bit 0 of the number "is completely
 * ignored". */
#define TILE_NUMBER_BYTES 32u
#define MATRIX_TILES_ACROSS 32u /* "a matrix of 32x32 tiles" */
#define MATRIX_ROW_BYTES (MATRIX_TILES_ACROSS * TILE_NUMBER_BYTES)
#define TILE_8BPP_EVEN_MASK (~1u)

/* GBATEK "LCD OBJ - Overview", OBJ rendering cycles per line. */
#define CYCLES_PER_LINE 1210            /* 304 * 4 - 6 */
#define CYCLES_PER_LINE_HBLANK_FREE 954 /* 240 * 4 - 6 */
#define AFFINE_SETUP_CYCLES 10
#define AFFINE_CYCLES_PER_DOT 2

#define HALF_IN_FIXED_POINT 7u /* n << 7 is n / 2 in 8.8 fixed point */

/* GBATEK "LCD OBJ - OAM Attributes": [shape][size] = { width, height }. */
#define OBJ_SHAPES 3 /* shape 3 is prohibited */
#define OBJ_SIZES 4
#define DIMENSION_WIDTH 0
#define DIMENSION_COUNT 2 /* width, height */
#define DIMENSION_HEIGHT 1
static const uint8_t obj_dimensions[OBJ_SHAPES][OBJ_SIZES][DIMENSION_COUNT] = {
    {{8, 8}, {16, 16}, {32, 32}, {64, 64}}, /* square */
    {{16, 8}, {32, 8}, {32, 16}, {64, 32}}, /* horizontal */
    {{8, 16}, {8, 32}, {16, 32}, {32, 64}}, /* vertical */
};


/* An OBJ on the current line and how many columns of its area to draw. */
struct line_obj {
    const struct ppu_obj *obj; /* in the frame's table */
    int32_t columns;
};

/* colour is read only for the priorities set, priority and
 * semi_transparent only where colour holds a dot: no OBJ dot needs none
 * of them cleared. */
void ppu_obj_clear_line(struct ppu_obj_line *out)
{
    memset(out->in_obj_window, 0, sizeof out->in_obj_window);
    out->priorities = 0;
}

static enum obj_mode mode_of(uint16_t attr0)
{
    return (enum obj_mode)((attr0 >> ATTR0_MODE_SHIFT) & ATTR0_MODE_MASK);
}

/* The PA-PD group attribute 1 selects, into obj. */
static void read_affine_group(struct ppu_obj *obj)
{
    const uint32_t group = ((uint32_t)obj->attr1 >> ATTR1_GROUP_SHIFT) & ATTR1_GROUP_MASK;
    const uint32_t base = group * GROUP_BYTES + GROUP_PA_OFFSET;
    obj->pa = ppu_signed_halfword(ppu_oam_halfword(base));
    obj->pb = ppu_signed_halfword(ppu_oam_halfword(base + GROUP_PB_OFFSET));
    obj->pc = ppu_signed_halfword(ppu_oam_halfword(base + GROUP_PC_OFFSET));
    obj->pd = ppu_signed_halfword(ppu_oam_halfword(base + GROUP_PD_OFFSET));
}

/* Reads OBJ index from OAM; false if it is not displayed at all. X values
 * from x_first_negative on are negative (ppu_view). */
static bool read_obj(uint32_t index, int32_t x_first_negative, struct ppu_obj *obj)
{
    const uint32_t base = index * OAM_OBJ_BYTES;
    obj->attr0 = ppu_oam_halfword(base);
    obj->attr1 = ppu_oam_halfword(base + ATTR1_OFFSET);
    obj->attr2 = ppu_oam_halfword(base + ATTR2_OFFSET);
    obj->affine = (obj->attr0 & ATTR0_AFFINE) != 0;
    const unsigned shape = (unsigned)(obj->attr0 >> ATTR0_SHAPE_SHIFT);
    if ((!obj->affine && (obj->attr0 & ATTR0_DISABLE)) || shape == SHAPE_PROHIBITED
        || mode_of(obj->attr0) == MODE_PROHIBITED)
        return false;
    const unsigned size = (unsigned)(obj->attr1 >> ATTR1_SIZE_SHIFT);
    obj->width = obj_dimensions[shape][size][DIMENSION_WIDTH];
    obj->height = obj_dimensions[shape][size][DIMENSION_HEIGHT];
    const int32_t scale = obj->affine && (obj->attr0 & ATTR0_DOUBLE_SIZE) ? 2 : 1;
    obj->area_width = obj->width * scale;
    obj->area_height = obj->height * scale;
    obj->y = (int32_t)(obj->attr0 & ATTR0_Y_MASK);
    if (obj->y + obj->area_height > Y_RANGE)
        obj->y -= Y_RANGE;
    obj->x = (int32_t)(obj->attr1 & ATTR1_X_MASK);
    if (obj->x >= x_first_negative)
        obj->x -= X_RANGE;
    if (obj->affine)
        read_affine_group(obj);
    else
        obj->pa = obj->pb = obj->pc = obj->pd = 0; /* not used; never left indeterminate */
    return true;
}

static int32_t cycle_cost(const struct ppu_obj *obj)
{
    return obj->affine ? AFFINE_SETUP_CYCLES + AFFINE_CYCLES_PER_DOT * obj->area_width : obj->area_width;
}

/* Whether any of the dots [first, end) is on the GBA's 240-dot line. */
static bool covers_gba_screen(int32_t first, int32_t end)
{
    return first < PPU_SCREEN_WIDTH && end > 0;
}

/* The OBJs on line, in OAM order, cut by the cycle budget. Returns how many.
 * esmeralda-nx wide view: the list takes every OBJ on the view's dots, but
 * only OBJs on the GBA's 240 dots cost cycles, so the budget runs out at the
 * same OBJ as on a GBA line and the screen's OBJs are the GBA's. */
void ppu_obj_table_read(const struct ppu_view *view, struct ppu_obj_table *table)
{
    table->count = 0;
    for (uint32_t index = 0; index < OAM_OBJ_COUNT; index++)
        if (read_obj(index, view->obj_x_first_negative, &table->objs[table->count]))
            table->count++;
}

/* Skipping the OBJs that are not displayed leaves the budget as it was: they
 * cost nothing. */
static unsigned collect_line_objs(uint16_t dispcnt, const struct ppu_view *view, uint16_t line,
                                  const struct ppu_obj_table *table, struct line_obj list[OAM_OBJ_COUNT])
{
    int32_t cycles = (dispcnt & PPU_DISPCNT_HBLANK_FREE) ? CYCLES_PER_LINE_HBLANK_FREE : CYCLES_PER_LINE;
    const int32_t view_end = view->x0 + (int32_t)view->count;
    unsigned count = 0;
    for (unsigned i = 0; i < table->count && cycles > 0; i++) {
        const struct ppu_obj *obj = &table->objs[i];
        if (line < obj->y || line >= obj->y + obj->area_height)
            continue;
        /* esmeralda-nx: as mGBA (see the file header). */
        if (obj->x >= view_end || obj->x + obj->area_width <= view->x0)
            continue;
        list[count].obj = obj;
        list[count].columns = obj->area_width;
        count++;
        if (covers_gba_screen(obj->x, obj->x + obj->area_width))
            cycles -= cycle_cost(obj);
    }
    return count;
}

/* The image dot (tx, ty) that column `col`, row `row` of obj's area shows;
 * false where the area shows nothing (outside a transformed image). */
static bool image_dot(const struct ppu_obj *obj, int32_t col, int32_t row, int32_t *tx, int32_t *ty)
{
    if (!obj->affine) {
        *tx = (obj->attr1 & ATTR1_HFLIP) ? obj->width - 1 - col : col;
        *ty = (obj->attr1 & ATTR1_VFLIP) ? obj->height - 1 - row : row;
        return true;
    }
    /* GBATEK: the rotation centre is the middle of the OBJ (and of its area). */
    const int32_t dx = col - obj->area_width / 2, dy = row - obj->area_height / 2;
    const int32_t fx = obj->pa * dx + obj->pb * dy + (obj->width << HALF_IN_FIXED_POINT);
    const int32_t fy = obj->pc * dx + obj->pd * dy + (obj->height << HALF_IN_FIXED_POINT);
    if (fx < 0 || fy < 0)
        return false;
    *tx = fx >> PPU_FRACTION_BITS;
    *ty = fy >> PPU_FRACTION_BITS;
    return *tx < obj->width && *ty < obj->height;
}

/* How the game numbers OBJ tiles in VRAM: DISPCNT bit 6 (GBATEK "LCD OBJ - VRAM Character (Tile) Mapping"). */
enum obj_mapping { OBJ_MAPPING_2D, OBJ_MAPPING_1D };

/* The offset in the OBJ area of the first byte of row ty of the image's
 * tile column tile_col: 4 bytes of 4bpp dots or 8 of 8bpp. */
static uint32_t tile_row_offset(const struct ppu_obj *obj, enum obj_mapping mapping, uint32_t tile_col, uint32_t ty)
{
    const uint32_t tile = obj->attr2 & ATTR2_TILE_MASK;
    const uint32_t tile_row = ty / PPU_TILE_SIZE, dot_y = ty % PPU_TILE_SIZE;
    const uint32_t tiles_across = (uint32_t)obj->width / PPU_TILE_SIZE;
    if (obj->attr0 & ATTR0_8BPP) {
        const uint32_t first = mapping == OBJ_MAPPING_1D
                                   ? tile * TILE_NUMBER_BYTES
                                         + (tile_row * tiles_across + tile_col) * PPU_TILE_BYTES_8BPP
                                   : (tile & TILE_8BPP_EVEN_MASK) * TILE_NUMBER_BYTES + tile_row * MATRIX_ROW_BYTES
                                         + tile_col * PPU_TILE_BYTES_8BPP;
        return first + dot_y * PPU_TILE_ROW_BYTES_8BPP;
    }
    const uint32_t row_stride = mapping == OBJ_MAPPING_1D ? tiles_across * TILE_NUMBER_BYTES : MATRIX_ROW_BYTES;
    const uint32_t first = tile * TILE_NUMBER_BYTES + tile_row * row_stride + tile_col * PPU_TILE_BYTES_4BPP;
    return first + dot_y * PPU_TILE_ROW_BYTES_4BPP;
}

/* The colour index (0 = transparent) of dot dot_x (0-7) of a tile row. */
static uint32_t row_index(const unsigned char *vram, const struct ppu_obj *obj, uint32_t row_offset, uint32_t dot_x)
{
    if (obj->attr0 & ATTR0_8BPP)
        return ppu_obj_vram_byte(vram, row_offset + dot_x);
    return ppu_4bpp_index(ppu_obj_vram_byte(vram, row_offset + dot_x / PPU_DOTS_PER_BYTE_4BPP), dot_x);
}

/* The colour index (0 = transparent) of image dot (tx, ty). */
static uint32_t colour_index(const unsigned char *vram, const struct ppu_obj *obj, enum obj_mapping mapping,
                             uint32_t tx, uint32_t ty)
{
    return row_index(vram, obj, tile_row_offset(obj, mapping, tx / PPU_TILE_SIZE, ty), tx % PPU_TILE_SIZE);
}

static uint16_t obj_colour(const unsigned char *pltt, const struct ppu_obj *obj, uint32_t index)
{
    if (obj->attr0 & ATTR0_8BPP)
        return ppu_palette_colour(pltt, PPU_OBJ_PALETTE_FIRST + index);
    const uint32_t bank = (uint32_t)(obj->attr2 >> ATTR2_PALETTE_SHIFT);
    return ppu_palette_colour_4bpp(pltt, PPU_OBJ_PALETTE_FIRST, bank, index);
}

/* The mosaic block size along one axis for obj: 1 unless it has mosaic on. */
static int32_t mosaic_size(const struct ppu_obj *obj, uint16_t mosaic, unsigned shift)
{
    return (obj->attr0 & ATTR0_MOSAIC) ? (int32_t)ppu_mosaic_block(mosaic, shift) : 1;
}

/* Writes one dot of obj at line buffer index x, if it wins against what is
 * there. */
static void put_dot(const unsigned char *pltt, const struct ppu_obj *obj, uint32_t index, int32_t x,
                    struct ppu_obj_line *out)
{
    const enum obj_mode mode = mode_of(obj->attr0);
    if (mode == MODE_OBJ_WINDOW) {
        out->in_obj_window[x] = true;
        return;
    }
    const uint8_t priority = (uint8_t)((obj->attr2 >> ATTR2_PRIORITY_SHIFT) & PPU_PRIORITY_MASK);
    if (out->colour[x] != PPU_TRANSPARENT && out->priority[x] <= priority)
        return; /* drawn earlier (lower OAM index) at the same or a better priority */
    out->colour[x] = obj_colour(pltt, obj, index);
    out->priority[x] = priority;
    out->priorities |= (uint8_t)(1u << priority);
    out->semi_transparent[x] = mode == MODE_SEMI_TRANSPARENT;
}

/* draw_obj for an OBJ without rotation/scaling or horizontal mosaic: image
 * row `row` read a tile row at a time, then put eight dots at a time where
 * the line has room for them (put_dot's rule, as GCC vector types: NEON on
 * the Switch). */
typedef uint8_t obj_bytes8 __attribute__((vector_size(8)));
typedef uint16_t obj_dots8 __attribute__((vector_size(16)));
#define OBJ_DOTS8 8

static obj_dots8 load_bytes8(const void *p)
{
    obj_bytes8 v;
    memcpy(&v, p, sizeof v);
    return __builtin_convertvector(v, obj_dots8);
}

static void store_bytes8(void *p, obj_dots8 v)
{
    const obj_bytes8 b = __builtin_convertvector(v, obj_bytes8);
    memcpy(p, &b, sizeof b);
}

static void draw_plain_row(const struct ppu_view *view, const struct ppu_obj *obj, enum obj_mapping mapping,
                           int32_t row, struct ppu_obj_line *out)
{
    const unsigned char *const vram = view->vram, *const pltt = view->pltt;
    const int32_t view_end = view->x0 + (int32_t)view->count;
    const int32_t first = obj->x < view->x0 ? view->x0 - obj->x : 0;
    const int32_t end = obj->x + obj->width > view_end ? view_end - obj->x : obj->width;
    if (first >= end)
        return;
    const uint32_t ty = (uint32_t)((obj->attr1 & ATTR1_VFLIP) ? obj->height - 1 - row : row);
    const bool hflip = (obj->attr1 & ATTR1_HFLIP) != 0;
    uint8_t index[64]; /* by column of the OBJ on screen; the widest OBJ is 64 */
    for (uint32_t tile_col = 0; tile_col < (uint32_t)obj->width / PPU_TILE_SIZE; tile_col++) {
        const uint32_t offset = tile_row_offset(obj, mapping, tile_col, ty);
        for (uint32_t dot_x = 0; dot_x < PPU_TILE_SIZE; dot_x++) {
            const uint32_t tx = tile_col * PPU_TILE_SIZE + dot_x;
            index[hflip ? (uint32_t)obj->width - 1 - tx : tx] = (uint8_t)row_index(vram, obj, offset, dot_x);
        }
    }
    const enum obj_mode mode = mode_of(obj->attr0);
    const bool eight_bpp = (obj->attr0 & ATTR0_8BPP) != 0;
    int32_t col = first;
    if (mode != MODE_OBJ_WINDOW && !eight_bpp) {
        const uint16_t priority = (uint16_t)((obj->attr2 >> ATTR2_PRIORITY_SHIFT) & PPU_PRIORITY_MASK);
        const uint16_t semi = mode == MODE_SEMI_TRANSPARENT;
        const uint32_t bank = PPU_OBJ_PALETTE_FIRST + (uint32_t)(obj->attr2 >> ATTR2_PALETTE_SHIFT) * PPU_PALETTE_BANK_COLOURS;
        obj_dots8 low, high, put = {0};
        memcpy(&low, pltt + bank * PPU_COLOUR_BYTES, sizeof low);
        memcpy(&high, pltt + (bank + OBJ_DOTS8) * PPU_COLOUR_BYTES, sizeof high);
        for (; col + OBJ_DOTS8 <= end; col += OBJ_DOTS8) {
            const int32_t x = obj->x + col - view->x0;
            const obj_dots8 i = load_bytes8(index + col);
            obj_dots8 colour, held;
            memcpy(&held, out->colour + x, sizeof held);
            const obj_dots8 held_priority = load_bytes8(out->priority + x);
            const obj_dots8 wins = (obj_dots8)(i != 0)
                                   & ((obj_dots8)(held == PPU_TRANSPARENT) | (obj_dots8)(held_priority > priority));
            colour = __builtin_shuffle(low, high, i) & PPU_COLOUR_MASK;
            colour = (colour & wins) | (held & ~wins);
            memcpy(out->colour + x, &colour, sizeof colour);
            store_bytes8(out->priority + x, (priority & wins) | (held_priority & ~wins));
            store_bytes8(out->semi_transparent + x, (semi & wins) | (load_bytes8(out->semi_transparent + x) & ~wins));
            put |= wins;
        }
        for (unsigned k = 0; k < OBJ_DOTS8; k++)
            if (put[k] != 0)
                out->priorities |= (uint8_t)(1u << priority);
    }
    for (; col < end; col++)
        if (index[col] != 0)
            put_dot(pltt, obj, index[col], obj->x + col - view->x0, out);
}

static void draw_obj(const struct ppu_regs *regs, const struct ppu_view *view, const struct line_obj *entry,
                     uint16_t line, struct ppu_obj_line *out)
{
    const unsigned char *const vram = view->vram, *const pltt = view->pltt;
    const int32_t view_end = view->x0 + (int32_t)view->count;
    const struct ppu_obj *obj = entry->obj;
    const enum obj_mapping mapping = (regs->dispcnt & PPU_DISPCNT_OBJ_1D) ? OBJ_MAPPING_1D : OBJ_MAPPING_2D;
    const int32_t mosaic_w = mosaic_size(obj, regs->mosaic, PPU_MOSAIC_OBJ_H_SHIFT);
    const int32_t mosaic_h = mosaic_size(obj, regs->mosaic, PPU_MOSAIC_OBJ_V_SHIFT);
    int32_t sample_line = line - line % mosaic_h;
    if (sample_line < obj->y)
        sample_line = obj->y;
    const int32_t row = sample_line - obj->y;
    if (!obj->affine && mosaic_w == 1) {
        draw_plain_row(view, obj, mapping, row, out);
        return;
    }
    for (int32_t col = 0; col < entry->columns; col++) {
        const int32_t x = obj->x + col;
        if (x < view->x0)
            continue;
        if (x >= view_end)
            break;
        int32_t sample_x = mosaic_w == 1 ? x : x - ppu_floor_mod(x, mosaic_w);
        if (sample_x < obj->x)
            sample_x = obj->x;
        int32_t tx, ty;
        if (!image_dot(obj, sample_x - obj->x, row, &tx, &ty))
            continue;
        const uint32_t index = colour_index(vram, obj, mapping, (uint32_t)tx, (uint32_t)ty);
        if (index != 0)
            put_dot(pltt, obj, index, x - view->x0, out);
    }
}

void ppu_obj_render_line(const struct ppu_regs *regs, const struct ppu_view *view, uint16_t line,
                         const struct ppu_obj_table *table, struct ppu_obj_line *out)
{
    struct line_obj list[OAM_OBJ_COUNT];
    struct ppu_obj_table live;
    if (table == NULL) {
        ppu_obj_table_read(view, &live);
        table = &live;
    }
    const unsigned count = collect_line_objs(regs->dispcnt, view, line, table, list);
    ppu_obj_clear_line(out);
    if (count == 0)
        return;
    for (unsigned x = 0; x < PPU_LINE_MAX; x++)
        out->colour[x] = PPU_TRANSPARENT;
    for (unsigned i = 0; i < count; i++)
        draw_obj(regs, view, &list[i], line, out);
}
