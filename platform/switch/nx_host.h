/* The Switch host boundary: everything the game calls on the Switch.
 *
 * One thread (the game's) calls every function here, except nx_host_log,
 * which any thread may call. nx_host_present is the frame boundary, the
 * VBlankIntrWait of the port: it draws, waits for the next frame deadline,
 * writes the frame log row and pumps the applet and the pad.
 */
#ifndef NX_HOST_H
#define NX_HOST_H

#include <stdbool.h>
#include <stdint.h>

/* GBA frame rate: 16777216 Hz / 280896 cycles per frame = 59.7275 Hz. */
#define NX_HOST_FRAME_NS 16742706.29861111
/* Audio stream rate. 48 kHz is what audren mixes at, so SDL does not resample. */
#define NX_HOST_AUDIO_RATE 48000

/* GBA keypad bits, REG_KEYINPUT order, 1 = held (REG_KEYINPUT is 0 = held). */
enum {
    NX_KEY_A      = 1u << 0,
    NX_KEY_B      = 1u << 1,
    NX_KEY_SELECT = 1u << 2,
    NX_KEY_START  = 1u << 3,
    NX_KEY_RIGHT  = 1u << 4,
    NX_KEY_LEFT   = 1u << 5,
    NX_KEY_UP     = 1u << 6,
    NX_KEY_DOWN   = 1u << 7,
    NX_KEY_R      = 1u << 8,
    NX_KEY_L      = 1u << 9,
    NX_KEY_X      = 1u << 10,
    NX_KEY_Y      = 1u << 11,
    NX_KEY_ZL     = 1u << 12,
    NX_KEY_ZR     = 1u << 13,
};

typedef struct {
    uint16_t keys;     /* NX_KEY_* */
    bool fast_forward; /* ZR held: the host is pacing at the FF multiplier */
    uint64_t buttons;  /* raw HidNpadButton bits, for host-level hotkeys */
} NxInput;

typedef enum {
    NX_FILTER_NEAREST, /* nearest neighbour at the fractional scale */
    NX_FILTER_SHARP,   /* nearest up to the next integer scale, then bilinear down */
} NxFilter;

/* Opens the run's log folder (sdmc:/switch/esmeralda-nx/logs/<YYYYMMDD-HHMMSS>/),
 * routes stdout/stderr into it, installs the crash handler, then opens the
 * window, the audio stream and the pad. Returns false when video or audio
 * could not start; the reason is in boot.log. */
bool nx_host_init(const char *app_name);

/* Closes audio and video, joins and threadCloses every host thread, and
 * logs the final heap check. Call once, before main returns. */
void nx_host_shutdown(void);

/* True once HOME / the applet asked the program to exit. */
bool nx_host_should_quit(void);

/* Frame boundary. `gba555` is the GBA colour layout (red bits 0-4, green
 * 5-9, blue 10-14, bit 15 ignored), w x h pixels, rows packed, or NULL when
 * the frame has no new picture. While fast-forwarding, frames are drawn at
 * most once per 60 Hz display refresh. */
void nx_host_present(const uint16_t *gba555, int w, int h);

/* The frame's own stage times, logged in frames.csv after late_ms by the
 * next nx_host_present (0 when never set). The game's: game code, lines,
 * PPU, V-Blank, m4a's SoundMain (inside V-Blank), sound mix, and the line
 * workers' CPU time (on their own threads, not in work_ms). */
#define NX_HOST_STAGES 7
void nx_host_set_stages(const uint64_t ns[NX_HOST_STAGES]);
/* Nanoseconds the companion app's sampling took in this frame (frames.csv's companion_ms). */
void nx_host_set_companion_ns(uint64_t ns);

/* The next picture, h rows: returns its buffer, for nx_host_convert_row
 * (row y, w dots of gba555, converted for the texture; any thread may
 * convert distinct rows at once) and nx_host_present_picture, which hands
 * it to the render thread: that one waits for the last row before drawing
 * it, so the rows may still be being converted. Call begin and present on
 * the game thread, a begin after the previous picture's present. */
int nx_host_picture_begin(int h);
void nx_host_convert_row(int buffer, int y, const uint16_t *gba555, int w);
void nx_host_present_picture(int buffer, int w, int h);

/* Whether the next nx_host_present will draw its picture: always at 1x;
 * while fast-forwarding, only when a display refresh has gone by. A caller
 * that skips rendering the frames this refuses passes NULL for them. */
bool nx_host_picture_wanted(void);

/* Interleaved stereo s16 at NX_HOST_AUDIO_RATE. Returns the frames accepted;
 * the rest are dropped (counted) when the queue is full, e.g. under FF. */
int nx_host_queue_audio(const int16_t *stereo, int frames);

/* The pad as it was read at the last frame boundary. */
NxInput nx_host_poll_input(void);

/* Game mode: physical buttons go to the game's remapper. */
void nx_host_set_speed(int speed);
/* Skeleton only: frame pacing while ZR is held: mult x 59.7275 Hz; 0 = uncapped. Default 3. */
void nx_host_set_ff_multiplier(int mult);
/* Benchmark pacing: true = uncapped (PERF runs), false = 59.7275 Hz. */
void nx_host_set_uncapped(bool uncapped);
void nx_host_set_filter(NxFilter filter);
/* The pacing wait sleeps to ns before the deadline, then spins on the system
 * tick to it; 0 sleeps the whole wait. Default 1.5 ms. */
void nx_host_set_pace_spin(uint64_t ns);

/* One line to boot.log and svcOutputDebugString (live in Ryujinx's log). */
void nx_host_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Folder of this run, "sdmc:/switch/esmeralda-nx/logs/<id>". */
const char *nx_host_run_dir(void);

#endif /* NX_HOST_H */
