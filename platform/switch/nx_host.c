/* The Switch host behind nx_host.h: SDL2 video from the switch portlibs,
 * libnx audren audio (nx_audio.c) and pad input, frame pacing on the system
 * tick, and the per-frame log.
 *
 * Video: a render thread on core 2 owns the SDL renderer (its GL context
 * is current there only). The game thread hands it each picture at the
 * frame boundary and goes on; the render thread waits until every row of
 * the picture is converted (the line workers may still be drawing it), then
 * uploads, renders and presents it. Two picture buffers: the workers
 * convert the next picture into one while the render thread uploads the
 * other, and a hand-over first waits for the previous picture to be done.
 *
 * Pacing: absolute deadlines every NX_HOST_FRAME_NS / multiplier, slept to
 * with svcSleepThread up to the last 1.5 ms, which spin on the system tick
 * (nx_host_set_pace_spin). The renderer runs without vsync, so the GBA's
 * 59.7275 Hz, not the panel's 60 Hz, sets the game speed (on a 60 Hz panel
 * one refresh in ~224 repeats a frame). Falling more than 4 frames behind
 * (HOME, sleep) resyncs instead of running the backlog at full speed.
 */
#include "nx_host.h"
#include "nx_internal.h"

#include <math.h>
#include <stdatomic.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <SDL.h>
#include "../qr_overlay.h"
#include "../speed_overlay.h"
#include <switch.h>

#define DRAW_MIN_NS 16600000ull /* under FF, draw at most once per refresh */
#define STICK_DEADZONE 8192

static SDL_Window *s_win;
static SDL_Renderer *s_ren;
static SDL_Texture *s_tex;   /* game frame, nearest */
static SDL_Texture *s_sharp; /* integer-upscaled frame, bilinear */
static int s_tex_w, s_tex_h, s_sharp_w, s_sharp_h;
static int s_out_w, s_out_h;
static uint32_t s_lut[32768]; /* GBA 555 -> SDL ABGR8888 (R,G,B,A bytes) */
#define PICTURE_MAX_W 512
#define PICTURE_MAX_H 256
/* The pictures as uploaded, rows packed: s_fill is the one the next
 * picture is converted into, the other may be the render thread's.
 * s_rows counts each one's converted rows. */
static uint32_t s_rgba[2][PICTURE_MAX_W * PICTURE_MAX_H];
static atomic_int s_rows[2];
static int s_rows_wanted[2]; /* the picture's height, set before its rows */
static int s_fill;

#define RENDER_STACK 0x100000
#define RENDER_PRIORITY 0x2C /* the game thread's */
#define RENDER_CORE 2
static struct {
    Thread thread;
    Mutex lock;
    CondVar wake; /* the render thread waits for a picture, a resize or quit */
    CondVar done; /* the game thread waits for the picture before to be done */
    CondVar rows; /* the render thread waits for a picture's last rows */
    bool started; /* the thread runs and has created the renderer */
    bool ready;   /* under lock: the thread has tried to create the renderer */
    bool quit;    /* under lock */
    bool pending; /* under lock: a picture handed over and not yet taken */
    bool busy;    /* under lock: the render thread is drawing a picture */
    int speed;          /* under lock: speed when this picture was handed over */
    int buffer, w, h;   /* under lock: the picture handed over */
    int win_w, win_h;   /* under lock: the window size to set, 0 when set */
    uint64_t render_ns; /* under lock: the last picture's upload + render + present */
    uint64_t start_ns;  /* under lock: the handed-over picture's frame start */
    uint64_t shown_ns;  /* under lock: the last picture's frame start to its present's end */
} s_render;

static AppletOperationMode s_mode;
static NxFilter s_filter = NX_FILTER_SHARP;
static int s_game_speed; /* zero for the standalone skeleton */
static int s_ff_mult = 3;
static bool s_uncapped;
/* The end of each pacing wait spins this long instead of sleeping: in
 * Ryujinx a sleep wakes up to 1-3 ms late in about 1 frame in 100, which is
 * G2's p99 budget (docs/NX_GAME.md, "Performance"). */
#define DEFAULT_SPIN_NS 1500000ull
static uint64_t s_spin_ns = DEFAULT_SPIN_NS;
static bool s_quit;
static bool s_video_ok;

static PadState s_pad;
static NxInput s_input;

static uint64_t s_frame;
static double s_deadline_ns;
static uint64_t s_boundary_ns; /* last frame boundary */
static uint64_t s_first_boundary_ns;
static uint64_t s_last_draw_ns;
static uint64_t s_resyncs;
static uint64_t s_stage_ns[NX_HOST_STAGES];
static uint64_t s_companion_ns;

static uint64_t now_ns(void) {
    return armTicksToNs(armGetSystemTick());
}

void nx_host_log(const char *fmt, ...) {
    char line[512];
    va_list ap;
    int n = snprintf(line, sizeof(line), "[%10.3f] ", (double)now_ns() / 1e9);

    va_start(ap, fmt);
    vsnprintf(line + n, sizeof(line) - (size_t)n - 1, fmt, ap);
    va_end(ap);
    n = (int)strlen(line);
    line[n++] = '\n';
    nx_log_write(NX_LOG_BOOT, line, (size_t)n);
}

const char *nx_host_run_dir(void) {
    return nx_log_run_dir();
}

static void panel_size(AppletOperationMode m, int *w, int *h) {
    *w = m == AppletOperationMode_Console ? 1920 : 1280;
    *h = m == AppletOperationMode_Console ? 1080 : 720;
}

static const char *mode_name(AppletOperationMode m) {
    return m == AppletOperationMode_Console ? "docked" : "handheld";
}

static const char *filter_name(NxFilter f) {
    return f == NX_FILTER_SHARP ? "sharp" : "nearest";
}

static void build_lut(void) {
    for (uint32_t c = 0; c < 32768; c++) {
        uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
        r = (r << 3) | (r >> 2);
        g = (g << 3) | (g >> 2);
        b = (b << 3) | (b >> 2);
        s_lut[c] = 0xFF000000u | (b << 16) | (g << 8) | r;
    }
}

static SDL_Texture *make_texture(int access, int w, int h, SDL_ScaleMode mode) {
    SDL_Texture *t = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ABGR8888, access, w, h);

    if (t == NULL) {
        nx_host_log("video: SDL_CreateTexture %dx%d failed: %s", w, h, SDL_GetError());
        return NULL;
    }
    SDL_SetTextureScaleMode(t, mode);
    return t;
}

int nx_host_picture_begin(int h) {
    const int buffer = s_fill;

    s_rows_wanted[buffer] = h;
    atomic_store(&s_rows[buffer], 0);
    return buffer;
}

void nx_host_convert_row(int buffer, int y, const uint16_t *gba555, int w) {
    uint32_t *row = &s_rgba[buffer][(size_t)y * (size_t)w];

    if (y < 0 || y >= PICTURE_MAX_H || w <= 0 || w > PICTURE_MAX_W) {
        return;
    }
    for (int x = 0; x < w; x++) {
        row[x] = s_lut[gba555[x] & 0x7FFF];
    }
    if (atomic_fetch_add(&s_rows[buffer], 1) + 1 == s_rows_wanted[buffer] && s_render.started) {
        mutexLock(&s_render.lock);
        condvarWakeAll(&s_render.rows);
        mutexUnlock(&s_render.lock);
    }
}

/* Draws s_rgba[buffer], w x h. On the render thread. */
static void draw_frame(int buffer, int w, int h, int speed) {
    int ow, oh, dw, dh;
    float scale;
    SDL_Rect dst;

    if (s_tex == NULL || s_tex_w != w || s_tex_h != h) {
        if (s_tex != NULL) {
            SDL_DestroyTexture(s_tex);
        }
        s_tex = make_texture(SDL_TEXTUREACCESS_STREAMING, w, h, SDL_ScaleModeNearest);
        s_tex_w = w;
        s_tex_h = h;
        nx_host_log("video: game frame %dx%d", w, h);
        if (s_tex == NULL) {
            return;
        }
    }
    SDL_UpdateTexture(s_tex, NULL, s_rgba[buffer], w * (int)sizeof(s_rgba[0][0]));

    SDL_GetRendererOutputSize(s_ren, &ow, &oh);
    if (ow != s_out_w || oh != s_out_h) {
        s_out_w = ow;
        s_out_h = oh;
        nx_host_log("video: output %dx%d, scale %.3f, filter %s", ow, oh,
                    fminf((float)ow / (float)w, (float)oh / (float)h), filter_name(s_filter));
    }
    scale = fminf((float)ow / (float)w, (float)oh / (float)h);
    dw = (int)lroundf((float)w * scale);
    dh = (int)lroundf((float)h * scale);
    dst = (SDL_Rect){(ow - dw) / 2, (oh - dh) / 2, dw, dh};

    if (s_filter == NX_FILTER_SHARP && scale != floorf(scale)) {
        int k = (int)ceilf(scale);
        if (s_sharp == NULL || s_sharp_w != w * k || s_sharp_h != h * k) {
            if (s_sharp != NULL) {
                SDL_DestroyTexture(s_sharp);
            }
            s_sharp_w = w * k;
            s_sharp_h = h * k;
            s_sharp = make_texture(SDL_TEXTUREACCESS_TARGET, s_sharp_w, s_sharp_h, SDL_ScaleModeLinear);
        }
        if (s_sharp != NULL) {
            SDL_SetRenderTarget(s_ren, s_sharp);
            SDL_RenderCopy(s_ren, s_tex, NULL, NULL);
        }
    }
    SDL_SetRenderTarget(s_ren, NULL);
    SDL_SetRenderDrawColor(s_ren, 0, 0, 0, 255);
    SDL_RenderClear(s_ren);
    if (s_filter == NX_FILTER_SHARP && scale != floorf(scale) && s_sharp != NULL) {
        SDL_RenderCopy(s_ren, s_sharp, NULL, &dst);
    } else {
        SDL_RenderCopy(s_ren, s_tex, NULL, &dst);
    }
    draw_speed(s_ren, speed, oh >= 1080 ? 5 : 3);
    draw_qr(s_ren, oh >= 1080 ? 8 : 6, dst);
    SDL_RenderPresent(s_ren);
}

static void render_main(void *arg) {
    (void)arg;
    s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE);
    if (s_ren == NULL) {
        nx_host_log("boot: renderer failed: %s", SDL_GetError());
    } else {
        SDL_RendererInfo ri;
        SDL_GetRendererInfo(s_ren, &ri);
        nx_host_log("video: renderer %s on core %d, vsync off, filter %s", ri.name, RENDER_CORE,
                    filter_name(s_filter));
    }
    mutexLock(&s_render.lock);
    s_render.ready = true;
    condvarWakeAll(&s_render.done);
    for (;;) {
        while (!s_render.quit && !s_render.pending && s_render.win_w == 0) {
            condvarWait(&s_render.wake, &s_render.lock);
        }
        if (s_render.quit || s_ren == NULL) {
            break;
        }
        if (s_render.win_w != 0) {
            const int w = s_render.win_w, h = s_render.win_h;
            s_render.win_w = s_render.win_h = 0;
            mutexUnlock(&s_render.lock);
            SDL_SetWindowSize(s_win, w, h);
            mutexLock(&s_render.lock);
            continue;
        }
        const int speed = s_render.speed;
        const int buffer = s_render.buffer, w = s_render.w, h = s_render.h;
        const uint64_t start = s_render.start_ns;
        s_render.pending = false;
        s_render.busy = true;
        while (atomic_load(&s_rows[buffer]) < h) {
            condvarWait(&s_render.rows, &s_render.lock);
        }
        mutexUnlock(&s_render.lock);
        const uint64_t t = now_ns();
        draw_frame(buffer, w, h, speed);
        const uint64_t end = now_ns();
        mutexLock(&s_render.lock);
        s_render.busy = false;
        s_render.render_ns = end - t;
        s_render.shown_ns = end - start;
        condvarWakeAll(&s_render.done);
    }
    mutexUnlock(&s_render.lock);
    if (s_sharp != NULL) SDL_DestroyTexture(s_sharp);
    if (s_tex != NULL) SDL_DestroyTexture(s_tex);
    if (s_ren != NULL) SDL_DestroyRenderer(s_ren);
    s_sharp = s_tex = NULL;
    s_ren = NULL;
}

/* Starts the render thread and waits for its renderer. */
static bool start_render(void) {
    mutexInit(&s_render.lock);
    condvarInit(&s_render.wake);
    condvarInit(&s_render.done);
    condvarInit(&s_render.rows);
    Result rc = threadCreate(&s_render.thread, render_main, NULL, NULL, RENDER_STACK, RENDER_PRIORITY, RENDER_CORE);
    if (R_SUCCEEDED(rc)) {
        rc = threadStart(&s_render.thread);
        if (R_FAILED(rc)) {
            threadClose(&s_render.thread);
        }
    }
    if (R_FAILED(rc)) {
        nx_host_log("boot: render thread failed rc=0x%x", (unsigned)rc);
        return false;
    }
    mutexLock(&s_render.lock);
    while (!s_render.ready) {
        condvarWait(&s_render.done, &s_render.lock);
    }
    mutexUnlock(&s_render.lock);
    s_render.started = true;
    return s_ren != NULL;
}

static void stop_render(void) {
    if (!s_render.started) {
        return;
    }
    mutexLock(&s_render.lock);
    s_render.quit = true;
    condvarWakeAll(&s_render.wake);
    mutexUnlock(&s_render.lock);
    Result wait = threadWaitForExit(&s_render.thread);
    Result close = threadClose(&s_render.thread);
    nx_host_log("exit: render thread joined (rc=0x%x) and closed (rc=0x%x)", (unsigned)wait, (unsigned)close);
    s_render.started = false;
}

/* Hands the picture in s_rgba[buffer] to the render thread, once the one
 * before is presented; the next picture is converted into the other buffer.
 * Returns the last presented picture's render time and, in shown_ns, its
 * frame start to the end of its present. */
static uint64_t hand_over(int buffer, int w, int h, uint64_t *shown_ns) {
    uint64_t render_ns;

    mutexLock(&s_render.lock);
    while (s_render.pending || s_render.busy) {
        condvarWait(&s_render.done, &s_render.lock);
    }
    render_ns = s_render.render_ns;
    *shown_ns = s_render.shown_ns;
    s_render.speed = s_game_speed;
    s_render.buffer = buffer;
    s_render.w = w;
    s_render.h = h;
    s_render.start_ns = s_boundary_ns;
    s_render.pending = true;
    condvarWakeOne(&s_render.wake);
    mutexUnlock(&s_render.lock);
    s_fill = buffer ^ 1;
    return render_ns;
}

static void follow_operation_mode(void) {
    AppletOperationMode m = appletGetOperationMode();
    int w, h;

    if (m == s_mode && s_win != NULL) {
        return;
    }
    s_mode = m;
    panel_size(m, &w, &h);
    if (s_render.started) {
        mutexLock(&s_render.lock);
        s_render.win_w = w;
        s_render.win_h = h;
        condvarWakeOne(&s_render.wake);
        mutexUnlock(&s_render.lock);
    }
    nx_host_log("video: operation mode %s, window %dx%d", mode_name(m), w, h);
}

static uint16_t gba_keys(u64 b, HidAnalogStickState st) {
    uint16_t k = 0;

    if (b & HidNpadButton_A) k |= NX_KEY_A;
    if (b & HidNpadButton_B) k |= NX_KEY_B;
    if (b & HidNpadButton_Minus) k |= NX_KEY_SELECT;
    if (b & HidNpadButton_Plus) k |= NX_KEY_START;
    if ((b & HidNpadButton_Right) || st.x > STICK_DEADZONE) k |= NX_KEY_RIGHT;
    if ((b & HidNpadButton_Left) || st.x < -STICK_DEADZONE) k |= NX_KEY_LEFT;
    if ((b & HidNpadButton_Up) || st.y > STICK_DEADZONE) k |= NX_KEY_UP;
    if ((b & HidNpadButton_Down) || st.y < -STICK_DEADZONE) k |= NX_KEY_DOWN;
    if (b & HidNpadButton_R) k |= NX_KEY_R;
    if (b & HidNpadButton_L) k |= NX_KEY_L;
    if (b & HidNpadButton_X) k |= NX_KEY_X;
    if (b & HidNpadButton_Y) k |= NX_KEY_Y;
    if (b & HidNpadButton_ZL) k |= NX_KEY_ZL;
    if (b & HidNpadButton_ZR) k |= NX_KEY_ZR;
    return k;
}

/* Applet messages (SDL_PumpEvents runs appletMainLoop), dock state, pad. */
static void pump(void) {
    SDL_Event ev;
    u64 b;
    bool ff;

    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT && !s_quit) {
            s_quit = true;
            nx_host_log("applet: exit requested at frame %llu", (unsigned long long)s_frame);
        }
    }
    follow_operation_mode();
    padUpdate(&s_pad);
    b = padGetButtons(&s_pad);
    ff = s_game_speed ? s_game_speed > 1 : (b & HidNpadButton_ZR) != 0;
    if (!s_game_speed && ff != s_input.fast_forward) {
        if (ff && s_ff_mult == 0) {
            nx_host_log("ff: on (uncapped) at frame %llu", (unsigned long long)s_frame);
        } else if (ff) {
            nx_host_log("ff: on (x%d) at frame %llu", s_ff_mult, (unsigned long long)s_frame);
        } else {
            nx_host_log("ff: off at frame %llu", (unsigned long long)s_frame);
        }
    }
    s_input.buttons = b;
    s_input.fast_forward = ff;
    s_input.keys = gba_keys(b, padGetStickPos(&s_pad, 0));
}

static void pace(int mult, uint64_t now) {
    if (mult == 0) {
        s_deadline_ns = (double)now;
        return;
    }
    s_deadline_ns += NX_HOST_FRAME_NS / mult;
    if ((double)now > s_deadline_ns + 4 * NX_HOST_FRAME_NS) {
        s_resyncs++;
        nx_host_log("pace: %.1f ms behind at frame %llu, resync",
                    ((double)now - s_deadline_ns) / 1e6, (unsigned long long)s_frame);
        s_deadline_ns = (double)now;
    } else if (s_deadline_ns > (double)now) {
        const double wake = s_deadline_ns - (double)s_spin_ns;
        if (wake > (double)now)
            svcSleepThread((s64)(wake - (double)now));
        while ((double)now_ns() < s_deadline_ns) {
        }
    }
}

/* One frame's period at this pacing; 0 when uncapped. */
static uint64_t paced_ns(int mult) {
    return mult == 0 ? 0 : (uint64_t)(NX_HOST_FRAME_NS / mult);
}

void nx_host_set_speed(int speed) {
    s_game_speed = speed;
    s_input.fast_forward = speed > 1;
}

static int multiplier(void) {
    if (s_game_speed)
        return s_uncapped ? 0 : s_game_speed;
    return s_input.fast_forward ? s_ff_mult : (s_uncapped ? 0 : 1);
}

bool nx_host_picture_wanted(void) {
    int mult = multiplier();

    /* nx_host_present's draw test with the time it is called now; the
     * next present comes later, so a wanted picture is always drawn. */
    return mult == 1 || now_ns() - s_last_draw_ns + paced_ns(mult) >= DRAW_MIN_NS;
}

/* frames.csv's fields, each followed by a comma, without printf: the row is
 * written on the game thread every frame. */
static char *put_u64(char *p, uint64_t v) {
    char digits[20];
    int n = 0;

    do {
        digits[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v != 0);
    while (n > 0) {
        *p++ = digits[--n];
    }
    *p++ = ',';
    return p;
}

/* ns as milliseconds with three decimals, rounded to the nearest microsecond. */
static char *put_ms(char *p, int64_t ns) {
    uint64_t us;

    if (ns < 0) {
        *p++ = '-';
        ns = -ns;
    }
    us = ((uint64_t)ns + 500) / 1000;
    p = put_u64(p, us / 1000);
    p[-1] = '.';
    *p++ = (char)('0' + us % 1000 / 100);
    *p++ = (char)('0' + us % 100 / 10);
    *p++ = (char)('0' + us % 10);
    *p++ = ',';
    return p;
}

static void present(int buffer, const uint16_t *gba555, int w, int h);

void nx_host_present(const uint16_t *gba555, int w, int h) {
    present(-1, gba555, w, h);
}

void nx_host_present_picture(int buffer, int w, int h) {
    present(buffer, NULL, w, h);
}

/* A picture in s_rgba[buffer] (converted, or being converted), or gba555 to
 * convert here, or neither. */
static void present(int buffer, const uint16_t *gba555, int w, int h) {
    const bool picture = buffer >= 0 || gba555 != NULL;
    bool ff = s_input.fast_forward;
    int mult = multiplier();
    bool drawn = false;
    uint64_t t, work_end, boundary, render_ns = 0, shown_ns = 0;
    NxAudioStats a;
    char row[512]; /* every field at its widest fits */
    int n;

    t = now_ns();
    if (s_video_ok && picture && w <= PICTURE_MAX_W && h <= PICTURE_MAX_H
        && (mult == 1 || t - s_last_draw_ns + paced_ns(mult) >= DRAW_MIN_NS)) {
        if (gba555 != NULL) {
            buffer = nx_host_picture_begin(h);
            for (int y = 0; y < h; y++) {
                nx_host_convert_row(buffer, y, gba555 + (size_t)y * (size_t)w, w);
            }
        }
        render_ns = hand_over(buffer, w, h, &shown_ns);
        s_last_draw_ns = t;
        drawn = true;
    }
    work_end = now_ns();
    pace(mult, work_end);
    boundary = now_ns();

    a = nx_audio_stats();
    {
        char *p = row;
        p = put_u64(p, s_frame);
        p = put_ms(p, (int64_t)(boundary - s_boundary_ns));
        p = put_ms(p, (int64_t)(work_end - s_boundary_ns));
        p = put_u64(p, ff ? 1 : 0);
        p = put_u64(p, (uint64_t)mult);
        p = put_u64(p, drawn ? 1 : 0);
        p = put_ms(p, (int64_t)(work_end - t));
        p = put_u64(p, a.queued);
        p = put_u64(p, a.underruns);
        p = put_u64(p, a.dropped);
        p = put_u64(p, a.played);
        p = put_u64(p, s_input.keys);
        p = put_ms(p, llround((double)boundary - s_deadline_ns));
        for (int i = 0; i < NX_HOST_STAGES; i++) {
            p = put_ms(p, (int64_t)s_stage_ns[i]);
        }
        p = put_ms(p, (int64_t)render_ns);
        p = put_ms(p, (int64_t)shown_ns);
        p = put_ms(p, (int64_t)s_companion_ns);
        p[-1] = '\n';
        n = (int)(p - row);
    }
    nx_log_write(NX_LOG_FRAMES, row, (size_t)n);

    s_boundary_ns = boundary;
    s_frame++;
    pump();
}

void nx_host_set_companion_ns(uint64_t ns) {
    s_companion_ns = ns;
}

void nx_host_set_stages(const uint64_t ns[NX_HOST_STAGES]) {
    memcpy(s_stage_ns, ns, sizeof(s_stage_ns));
}

int nx_host_queue_audio(const int16_t *stereo, int frames) {
    return nx_audio_queue(stereo, frames);
}

NxInput nx_host_poll_input(void) {
    return s_input;
}

bool nx_host_should_quit(void) {
    return s_quit;
}

void nx_host_set_ff_multiplier(int mult) {
    s_ff_mult = mult < 0 ? 0 : mult;
    nx_host_log("ff: multiplier %d%s", s_ff_mult, s_ff_mult == 0 ? " (uncapped)" : "");
}

void nx_host_set_uncapped(bool uncapped) {
    s_uncapped = uncapped;
    nx_host_log("pace: %s", uncapped ? "uncapped" : "59.7275 Hz");
}

void nx_host_set_pace_spin(uint64_t ns) {
    s_spin_ns = ns;
    nx_host_log("pace: the last %.3f ms of each wait spin", (double)ns / 1e6);
}

void nx_host_set_filter(NxFilter filter) {
    if (filter != s_filter) {
        s_filter = filter;
        nx_host_log("video: filter %s", filter_name(filter));
    }
}

bool nx_host_init(const char *app_name) {
    int w, h;
    u64 heap = 0;

    nx_log_init();
    svcGetInfo(&heap, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    nx_host_log("boot: %s, applet type %d, %s, loader '%s', memory %llu MiB",
                app_name, (int)appletGetAppletType(), mode_name(appletGetOperationMode()),
                envHasNextLoad() || envGetLoaderInfoSize() > 0 ? envGetLoaderInfo() : "none",
                (unsigned long long)(heap >> 20));
    nx_crash_init();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&s_pad);

    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "0");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        nx_host_log("boot: SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    s_mode = appletGetOperationMode();
    panel_size(s_mode, &w, &h);
    s_win = SDL_CreateWindow(app_name, 0, 0, w, h, 0);
    if (s_win == NULL) {
        nx_host_log("boot: window failed: %s", SDL_GetError());
        return false;
    }
    nx_host_log("video: %s, window %dx%d", mode_name(s_mode), w, h);
    if (!start_render()) {
        return false;
    }
    build_lut();
    s_video_ok = true;
    if (nx_audio_init() != 0) {
        return false;
    }
    {
        static const char header[] =
            "frame,dt_ms,work_ms,ff,ff_mult,drawn,draw_ms,audio_queued,underruns,audio_dropped,audio_played,keys,"
            "late_ms,game_ms,lines_ms,ppu_ms,vblank_ms,m4a_ms,mix_ms,workers_ms,render_ms,shown_ms,companion_ms\n";
        nx_log_write(NX_LOG_FRAMES, header, sizeof(header) - 1);
    }
    s_boundary_ns = s_first_boundary_ns = now_ns();
    s_deadline_ns = (double)s_boundary_ns;
    pump();
    return true;
}

void nx_host_shutdown(void) {
    uint64_t t0 = now_ns();
    double secs = (double)(s_boundary_ns - s_first_boundary_ns) / 1e9;
    NxAudioStats a = nx_audio_stats();

    nx_host_log("exit: begin at frame %llu; %.3f s, mean %.3f fps, %llu resync(s); audio "
                "%u underrun(s), %llu frame(s) dropped, %llu played (%.1f Hz)",
                (unsigned long long)s_frame, secs, secs > 0 ? (double)s_frame / secs : 0.0,
                (unsigned long long)s_resyncs, a.underruns, (unsigned long long)a.dropped,
                (unsigned long long)a.played, secs > 0 ? (double)a.played / secs : 0.0);
    nx_heap_probe("before cleanup");
    nx_audio_shutdown();
    stop_render();
    if (s_win != NULL) SDL_DestroyWindow(s_win);
    SDL_Quit();
    nx_host_log("exit: SDL video closed");
    nx_log_shutdown();
    nx_heap_probe("final");
    nx_host_log("exit: done in %.1f ms, returning to the loader", (double)(now_ns() - t0) / 1e6);
}
