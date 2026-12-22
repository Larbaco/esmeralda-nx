/*
 * main.c: power-on for the native build.
 *
 * Checks the owner's ROM (CLAUDE.md rule 1: the game runs only beside the
 * USA ROM whose SHA-1 pret's build matches), copies the binary assets a
 * from-ROM build leaves out from it (rom_assets.c; otherwise the game's code
 * and data all come from pret), starts the
 * hardware modules, and enters pret's AgbMain, which never returns. The
 * frames run inside the game's VBlankIntrWait (bios_control.c, frame.c);
 * after each one, host_frame here captures screenshots, applies scripted
 * key presses, stores the save and decides when the run ends.
 */
#include <dirent.h>
#include <errno.h>
#include <setjmp.h>
#include <signal.h>
#include <unistd.h>
#if defined(__linux__)
#include <execinfo.h>
#endif
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bios.h"
#include "companion.h"
#include "dma.h"
#include "field_view_host.h"
#include "flash.h"
#include "frame.h"
#include "gba_memmap.h"
#include "host_file.h"
#include "input.h"
#include "interrupt.h"
#include "png.h"
#include "ppu.h"
#include "replay.h"
#include "rom_assets.h"
#include "rtc.h"
#include "settings.h"
#include "sha1.h"
#include "timer.h"
#include "trace.h"
#include "transfer_bounds.h"
#include "video.h"
#if defined(__SWITCH__)
#include "switch/nx_game.h"
#include "switch/nx_profile.h"
#define ROM_DIR NX_GAME_DIR
#define DEFAULT_REPLAY_OUT nx_game_replay_dir()
#define SETTINGS_PATH NX_GAME_DIR "/settings.txt"
#else
#define ROM_DIR "."
#define DEFAULT_REPLAY_OUT "replay-out"
#endif
#define SETTINGS_NAME "settings.txt"

/* pret's rom.sha1: Pokemon - Emerald Version (USA), BPEE revision 0. */
static const char kRomSha1[] = "f3ae088181bf583e55daf962a92bb46f4f1d07b7";
#define ROM_SIZE (16u * 1024u * 1024u)

/* pret src/main.c */
extern void AgbMain(void);
extern void (*gIntrTable[])(void);
#define INTR_COUNT 14

#define MAX_SHOTS 8192
#define MAX_PRESSES 4096
#define DEFAULT_HOLD 6

struct shot {
    uint32_t frame;
    const char *path;
};

/* A raw dump of the display memories, for comparisons with mGBA:
 * palette RAM, VRAM, OAM and the I/O registers, in that order. */
struct dump {
    uint32_t frame;
    const char *path;
};

struct press {
    uint32_t frame;
    uint32_t hold;
    uint16_t keys;
};

static struct {
    const char *rom_path;
    const char *save_path;
    bool save_given; /* --save on the command line */
    const char *settings_path;
    bool settings_given; /* --settings on the command line */
    bool rtc_fixed;
    int64_t rtc_fixed_epoch;
    const char *screenshot_path;
    const char *audio_dump_path;
    const char *replay_path;
    const char *replay_out;
    const char *trace_path;
    bool mute;
    uint32_t frames;
    bool headless;
    bool uncapped;
    bool narrow;
    int filter; /* --filter's PORT_FILTER_*, or -1 */
    bool wide_debug;
    bool wide_check;
    struct companion_options companion; /* --companion-port, --companion-log, --companion-hold, --companion-cap */
    struct shot shots[MAX_SHOTS];
    unsigned shot_count;
    struct dump dumps[MAX_SHOTS];
    unsigned dump_count;
    struct press presses[MAX_PRESSES];
    unsigned press_count;
} options;

static void watchdog_kick(void);

static jmp_buf exit_target;
static jmp_buf reset_target;
static int exit_status;

static void usage(FILE *out)
{
    (void)fprintf(out,
                  "usage: esmeralda [options]\n"
                  "  --rom PATH          the owner's Pokemon Emerald (USA) ROM, checked by SHA-1\n"
                  "                      (default: $ESMERALDA_ROM, else any *.gba in " ROM_DIR " that matches)\n"
                  "  --save PATH         the 128 KiB flash save, raw GBA layout as mGBA writes it\n"
                  "                      (default: $ESMERALDA_SAVE, else emerald.sav beside the executable;\n"
                  "                      on the Switch, the ROM's name with .sav, or an existing emerald.sav)\n"
                  "  --settings PATH     the port's settings file, key=value lines (default: settings.txt\n"
                  "                      beside the executable, on the Switch in its folder; a replay\n"
                  "                      starts from none in its output directory, and --headless\n"
                  "                      without --settings keeps the defaults)\n"
                  "  --rtc-fixed SECS    the cartridge clock starts at SECS (Unix time, UTC) and runs with\n"
                  "                      emulated time, not the host clock (deterministic runs)\n"
                  "  --frames N          stop after N frames\n"
                  "  --screenshot PATH   write the last frame as PNG when the run stops\n"
                  "  --shot N:PATH       write frame N as PNG (repeatable)\n"
                  "  --dump N:PATH       after frame N, write palette RAM, VRAM, OAM and I/O raw (repeatable)\n"
                  "  --press KEYS@N[:H]  hold KEYS (e.g. START, A+B) from frame N for H frames (default %d)\n"
                  "  --audio-dump PATH   record the sound as a 65536 Hz stereo WAV\n"
                  "  --replay PATH       play an input replay from a clean start (platform/replay.h), or\n"
                  "                      from a copy of the --save given; exit status 0 when it passes,\n"
                  "                      3 when it fails\n"
                  "  --replay-out DIR    the replay's log, screenshots and save (default: replay-out; on the\n"
                  "                      Switch, replay/ in the run's log folder)\n"
                  "  --replay-facts      list the game facts a replay can wait on\n"
                  "  --trace PATH        a line per frame in which the screen, map, position or width changed\n"
                  "  --mute              no sound output\n"
                  "  --headless          no window, no pacing, no sound output; the PPU draws only the\n"
                  "                      frames a screenshot reads\n"
                  "  --uncapped          no frame pacing in a window\n"
                  "  --narrow            240x160 frames, as the GBA (default: the settings file's screen,\n"
                  "                      284x160 unless it says gba: the field widescreen and the other\n"
                  "                      screens pillarboxed); this run only, the file is unchanged\n"
                  "  --filter MODE       the Switch's scaling, sharp or nearest (default: the settings\n"
                  "                      file's, sharp); this run only\n"
                  "  --wide-debug        undrawn cells of the field's wide margins show magenta\n"
                  "  --wide-check        the field redraws its whole wide view every frame (the\n"
                  "                      reference for tools/check-margins.py)\n"
                  "  --companion-port N  serve the companion app (docs/COMPANION.md) on port N (0: any free\n"
                  "                      port) whatever the COMPANION setting says; this run only\n"
                  "  --companion-log PATH\n"
                  "                      host: sample the companion snapshot all the time and append each\n"
                  "                      published one to PATH as a line (tests/companion)\n"
                  "  --companion-hold S  host: keep serving the companion app S more seconds when the run ends\n"
                  "  --companion-theme T the theme in the QR code's address: auto (default), day, night or sun\n"
                  "  --companion-cap N   host: cut the companion snapshot at N bytes (the truncation path of\n"
                  "                      docs/COMPANION.md, The snapshot; for tests)\n"
                  "  --companion-pace-us N\n"
                  "                      host, tests: sleep N microseconds a frame while a battle menu waits\n"
                  "                      for the phone (a headless game would spin through its menus)\n"
                  "  --companion-stall-ms N\n"
                  "                      host, tests: the game thread sleeps N ms once before it first reads a\n"
                  "                      phone command (a HOME or a sleep in miniature: the command is late)\n"
                  "  ESM_KEYLOG=PATH     host, tests: write \"frame keys phone-keys\" for every frame the game's\n"
                  "                      keys changed, the phone's included (docs/COMPANION.md, Log lines)\n",
                  DEFAULT_HOLD);
}

static bool parse_u32(const char *text, uint32_t *out)
{
    char *end;
    unsigned long value;

    errno = 0;
    value = strtoul(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value > UINT32_MAX)
        return false;
    *out = (uint32_t)value;
    return true;
}

static bool parse_shot(char *text)
{
    char *colon = strchr(text, ':');

    if (colon == NULL || options.shot_count == MAX_SHOTS)
        return false;
    *colon = '\0';
    if (!parse_u32(text, &options.shots[options.shot_count].frame))
        return false;
    options.shots[options.shot_count].path = colon + 1;
    options.shot_count++;
    return true;
}

static bool parse_dump(char *text)
{
    char *colon = strchr(text, ':');

    if (colon == NULL || options.dump_count == MAX_SHOTS)
        return false;
    *colon = '\0';
    if (!parse_u32(text, &options.dumps[options.dump_count].frame))
        return false;
    options.dumps[options.dump_count].path = colon + 1;
    options.dump_count++;
    return true;
}

static int write_dump(const char *path)
{
    FILE *f = fopen(path, "wb");
    int ok = f != NULL && fwrite(gPlatformPltt, 1, GBA_PALETTE_RAM_SIZE, f) == GBA_PALETTE_RAM_SIZE
          && fwrite(gPlatformVram, 1, GBA_VRAM_SIZE, f) == GBA_VRAM_SIZE
          && fwrite(gPlatformOam, 1, GBA_OAM_SIZE, f) == GBA_OAM_SIZE
          && fwrite(gPlatformIo, 1, GBA_IO_SIZE, f) == GBA_IO_SIZE;

    if (f != NULL && fclose(f) != 0)
        ok = 0;
    if (!ok)
        (void)fprintf(stderr, "esmeralda: could not write the dump %s\n", path);
    return ok ? 0 : -1;
}

static bool parse_press(char *text)
{
    struct press press = {.hold = DEFAULT_HOLD};
    char *at = strchr(text, '@'), *colon, *name;

    if (at == NULL || options.press_count == MAX_PRESSES)
        return false;
    *at = '\0';
    colon = strchr(at + 1, ':');
    if (colon != NULL) {
        *colon = '\0';
        if (!parse_u32(colon + 1, &press.hold))
            return false;
    }
    if (!parse_u32(at + 1, &press.frame))
        return false;
    for (name = strtok(text, "+"); name != NULL; name = strtok(NULL, "+")) {
        uint16_t key = input_key_from_name(name);
        if (key == 0)
            return false;
        press.keys |= key;
    }
    options.presses[options.press_count++] = press;
    return true;
}

static int parse_options(int argc, char **argv)
{
    static char settings_path[HOST_FILE_PATH_SIZE];

    options.rom_path = getenv("ESMERALDA_ROM");
    options.filter = -1;
#if defined(__SWITCH__)
    options.save_path = NX_GAME_SAVE;
    options.settings_path = SETTINGS_PATH;
#else
    options.save_path = flash_default_path(argv[0]);
    host_file_beside_executable(settings_path, argv[0], SETTINGS_NAME);
    options.settings_path = settings_path;
#endif
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        char *value = i + 1 < argc ? argv[i + 1] : NULL;
        bool ok = true;

        if (strcmp(arg, "--headless") == 0) {
            options.headless = true;
            continue;
        }
        if (strcmp(arg, "--mute") == 0) {
            options.mute = true;
            continue;
        }
        if (strcmp(arg, "--uncapped") == 0) {
            options.uncapped = true;
            continue;
        }
        if (strcmp(arg, "--narrow") == 0) {
            options.narrow = true;
            continue;
        }
        if (strcmp(arg, "--wide-debug") == 0) {
            options.wide_debug = true;
            continue;
        }
        if (strcmp(arg, "--wide-check") == 0) {
            options.wide_check = true;
            continue;
        }
        if (strcmp(arg, "--help") == 0) {
            usage(stdout);
            exit(0);
        }
        if (strcmp(arg, "--replay-facts") == 0) {
            replay_print_facts();
            exit(0);
        }
        if (value == NULL) {
            usage(stderr);
            return -1;
        }
        i++;
        if (strcmp(arg, "--rom") == 0)
            options.rom_path = value;
        else if (strcmp(arg, "--save") == 0) {
            options.save_path = value;
            options.save_given = true;
        } else if (strcmp(arg, "--settings") == 0) {
            options.settings_path = value;
            options.settings_given = true;
        } else if (strcmp(arg, "--filter") == 0) {
            options.filter = settings_value_named(PORT_SETTING_FILTER, value);
            ok = options.filter >= 0;
        }
        else if (strcmp(arg, "--screenshot") == 0)
            options.screenshot_path = value;
        else if (strcmp(arg, "--audio-dump") == 0)
            options.audio_dump_path = value;
        else if (strcmp(arg, "--rtc-fixed") == 0) {
            char *end;
            errno = 0;
            options.rtc_fixed_epoch = strtoll(value, &end, 10);
            options.rtc_fixed = true;
            ok = errno == 0 && end != value && *end == '\0';
        } else if (strcmp(arg, "--replay") == 0)
            options.replay_path = value;
        else if (strcmp(arg, "--replay-out") == 0)
            options.replay_out = value;
        else if (strcmp(arg, "--trace") == 0)
            options.trace_path = value;
        else if (strcmp(arg, "--frames") == 0)
            ok = parse_u32(value, &options.frames);
        else if (strcmp(arg, "--companion-port") == 0) {
            ok = parse_u32(value, &options.companion.port) && options.companion.port < 65536u;
            options.companion.port_given = true;
        } else if (strcmp(arg, "--companion-log") == 0)
            options.companion.log_path = value;
        else if (strcmp(arg, "--companion-hold") == 0)
            ok = parse_u32(value, &options.companion.hold_seconds);
        else if (strcmp(arg, "--companion-theme") == 0)
            options.companion.theme = value;
        else if (strcmp(arg, "--companion-pace-us") == 0)
            ok = parse_u32(value, &options.companion.pace_us);
        else if (strcmp(arg, "--companion-stall-ms") == 0)
            ok = parse_u32(value, &options.companion.stall_ms);
        else if (strcmp(arg, "--companion-cap") == 0)
            ok = parse_u32(value, &options.companion.json_cap) && options.companion.json_cap >= 512u;
        else if (strcmp(arg, "--shot") == 0)
            ok = parse_shot(value);
        else if (strcmp(arg, "--dump") == 0)
            ok = parse_dump(value);
        else if (strcmp(arg, "--press") == 0)
            ok = parse_press(value);
        else
            ok = false;
        if (!ok) {
            (void)fprintf(stderr, "esmeralda: bad option %s %s\n", arg, value);
            usage(stderr);
            return -1;
        }
    }
    return 0;
}

/* The accepted ROM's bytes, from the gate until load_rom_assets. */
static unsigned char *rom_image;

/* The ROM gate: the file must be the USA ROM pret's build reproduces.
 * `report` says why a file is refused; the folder search stays quiet. */
static int check_rom(const char *path, bool report)
{
    char hex[41];
    uint8_t digest[20];
    size_t size;
    unsigned char *rom;
    FILE *f = fopen(path, "rb");

    if (f == NULL) {
        if (report)
            (void)fprintf(stderr, "esmeralda: cannot open the ROM %s (%s)\n", path, strerror(errno));
        return -1;
    }
    if ((rom = malloc(ROM_SIZE + 1)) == NULL) {
        (void)fclose(f);
        (void)fprintf(stderr, "esmeralda: no memory to read the ROM\n");
        return -1;
    }
    size = fread(rom, 1, ROM_SIZE + 1, f);
    (void)fclose(f);
    if (size != ROM_SIZE) {
        if (report)
            (void)fprintf(stderr, "esmeralda: %s is not Pokemon Emerald (USA): %zu bytes\n", path, size);
        free(rom);
        return -1;
    }
    sha1(rom, size, digest);
    for (int i = 0; i < 20; i++)
        (void)snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    if (strcmp(hex, kRomSha1) != 0) {
        if (report)
            (void)fprintf(stderr, "esmeralda: %s is not Pokemon Emerald (USA): sha1 %s, expected %s\n", path, hex,
                          kRomSha1);
        free(rom);
        return -1;
    }
    free(rom_image);
    rom_image = rom;
    return 0;
}

static double ms_since(const struct timespec *start)
{
    struct timespec now;

    (void)clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)(now.tv_sec - start->tv_sec) * 1e3 + (double)(now.tv_nsec - start->tv_nsec) / 1e6;
}

/* Copies the from-ROM build's assets out of the checked ROM, then lets the
 * image go (docs/DISTRIBUTION.md, D1). */
static int load_rom_assets(const struct timespec *gate_started)
{
    double gate_ms = ms_since(gate_started);
    struct timespec started;
    size_t bytes;
    int count;

    (void)clock_gettime(CLOCK_MONOTONIC, &started);
    count = rom_assets_fill(rom_image, ROM_SIZE, &bytes);
    free(rom_image);
    rom_image = NULL;
    if (count < 0) {
        (void)fprintf(stderr, "esmeralda: invalid ROM asset range or song relocation\n");
        return -1;
    }
    (void)fprintf(stderr, "esmeralda: ROM checked in %.1f ms; %d assets (%zu bytes) copied from it in %.1f ms\n",
                  gate_ms, count, bytes, ms_since(&started));
    return 0;
}

static bool has_gba_suffix(const char *name)
{
    size_t n = strlen(name);

    return n > 4 && name[n - 4] == '.' && (name[n - 3] | 0x20) == 'g' && (name[n - 2] | 0x20) == 'b'
        && (name[n - 1] | 0x20) == 'a';
}

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

/* With no --rom and no $ESMERALDA_ROM: any *.gba in ROM_DIR whose SHA-1 is
 * the USA ROM's, whatever its name. The names are tried in sorted order so
 * the choice does not depend on the directory's order. */
static const char *find_rom(void)
{
    static char found[1024];
    char *names[64];
    unsigned count = 0;
    const char *result = NULL;
    DIR *dir = opendir(ROM_DIR);
    struct dirent *entry;

    if (dir == NULL) {
        (void)fprintf(stderr, "esmeralda: cannot open %s (%s)\n", ROM_DIR, strerror(errno));
        return NULL;
    }
    while ((entry = readdir(dir)) != NULL && count < sizeof names / sizeof names[0]) {
        if (has_gba_suffix(entry->d_name) && (names[count] = strdup(entry->d_name)) != NULL)
            count++;
    }
    (void)closedir(dir);
    qsort(names, count, sizeof names[0], compare_names);
    for (unsigned i = 0; i < count; i++) {
        if (result == NULL) {
            (void)snprintf(found, sizeof found, "%s/%s", ROM_DIR, names[i]);
            if (check_rom(found, false) == 0)
                result = found;
            else
                (void)fprintf(stderr, "esmeralda: %s is not Pokemon Emerald (USA)\n", found);
        }
        free(names[i]);
    }
    if (result == NULL)
        (void)fprintf(stderr, "esmeralda: no Pokemon Emerald (USA) ROM among the %u .gba file(s) in %s\n", count,
                      ROM_DIR);
    else
        (void)fprintf(stderr, "esmeralda: ROM %s\n", result);
    return result;
}

/* A replay runs from a clean start: no save, and a clock that starts at a
 * fixed time and advances with the frames, so the run does not depend on
 * the host's clock or time zone. */
#define REPLAY_EPOCH INT64_C(1767268800) /* 2026-01-01 12:00:00 UTC */
#define REPLAY_SAVE_NAME "replay.sav"

static int64_t replay_clock(void)
{
    return REPLAY_EPOCH + frame_count() / 60;
}

static char replay_save_path[4096];
static char replay_settings_path[4096];

/* A replay given --save starts from a copy of it: the run writes only its
 * output directory. */
static int copy_save(const char *from, const char *to)
{
    static uint8_t image[128 * 1024];
    ptrdiff_t got = -1;
    int fd = host_file_open(from, O_RDONLY);

    if (fd >= 0) {
        got = host_file_read(fd, image, sizeof image);
        (void)host_file_close(fd);
    }
    if (got != (ptrdiff_t)sizeof image || host_file_replace(to, image, sizeof image, NULL) != 0) {
        (void)fprintf(stderr, "esmeralda: cannot copy the save %s to %s\n", from, to);
        return -1;
    }
    return 0;
}

static int start_replay(void)
{
    if (options.replay_out == NULL)
        options.replay_out = DEFAULT_REPLAY_OUT;
    if (replay_open(options.replay_path, options.replay_out) != 0)
        return -1;
    (void)snprintf(replay_save_path, sizeof replay_save_path, "%s/%s", options.replay_out, REPLAY_SAVE_NAME);
    if (remove(replay_save_path) != 0 && errno != ENOENT) {
        (void)fprintf(stderr, "esmeralda: cannot remove %s: %s\n", replay_save_path, strerror(errno));
        return -1;
    }
    if (options.save_given && copy_save(options.save_path, replay_save_path) != 0)
        return -1;
    options.save_path = replay_save_path;
    if (!options.settings_given) {
        (void)snprintf(replay_settings_path, sizeof replay_settings_path, "%s/%s", options.replay_out,
                       SETTINGS_NAME);
        if (remove(replay_settings_path) != 0 && errno != ENOENT) {
            (void)fprintf(stderr, "esmeralda: cannot remove %s: %s\n", replay_settings_path, strerror(errno));
            return -1;
        }
        options.settings_path = replay_settings_path;
    }
    return 0;
}

static uint16_t scripted_keys(uint32_t frame)
{
    uint16_t keys = 0;

    for (unsigned i = 0; i < options.press_count; i++) {
        const struct press *p = &options.presses[i];
        if (frame >= p->frame && frame - p->frame < p->hold)
            keys |= p->keys;
    }
    return keys;
}

/* The pictures something reads: a --shot, the --screenshot at --frames, a
 * replay's screenshot, and every frame of a --trace (its width column is
 * the drawn frame's, ppu_frame_is_wide). Headless runs draw only those; the
 * other frames run without the PPU drawing (frame_skip_next_picture). */
static uint32_t pictures_drawn;

/* The pictures the host hook reads itself: all of picture_wanted's but the
 * trace's, which reads only the frame's width. Their lines are drawn before
 * the hook (frame_sync_next_picture). */
static bool picture_read(uint32_t next)
{
    for (unsigned i = 0; i < options.shot_count; i++) {
        if (options.shots[i].frame == next)
            return true;
    }
    if (options.screenshot_path != NULL && next >= options.frames)
        return true;
    return options.replay_path != NULL && replay_picture_wanted();
}

static bool picture_wanted(uint32_t next)
{
    return options.trace_path != NULL || picture_read(next);
}

static void stop(int status)
{
    exit_status = status;
    longjmp(exit_target, 1);
}

/* After each frame (frame.h). The keys written now are what the game's
 * next ReadKeys sees, so a press listed for frame N is read in frame N+1. */
static bool host_frame(uint32_t frame, const uint16_t *pixels, unsigned width)
{
    uint16_t keys = scripted_keys(frame);

    watchdog_kick();
    if (input_quit_requested())
        stop(0);
    pictures_drawn += pixels != NULL;
    trace_frame(frame);
    companion_frame(frame);
    for (unsigned i = 0; i < options.shot_count; i++) {
        if (options.shots[i].frame == frame
            && png_write_bgr555(options.shots[i].path, pixels, width, FRAME_HEIGHT) != 0)
            stop(1);
    }
    for (unsigned i = 0; i < options.dump_count; i++) {
        if (options.dumps[i].frame == frame && write_dump(options.dumps[i].path) != 0)
            stop(1);
    }
    if (!options.headless) {
        uint16_t held;
        if (!video_present(pixels, width, &held))
            stop(0);
        keys |= held;
        if (!options.uncapped)
            video_pace();
    }
    if (options.replay_path != NULL) {
        uint16_t replay_keys;
        switch (replay_frame(frame, pixels, width, &replay_keys)) {
        case REPLAY_RUNNING:
            keys |= replay_keys;
            break;
        case REPLAY_PASSED:
            stop(0);
            break;
        case REPLAY_FAILED:
            stop(3);
            break;
        }
    }
    input_write_keyinput(keys);
    /* A window's host may skip pictures too (fast-forward); one that is read
     * is drawn. */
    bool wanted = picture_wanted(frame + 1);
    /* A replay may also write a failing frame's picture. */
    frame_sync_next_picture(picture_read(frame + 1) || options.replay_path != NULL);
    if (options.headless || wanted)
        frame_skip_next_picture(!wanted);
    if (flash_flush() != 0)
        stop(1);
    (void)settings_flush();
    if (options.frames != 0 && frame >= options.frames) {
        if (options.screenshot_path != NULL
            && png_write_bgr555(options.screenshot_path, pixels, width, FRAME_HEIGHT) != 0)
            stop(1);
        stop(0);
    }
    return true;
}

/* The frame watchdog. Natively game code takes no emulated time, so a loop
 * that waits on hardware state without reaching VBlankIntrWait never ends.
 * If no frame finishes for WATCHDOG_SECONDS, say so with a backtrace. */
#define WATCHDOG_SECONDS 5u

#if defined(__SWITCH__)
static void watchdog_kick(void)
{
}
#else
static void watchdog_fired(int signal_number)
{
    static const char message[] = "esmeralda: no frame for 5 s: game code is waiting on hardware state that "
                                  "never changes natively (a busy wait). Backtrace:\n";
    (void)signal_number;
    (void)!write(STDERR_FILENO, message, sizeof message - 1);
#if defined(__linux__)
    {
        void *frames[32];
        backtrace_symbols_fd(frames, backtrace(frames, 32), STDERR_FILENO);
    }
#endif
    _exit(4);
}

static void watchdog_kick(void)
{
    (void)alarm(WATCHDOG_SECONDS);
}
#endif

static struct timespec run_started;

/* Host speed, on stderr only: the run log stays the same on every host. */
static void report_replay_speed(void)
{
    struct timespec now;
    (void)clock_gettime(CLOCK_MONOTONIC, &now);
    double seconds = (double)(now.tv_sec - run_started.tv_sec) + (double)(now.tv_nsec - run_started.tv_nsec) / 1e9;
    (void)fprintf(stderr, "replay: %u frames (%u drawn) in %.1f s of wall time (%.0f frames/s)\n", frame_count(),
                  pictures_drawn, seconds, seconds > 0 ? frame_count() / seconds : 0.0);
}

static int64_t host_clock(void)
{
    return (int64_t)time(NULL);
}

/* --rtc-fixed: the epoch plus the emulated time so far (280896 cycles per
 * frame at 16.78 MHz), like mGBA's fake RTC. */
static int64_t fixed_clock(void)
{
    return options.rtc_fixed_epoch + (int64_t)frame_count() * 280896 / 16777216;
}

static int start_machine(void)
{
    char rtc_path[4096];

    if (transfer_bounds_init() != 0 || interrupt_init((interrupt_handler const *)gIntrTable, INTR_COUNT) != 0
        || dma_init(interrupt_raise) != 0 || timer_init(interrupt_raise) != 0 || ppu_init() != 0
        || bios_init(frame_run) != 0) {
        (void)fprintf(stderr, "esmeralda: a hardware module failed to start\n");
        return -1;
    }
    if (flash_init(options.save_path) != 0)
        return -1;
    (void)snprintf(rtc_path, sizeof rtc_path, "%s.rtc", options.save_path);
    int rtc_status = options.replay_path != NULL ? rtc_init_utc(replay_clock, NULL)
                     : options.rtc_fixed         ? rtc_init_utc(fixed_clock, NULL)
                                                 : rtc_init(host_clock, rtc_path);
    if (rtc_status != 0) {
        (void)fprintf(stderr, "esmeralda: the real-time clock failed to start\n");
        return -1;
    }
    if (frame_init(host_frame, !options.headless && !options.mute, options.audio_dump_path) != 0)
        return -1;
    if (options.trace_path != NULL && trace_open(options.trace_path) != 0)
        return -1;
    frame_power_on();
    return 0;
}

/* A start-up failure; on the Switch, also on screen (stderr is a log file). */
static int fail(int status, const char *reason)
{
#if defined(__SWITCH__)
    nx_game_fail(reason);
#else
    (void)reason;
#endif
    return status;
}

int main(int argc, char **argv)
{
#if defined(__SWITCH__)
    /* The window and the run's log folder open first: options come from a
     * file there, and stderr is a log file in it. */
    if (nx_game_start(&argc, &argv) != 0)
        return 1;
#endif
    if (parse_options(argc, argv) != 0)
        return fail(2, "Bad option in args.txt.");
    struct timespec gate_started;
    (void)clock_gettime(CLOCK_MONOTONIC, &gate_started);
    if (options.rom_path == NULL)
        options.rom_path = find_rom();
    else if (check_rom(options.rom_path, true) != 0)
        options.rom_path = NULL;
    if (options.rom_path == NULL)
        return fail(2, "No Pokemon Emerald (USA) ROM (.gba) found.");
    if (load_rom_assets(&gate_started) != 0)
        return fail(2, "The ROM asset table does not match the ROM.");
#if defined(__SWITCH__)
    if (!options.save_given && options.replay_path == NULL
        && (options.save_path = nx_profile_save_path(options.rom_path)) == NULL) {
        video_shutdown(); /* the player cancelled the profile selector */
        return 0;
    }
#endif
    if (options.replay_path != NULL && start_replay() != 0)
        return fail(2, "The replay script failed to load.");
    /* A test run without a player: the defaults, unless it names a file. */
    if (options.headless && options.replay_path == NULL && !options.settings_given)
        options.settings_path = NULL;
    if (settings_load(options.settings_path) != 0)
        return fail(2, "The settings file's path is too long.");
    if (options.narrow)
        settings_override(PORT_SETTING_SCREEN, PORT_SCREEN_GBA);
    if (options.filter >= 0)
        settings_override(PORT_SETTING_FILTER, options.filter);
    ppu_set_widescreen(PlatformSettingGet(PORT_SETTING_SCREEN) == PORT_SCREEN_WIDE);
    video_set_sharp_filter(PlatformSettingGet(PORT_SETTING_FILTER) == PORT_FILTER_SHARP);
    ppu_set_wide_debug(options.wide_debug);
    field_view_set_check(options.wide_check);
    if (!options.headless && video_init(ppu_line_width()) != 0)
        return 1;
    if (start_machine() != 0)
        return fail(1, "A hardware module failed to start.");
    (void)clock_gettime(CLOCK_MONOTONIC, &run_started);
#if !defined(__SWITCH__)
    (void)signal(SIGALRM, watchdog_fired);
#endif
    watchdog_kick();
    companion_init(&options.companion);
    if (setjmp(exit_target) != 0) {
        trace_close();
        (void)flash_flush();
        (void)settings_flush();
#if !defined(__SWITCH__)
        (void)alarm(0); /* the hold is a wait, not a hang */
#endif
        companion_hold();
        companion_shutdown();
        if (options.replay_path != NULL) {
            report_replay_speed();
            replay_close();
        }
        frame_shutdown();
        video_shutdown();
        return exit_status;
    }
    if (setjmp(reset_target) != 0) {
        /* SoftReset: the BIOS cleared the regions; the interrupt controller
         * starts with no requests, as after power-on. */
        (void)interrupt_init((interrupt_handler const *)gIntrTable, INTR_COUNT);
        frame_power_on();
    }
    bios_set_reset_target(&reset_target);
    AgbMain();
    (void)fprintf(stderr, "esmeralda: AgbMain returned\n");
    return 1;
}
