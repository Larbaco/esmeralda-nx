/*
 * battle_view.c: a battle's widescreen view, pret's
 * include/platform/battle_view.h (patch 0090), on the PPU's wide view
 * (ppu.h). The battle shows it from its V-Blank handler for the next frame
 * only, so a frame is wide exactly while the battle's screen is up.
 * docs/WIDESCREEN.md.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "platform/battle_view.h"
#include "platform/port_settings.h"
#include "ppu.h"

_Static_assert(BATTLE_VIEW_MAP_COLUMNS == PPU_WIDE_MAP_COLUMNS && BATTLE_VIEW_MAP_ROWS == PPU_WIDE_MAP_ROWS_MAX,
               "BG0's wide map is the PPU's, as tall as BG0's 512-dot map");
_Static_assert(BATTLE_VIEW_UNDRAWN == PPU_WIDE_MAP_UNDRAWN, "the same undrawn entry");

/* What BG3's margins show while a move's background is loaded (patch 0093):
 * PPU_MARGIN_OWN_MAP (the environment's, or a 64-tile move background),
 * PPU_MARGIN_OWN_WRAP every bg3_wrap dots, or PPU_MARGIN_OWN_MIRROR. */
static enum ppu_margin bg3_margin = PPU_MARGIN_OWN_MAP;
static uint16_t bg3_wrap;

/* Whether columns c and c + period of the map's first rows hold the same
 * entries for every c from 0 to last - period. */
static bool repeats(const unsigned short *map, unsigned rows, unsigned last, unsigned period)
{
    for (unsigned c = 0; c + period <= last; c++)
        for (unsigned r = 0; r < rows; r++)
            if (map[r * 32 + c] != map[r * 32 + c + period])
                return false;
    return true;
}

void PlatformBattleViewMoveBg(int id, const unsigned short *map, unsigned columns, unsigned rows)
{
    const unsigned shown = rows < 20 ? rows : 20; /* the rows the GBA shows at rest */
    unsigned period = 0;

    bg3_margin = PPU_MARGIN_OWN_MAP;
    if (map == NULL)
        return;
    if (columns == 32) {
        /* The whole block repeats (THUNDER, NIGHT SHADE...): it shows on past
         * the edges as on a 256-dot BG, which is how the GBA scrolls these. */
        for (unsigned p = 1; p <= 16 && !period; p++)
            if (32 % p == 0 && repeats(map, shown, 31, p))
                period = 32;
        /* Else the 30 columns the GBA shows repeat, but not columns 30-31,
         * which hold something else (PSYCHIC): repeat the 30's pattern. */
        for (unsigned p = 1; p <= 15 && !period; p++)
            if (repeats(map, shown, 29, p))
                period = p * (30 / p);
        if (period) {
            bg3_margin = PPU_MARGIN_OWN_WRAP;
            bg3_wrap = (uint16_t)(period * 8);
        } else {
            /* One picture 30 tiles wide (CRUNCH's vignette, HYPER FANG's
             * rays): mirrored at the screen's edges, without a seam. */
            bg3_margin = PPU_MARGIN_OWN_MIRROR;
        }
    }
    char event[96];
    if (bg3_margin == PPU_MARGIN_OWN_WRAP)
        snprintf(event, sizeof event, "battle: move background %d, BG3 margins repeat it every %u dots", id,
                 (unsigned)bg3_wrap);
    else if (bg3_margin == PPU_MARGIN_OWN_MIRROR)
        snprintf(event, sizeof event, "battle: move background %d, BG3 margins mirror the screen's edges", id);
    else
        snprintf(event, sizeof event, "battle: move background %d, BG3 margins read its %u-dot map", id,
                 columns * 8);
    PlatformControlEvent(event);
}

int PlatformBattleViewMargin(void)
{
    return ppu_line_width() == PPU_VIEW_WIDTH ? PPU_VIEW_MARGIN : 0;
}

void PlatformBattleViewShow(const unsigned short *bg0, const unsigned short bias[4][2], unsigned no_margins,
                            unsigned first_block)
{
    struct ppu_wide_view view = {
        .margin = {PPU_MARGIN_WIDE_MAP, PPU_MARGIN_OWN_MAP, PPU_MARGIN_OWN_MAP, PPU_MARGIN_OWN_MAP},
        .map = {bg0, NULL, NULL, NULL},
        .until_vblank = true,
    };
    for (unsigned bg = 0; bg < PPU_BG_LAYERS; bg++) {
        if (no_margins & (1u << bg)) {
            view.margin[bg] = PPU_MARGIN_NONE;
            view.map[bg] = NULL;
        } else if (bg == 3 && bg3_margin != PPU_MARGIN_OWN_MAP) {
            view.margin[bg] = bg3_margin;
            view.wrap[bg] = bg3_wrap;
        } else if (bg > 0 && (first_block & (1u << bg))) {
            view.margin[bg] = PPU_MARGIN_OWN_WRAP;
            view.wrap[bg] = 256;
        }
    }
    memcpy(view.hofs_bias, bias, sizeof view.hofs_bias);
    ppu_wide_show(&view);
}
