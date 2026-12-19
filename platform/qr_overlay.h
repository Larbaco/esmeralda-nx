/* Draw the companion app's QR code on the final SDL target only, as the speed digits are (speed_overlay.h). The replay's
 * GBA pixels stay intact. unit is the size of a module in target pixels (6 on a 720p frame, 8 on 1080p, 1 on the host's
 * logical 284x160 target); area is where the game's picture is on the target. The code goes at its right edge, centred
 * up and down, on a white quiet zone of four modules, so a phone's camera reads it. */
#ifndef QR_OVERLAY_H
#define QR_OVERLAY_H

#include <SDL.h>

#include "companion_qr.h"

static inline void draw_qr(SDL_Renderer *renderer, int unit, SDL_Rect area)
{
    static struct companion_qr qr; /* the render thread's alone */
    const int quiet = 4;

    if (!companion_qr_current(&qr))
        return;
    int total = (qr.side + 2 * quiet) * unit;
    SDL_Rect box = {area.x + area.w - total - 2 * unit, area.y + (area.h - total) / 2, total, total};

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderFillRect(renderer, &box);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    for (int y = 0; y < qr.side; y++) {
        for (int x = 0; x < qr.side; x++) {
            if (qr.dark[y * qr.side + x]) {
                SDL_Rect module = {box.x + (quiet + x) * unit, box.y + (quiet + y) * unit, unit, unit};
                SDL_RenderFillRect(renderer, &module);
            }
        }
    }
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
}
#endif
