/*
 * video_sdl.c: video.h with SDL2.
 *
 * Keys: arrows, Z = A, X = B, Enter = Start, Backspace = Select, A = L,
 * S = R, C/V = X/Y, Q/O = ZL/ZR.
 */
#include <SDL.h>
#include <stdio.h>

#include "gba_timing.h"
#include "input.h"
#include "video.h"
#include "qr_overlay.h"
#include "speed_overlay.h"

#define HEIGHT 160
#define SCALE 3

static struct {
    int width;
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    uint64_t next_frame;
} video;

int video_init(unsigned width)
{
    video.width = (int)width;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        (void)fprintf(stderr, "video: SDL_Init: %s\n", SDL_GetError());
        return -1;
    }
    video.window = SDL_CreateWindow("esmeralda-nx", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, video.width * SCALE,
                                    HEIGHT * SCALE, SDL_WINDOW_RESIZABLE);
    if (video.window != NULL)
        video.renderer = SDL_CreateRenderer(video.window, -1, 0);
    if (video.renderer != NULL)
        video.texture = SDL_CreateTexture(video.renderer, SDL_PIXELFORMAT_XBGR1555, SDL_TEXTUREACCESS_STREAMING,
                                          video.width, HEIGHT);
    if (video.texture == NULL) {
        (void)fprintf(stderr, "video: %s\n", SDL_GetError());
        video_shutdown();
        return -1;
    }
    (void)SDL_RenderSetLogicalSize(video.renderer, video.width, HEIGHT);
    video.next_frame = SDL_GetPerformanceCounter();
    return 0;
}

void video_shutdown(void)
{
    if (video.texture != NULL)
        SDL_DestroyTexture(video.texture);
    if (video.renderer != NULL)
        SDL_DestroyRenderer(video.renderer);
    if (video.window != NULL)
        SDL_DestroyWindow(video.window);
    video.texture = NULL;
    video.renderer = NULL;
    video.window = NULL;
    SDL_Quit();
}

static uint16_t keyboard_keys(void)
{
    static const struct {
        SDL_Scancode scancode;
        uint16_t key;
    } map[] = {
        {SDL_SCANCODE_Z, INPUT_A},          {SDL_SCANCODE_X, INPUT_B},         {SDL_SCANCODE_BACKSPACE, INPUT_SELECT},
        {SDL_SCANCODE_RETURN, INPUT_START}, {SDL_SCANCODE_RIGHT, INPUT_RIGHT}, {SDL_SCANCODE_LEFT, INPUT_LEFT},
        {SDL_SCANCODE_UP, INPUT_UP},        {SDL_SCANCODE_DOWN, INPUT_DOWN},   {SDL_SCANCODE_S, INPUT_R},
        {SDL_SCANCODE_A, INPUT_L},          {SDL_SCANCODE_C, INPUT_X},         {SDL_SCANCODE_V, INPUT_Y},
        {SDL_SCANCODE_Q, INPUT_ZL},         {SDL_SCANCODE_O, INPUT_ZR},
    };
    const Uint8 *state = SDL_GetKeyboardState(NULL);
    uint16_t keys = 0;

    for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++) {
        if (state[map[i].scancode])
            keys |= map[i].key;
    }
    return keys;
}

/* A frame of another width: a texture of that width, shown at the same
 * scale (the window keeps its size). */
static void resize(int width)
{
    SDL_Texture *texture = SDL_CreateTexture(video.renderer, SDL_PIXELFORMAT_XBGR1555, SDL_TEXTUREACCESS_STREAMING,
                                             width, HEIGHT);

    if (texture == NULL) {
        (void)fprintf(stderr, "video: %s\n", SDL_GetError());
        return;
    }
    SDL_DestroyTexture(video.texture);
    video.texture = texture;
    video.width = width;
    (void)SDL_RenderSetLogicalSize(video.renderer, video.width, HEIGHT);
}

bool video_present(const uint16_t *pixels, unsigned width, uint16_t *held)
{
    SDL_Event event;

    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT)
            return false;
    }
    if ((int)width != video.width)
        resize((int)width);
    if ((int)width == video.width)
        (void)SDL_UpdateTexture(video.texture, NULL, pixels, video.width * (int)sizeof pixels[0]);
    (void)SDL_RenderClear(video.renderer);
    (void)SDL_RenderCopy(video.renderer, video.texture, NULL, NULL);
    draw_speed(video.renderer, input_speed(), 1);
    draw_qr(video.renderer, 1, (SDL_Rect){0, 0, video.width, HEIGHT});
    SDL_RenderPresent(video.renderer);
    *held = keyboard_keys();
    return true;
}

void video_set_sharp_filter(bool sharp)
{
    (void)sharp;
}

void video_picture_start(void)
{
}

/* The window converts the whole picture in video_present. */
void video_line_drawn(unsigned line, const uint16_t *row, unsigned width)
{
    (void)line;
    (void)row;
    (void)width;
}

void video_pace(void)
{
    const uint64_t frequency = SDL_GetPerformanceFrequency();
    const uint64_t period = frequency * GBA_CYCLES_PER_FRAME / GBA_CPU_HZ / (unsigned)input_speed();
    uint64_t now = SDL_GetPerformanceCounter();

    video.next_frame += period;
    if (now > video.next_frame + 4 * period) {
        video.next_frame = now; /* far behind (a breakpoint, a stall): start over */
        return;
    }
    while ((now = SDL_GetPerformanceCounter()) < video.next_frame) {
        uint64_t left_ms = (video.next_frame - now) * 1000 / frequency;
        if (left_ms > 1)
            SDL_Delay((Uint32)(left_ms - 1));
    }
}
