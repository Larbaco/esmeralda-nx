/*
 * battle_view.c: a battle's widescreen view, pret's
 * include/platform/battle_view.h (patch 0090), on the PPU's wide view
 * (ppu.h). The battle shows it from its V-Blank handler for the next frame
 * only, so a frame is wide exactly while the battle's screen is up.
 * docs/WIDESCREEN.md.
 */
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "platform/battle_view.h"
#include "ppu.h"

_Static_assert(BATTLE_VIEW_MAP_COLUMNS == PPU_WIDE_MAP_COLUMNS && BATTLE_VIEW_MAP_ROWS == PPU_WIDE_MAP_ROWS_MAX,
               "BG0's wide map is the PPU's, as tall as BG0's 512-dot map");
_Static_assert(BATTLE_VIEW_UNDRAWN == PPU_WIDE_MAP_UNDRAWN, "the same undrawn entry");

int PlatformBattleViewMargin(void)
{
    return ppu_line_width() == PPU_VIEW_WIDTH ? PPU_VIEW_MARGIN : 0;
}

void PlatformBattleViewShow(const unsigned short *bg0, const unsigned short bias[4][2], unsigned no_margins)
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
        }
    }
    memcpy(view.hofs_bias, bias, sizeof view.hofs_bias);
    ppu_wide_show(&view);
}
