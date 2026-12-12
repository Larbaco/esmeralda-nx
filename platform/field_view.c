/*
 * field_view.c: the field's widescreen view, pret's
 * include/platform/field_view.h (patch 0020), on the PPU's wide view
 * (ppu.h). The field draws the map columns beside the GBA screen into wide
 * BG maps and hands them over here from its V-Blank handler; the PPU draws
 * them in the margins of the frames that follow. docs/WIDESCREEN.md.
 */
#include <stdbool.h>
#include <stddef.h>

#include "field_view_host.h"
#include "platform/field_view.h"
#include "ppu.h"

_Static_assert(FIELD_VIEW_MAP_COLUMNS == PPU_WIDE_MAP_COLUMNS && FIELD_VIEW_MAP_ROWS == PPU_WIDE_MAP_ROWS,
               "the field's wide maps are the PPU's");
_Static_assert(FIELD_VIEW_UNDRAWN == PPU_WIDE_MAP_UNDRAWN, "the same undrawn entry");

int PlatformFieldViewMargin(void)
{
    return ppu_line_width() == PPU_VIEW_WIDTH ? PPU_VIEW_MARGIN : 0;
}

void PlatformFieldViewShow(const unsigned short *bg1, const unsigned short *bg2, const unsigned short *bg3,
                           unsigned short hofsBias)
{
    const uint16_t *const maps[PPU_BG_LAYERS] = {NULL, bg1, bg2, bg3};
    ppu_wide_show(maps, hofsBias);
}

void PlatformFieldViewHide(void)
{
    ppu_wide_hide();
}

static bool check;

void field_view_set_check(bool on)
{
    check = on;
}

int PlatformFieldViewCheck(void)
{
    return check;
}
