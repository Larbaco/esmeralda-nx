/* qr_overlay.h on a software renderer: the code the overlay draws on a 1280x720 frame (6 pixel modules) and on the host's
 * 284x160 logical target (1 pixel modules), saved as BMP files for tests/companion/qr_overlay_check.py to decode.
 * Built only where SDL2 is installed (the plain host build has no window). usage: qr_overlay_test OUT_DIR */
#include <arpa/inet.h>
#include <stdio.h>

#include "qr_overlay.h"

static int render(const char *path, int w, int h, int unit, SDL_Rect area)
{
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer *renderer = surface ? SDL_CreateSoftwareRenderer(surface) : NULL;

    if (renderer == NULL)
        return 1;
    SDL_SetRenderDrawColor(renderer, 40, 60, 120, 255); /* a game picture behind it */
    SDL_RenderClear(renderer);
    draw_qr(renderer, unit, area);
    SDL_RenderPresent(renderer);
    if (SDL_SaveBMP(surface, path) != 0)
        return 1;
    SDL_DestroyRenderer(renderer);
    SDL_FreeSurface(surface);
    return 0;
}

int main(int argc, char **argv)
{
    struct in_addr a;
    char path[512];
    int bad = 0;

    if (argc != 2 || SDL_Init(0) != 0)
        return 2;
    inet_pton(AF_INET, "192.0.2.7", &a);
    companion_qr_wanted(true, a.s_addr, 8765);
    snprintf(path, sizeof path, "%s/overlay-720p.bmp", argv[1]);
    bad |= render(path, 1280, 720, 6, (SDL_Rect){160, 0, 960, 720});
    snprintf(path, sizeof path, "%s/overlay-host.bmp", argv[1]);
    bad |= render(path, 284, 160, 1, (SDL_Rect){0, 0, 284, 160});
    companion_qr_wanted(false, 0, 0);
    snprintf(path, sizeof path, "%s/overlay-hidden.bmp", argv[1]);
    bad |= render(path, 1280, 720, 6, (SDL_Rect){160, 0, 960, 720});
    SDL_Quit();
    return bad;
}
