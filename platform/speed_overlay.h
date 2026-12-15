/* Draw on the final SDL target only. The replay's GBA pixels stay intact. */
#ifndef SPEED_OVERLAY_H
#define SPEED_OVERLAY_H

#include <SDL.h>

static inline void draw_speed(SDL_Renderer *renderer, int speed, int unit)
{
    /* Five rows of three bits, then the multiplication sign. */
    static const unsigned char glyph[][5] = {
        {0}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
        {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 2, 2, 2}, {7, 5, 7, 5, 7}, {0, 5, 2, 5, 0},
    };
    if (speed < 2 || speed > 8)
        return;
    SDL_Rect box = {2 * unit, 2 * unit, 11 * unit, 9 * unit};
    SDL_SetRenderDrawColor(renderer, 20, 28, 44, 255);
    SDL_RenderFillRect(renderer, &box);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    for (int i = 0; i < 2; i++) {
        for (int y = 0; y < 5; y++) {
            for (int x = 0; x < 3; x++) {
                if (glyph[i ? 9 : speed][y] & (4 >> x)) {
                    SDL_Rect dot = {(4 + 4 * i + x) * unit, (4 + y) * unit, unit, unit};
                    SDL_RenderFillRect(renderer, &dot);
                }
            }
        }
    }
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
}
#endif
