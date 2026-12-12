/* esmeralda-nx-skeleton: drives nx_host.h the way the game will, without the
 * game. Each frame draws a 284x160 GBA-colour test pattern, queues one
 * frame's worth of a 440 Hz tone, and calls nx_host_present.
 *
 * Pad: GBA keys light their box at the bottom; ZR = fast-forward (host);
 * X = toggle nearest/sharp; ZL held = stop queueing audio (underrun test);
 * Plus+Minus = quit.
 *
 * sdmc:/switch/esmeralda-nx/skeleton-flags.txt, whitespace-separated, for
 * scripted runs: frames=N (quit after N frames), ff=N, filter=nearest|sharp,
 * uncapped, crash=sim@N (simulated crash at frame N), width=N.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <switch.h>

#include "nx_host.h"
#include "nx_internal.h"

#define FB_H 160
#define FB_MAX_W 400
#define TONE_HZ 440.0
#define TONE_AMP 3000.0

static uint16_t s_fb[FB_MAX_W * FB_H];

typedef struct {
    long frames;   /* 0 = run until HOME */
    int ff;        /* -1 = host default */
    int filter;    /* -1 = host default */
    int uncapped;
    long crash_at; /* -1 = never */
    int width;
} Flags;

static uint16_t rgb(int r, int g, int b) {
    return (uint16_t)((r & 31) | ((g & 31) << 5) | ((b & 31) << 10));
}

static void fill(int w, int x0, int y0, int x1, int y1, uint16_t c) {
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            s_fb[y * w + x] = c;
        }
    }
}

static void draw_pattern(int w, uint64_t frame, const NxInput *in) {
    static const uint16_t bars[8] = {
        0x001F, 0x03E0, 0x7C00, 0x7FE0, 0x7C1F, 0x03FF, 0x7FFF, 0x0000,
    };
    static const uint16_t key_order[10] = {
        NX_KEY_A, NX_KEY_B, NX_KEY_SELECT, NX_KEY_START, NX_KEY_RIGHT,
        NX_KEY_LEFT, NX_KEY_UP, NX_KEY_DOWN, NX_KEY_R, NX_KEY_L,
    };

    for (int y = 0; y < FB_H; y++) {
        for (int x = 0; x < w; x++) {
            s_fb[y * w + x] = rgb(x * 31 / w, y * 31 / FB_H, 12);
        }
    }
    for (int i = 0; i < 8; i++) {
        fill(w, 2 + i * (w - 4) / 8, 2, 2 + (i + 1) * (w - 4) / 8, 30, bars[i]);
    }
    /* 1 px checkerboard and 2 px stripes: nearest vs sharp shows here. */
    for (int y = 36; y < 76; y++) {
        for (int x = 4; x < 44; x++) {
            s_fb[y * w + x] = ((x + y) & 1) ? 0x7FFF : 0x0000;
        }
        for (int x = 48; x < 88; x++) {
            s_fb[y * w + x] = ((x >> 1) & 1) ? 0x7FFF : 0x0000;
        }
    }
    /* Moving bar: one pixel per frame. */
    fill(w, (int)(frame % (uint64_t)(w - 4)), 80, (int)(frame % (uint64_t)(w - 4)) + 4, 120, 0x7FFF);
    /* Frame counter, 16 bits, LSB on the right. */
    for (int i = 0; i < 16; i++) {
        int x = w - 8 - i * 8;
        fill(w, x, 124, x + 6, 130, ((frame >> i) & 1) ? 0x7FFF : rgb(4, 4, 4));
    }
    for (int i = 0; i < 10; i++) {
        int x = 4 + i * 22;
        fill(w, x, 140, x + 18, 154, (in->keys & key_order[i]) ? rgb(0, 31, 0) : rgb(6, 6, 6));
    }
    if (in->fast_forward) {
        fill(w, w - 24, 36, w - 4, 56, rgb(31, 0, 0));
    }
    /* 1 px border: shows the whole frame reached the screen. */
    fill(w, 0, 0, w, 1, 0x7FFF);
    fill(w, 0, FB_H - 1, w, FB_H, 0x7FFF);
    fill(w, 0, 0, 1, FB_H, 0x7FFF);
    fill(w, w - 1, 0, w, FB_H, 0x7FFF);
}

static Flags read_flags(void) {
    Flags f = {0, -1, -1, 0, -1, 284};
    char tok[64];
    FILE *fp = fopen("sdmc:/switch/esmeralda-nx/skeleton-flags.txt", "r");

    if (fp == NULL) {
        return f;
    }
    while (fscanf(fp, "%63s", tok) == 1) {
        if (strncmp(tok, "frames=", 7) == 0) {
            f.frames = atol(tok + 7);
        } else if (strncmp(tok, "ff=", 3) == 0) {
            f.ff = atoi(tok + 3);
        } else if (strcmp(tok, "filter=nearest") == 0) {
            f.filter = NX_FILTER_NEAREST;
        } else if (strcmp(tok, "filter=sharp") == 0) {
            f.filter = NX_FILTER_SHARP;
        } else if (strcmp(tok, "uncapped") == 0) {
            f.uncapped = 1;
        } else if (strncmp(tok, "crash=sim@", 10) == 0) {
            f.crash_at = atol(tok + 10);
        } else if (strncmp(tok, "width=", 6) == 0) {
            f.width = atoi(tok + 6);
        }
        nx_host_log("skeleton: flag %s", tok);
    }
    fclose(fp);
    if (f.width < 240 || f.width > FB_MAX_W) {
        f.width = 284;
    }
    return f;
}

int main(void) {
    static int16_t audio[2 * 1024];
    Flags flags;
    NxFilter filter = NX_FILTER_SHARP;
    double phase = 0.0, audio_due = 0.0;
    const double frames_per_tick = NX_HOST_AUDIO_RATE * NX_HOST_FRAME_NS / 1e9;
    uint64_t frame = 0;
    uint64_t prev_buttons = 0;
    bool starving = false;

    if (!nx_host_init("esmeralda-nx skeleton")) {
        nx_host_shutdown();
        return 1;
    }
    nx_host_log("skeleton: rev %s", NX_GIT_REV);
    printf("skeleton: stdout reaches stdout.log\n");
    fprintf(stderr, "skeleton: stderr reaches stderr.log\n");

    flags = read_flags();
    if (flags.ff >= 0) nx_host_set_ff_multiplier(flags.ff);
    if (flags.filter >= 0) filter = (NxFilter)flags.filter;
    if (flags.uncapped) nx_host_set_uncapped(true);
    nx_host_set_filter(filter);

    while (!nx_host_should_quit()) {
        NxInput in = nx_host_poll_input();
        uint64_t pressed = in.buttons & ~prev_buttons;
        bool starve = (in.buttons & HidNpadButton_ZL) != 0;
        int n;

        prev_buttons = in.buttons;
        if (pressed & HidNpadButton_X) {
            filter = filter == NX_FILTER_SHARP ? NX_FILTER_NEAREST : NX_FILTER_SHARP;
            nx_host_set_filter(filter);
        }
        if ((in.buttons & HidNpadButton_Plus) && (in.buttons & HidNpadButton_Minus)) {
            nx_host_log("skeleton: Plus+Minus, quitting at frame %llu", (unsigned long long)frame);
            break;
        }
        if (flags.frames > 0 && frame >= (uint64_t)flags.frames) {
            nx_host_log("skeleton: frames=%ld reached, quitting", flags.frames);
            break;
        }
        if (flags.crash_at >= 0 && frame == (uint64_t)flags.crash_at) {
            nx_crash_simulate();
        }
        if (starve != starving) {
            starving = starve;
            nx_host_log("skeleton: ZL %s at frame %llu", starve ? "held, audio not queued (underrun test)" : "released, audio queued",
                        (unsigned long long)frame);
        }

        draw_pattern(flags.width, frame, &in);

        audio_due += frames_per_tick;
        n = (int)audio_due;
        audio_due -= n;
        for (int i = 0; i < n; i++) {
            int16_t s = (int16_t)(TONE_AMP * sin(phase));
            audio[2 * i] = s;
            audio[2 * i + 1] = s;
            phase += 2.0 * M_PI * TONE_HZ / NX_HOST_AUDIO_RATE;
            if (phase > 2.0 * M_PI) phase -= 2.0 * M_PI;
        }
        if (!starving) {
            nx_host_queue_audio(audio, n);
        }

        nx_host_present(s_fb, flags.width, FB_H);
        frame++;
    }
    nx_host_shutdown();
    return 0;
}
