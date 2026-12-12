/*
 * mgba_frames.c: the mGBA oracle. Runs a GBA ROM in libmgba with its HLE
 * BIOS and writes chosen frames as 240x160 8-bit RGB PNGs, with the same
 * options and frame model as the native build's --headless mode:
 *
 *   mgba_frames --rom PATH --frames N [--shot N:PATH]... [--press KEYS@N[:H]]...
 *
 * Frame 1 is the first frame the core runs. A press listed for frame N is held
 * during frames N+1..N+H (the native build writes KEYINPUT after frame N).
 *
 * libmgba must be built with -DCOLOR_16_BIT (tools/oracle/build.sh): the
 * renderer then outputs raw BGR555, blends and fades included, and each
 * channel v expands to (v << 3) | (v >> 2) here.
 */
#include <mgba/core/core.h>
#include <mgba/core/config.h>
#include <mgba/core/log.h>
#include <mgba/gba/core.h>

#include <png.h>

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef COLOR_16_BIT
#error "build libmgba and this tool with -DCOLOR_16_BIT (see build.sh)"
#endif

#define WIDTH 240
#define HEIGHT 160
#define MAX_SHOTS 256
#define MAX_PRESSES 256
#define DEFAULT_HOLD 6

struct shot {
    uint32_t frame;
    const char *path;
};

struct press {
    uint32_t keys, frame, hold;
};

static struct {
    const char *rom;
    uint32_t frames;
    struct shot shots[MAX_SHOTS];
    unsigned shot_count;
    struct press presses[MAX_PRESSES];
    unsigned press_count;
} options;

/* Bit positions in KEYINPUT (GBATEK "GBA Keypad Input"), which is also
 * mCore.setKeys' layout. */
static const struct {
    const char *name;
    unsigned bit;
} kKeys[] = {
    {"A", 0},     {"B", 1},    {"SELECT", 2}, {"START", 3}, {"RIGHT", 4},
    {"LEFT", 5},  {"UP", 6},   {"DOWN", 7},   {"R", 8},     {"L", 9},
};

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
    options.shots[options.shot_count].path = colon + 1;
    return parse_u32(text, &options.shots[options.shot_count++].frame);
}

static bool parse_press(char *text)
{
    struct press press = {.hold = DEFAULT_HOLD};
    char *at = strchr(text, '@'), *colon;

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
    for (char *name = strtok(text, "+"); name != NULL; name = strtok(NULL, "+")) {
        size_t i = 0;
        while (i < sizeof kKeys / sizeof kKeys[0] && strcmp(name, kKeys[i].name) != 0)
            i++;
        if (i == sizeof kKeys / sizeof kKeys[0])
            return false;
        press.keys |= 1u << kKeys[i].bit;
    }
    options.presses[options.press_count++] = press;
    return press.keys != 0;
}

static void usage(FILE *out)
{
    (void)fprintf(out, "usage: mgba_frames --rom PATH --frames N [--shot N:PATH]... [--press KEYS@N[:H]]...\n"
                       "  KEYS: A B SELECT START RIGHT LEFT UP DOWN R L, joined with '+'; H defaults to %d\n",
                  DEFAULT_HOLD);
}

static int parse_options(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        char *value = i + 1 < argc ? argv[++i] : NULL;
        bool ok;

        if (strcmp(arg, "--help") == 0) {
            usage(stdout);
            exit(0);
        }
        if (value == NULL)
            ok = false;
        else if (strcmp(arg, "--rom") == 0)
            ok = (options.rom = value, true);
        else if (strcmp(arg, "--frames") == 0)
            ok = parse_u32(value, &options.frames);
        else if (strcmp(arg, "--shot") == 0)
            ok = parse_shot(value);
        else if (strcmp(arg, "--press") == 0)
            ok = parse_press(value);
        else
            ok = false;
        if (!ok) {
            (void)fprintf(stderr, "mgba_frames: bad option %s %s\n", arg, value ? value : "");
            usage(stderr);
            return -1;
        }
    }
    if (options.rom == NULL || options.frames == 0) {
        usage(stderr);
        return -1;
    }
    return 0;
}

/* The keys the game reads during frame f: presses listed for frame f-1 or
 * up to H-1 frames before it. */
static uint32_t keys_for_frame(uint32_t frame)
{
    uint32_t keys = 0;

    for (unsigned i = 0; i < options.press_count; i++) {
        const struct press *p = &options.presses[i];
        if (frame > p->frame && frame - 1 - p->frame < p->hold)
            keys |= p->keys;
    }
    return keys;
}

static unsigned char expand5(unsigned v)
{
    return (unsigned char)((v << 3) | (v >> 2));
}

static int write_png(const char *path, const color_t *pixels)
{
    static unsigned char rgb[WIDTH * HEIGHT * 3];
    png_image image = {.version = PNG_IMAGE_VERSION, .width = WIDTH, .height = HEIGHT, .format = PNG_FORMAT_RGB};

    for (size_t i = 0; i < WIDTH * HEIGHT; i++) {
        uint16_t c = pixels[i];
        rgb[3 * i] = expand5(c & 31u);
        rgb[3 * i + 1] = expand5((c >> 5) & 31u);
        rgb[3 * i + 2] = expand5((c >> 10) & 31u);
    }
    if (!png_image_write_to_file(&image, path, 0, rgb, WIDTH * 3, NULL)) {
        (void)fprintf(stderr, "mgba_frames: could not write %s: %s\n", path, image.message);
        return -1;
    }
    return 0;
}

static void quiet_log(struct mLogger *logger, int category, enum mLogLevel level, const char *format, va_list args)
{
    (void)logger, (void)category, (void)level, (void)format, (void)args;
}

int main(int argc, char **argv)
{
    static color_t pixels[WIDTH * HEIGHT];
    struct mLogger logger = {.log = quiet_log};
    struct mCoreOptions core_options = {.useBios = false, .skipBios = true, .volume = 0x100};
    struct mCore *core;
    int status = 0;

    if (parse_options(argc, argv) != 0)
        return 2;
    mLogSetDefaultLogger(&logger);
    core = GBACoreCreate();
    if (core == NULL || !core->init(core)) {
        (void)fprintf(stderr, "mgba_frames: could not create the GBA core\n");
        return 1;
    }
    /* No config file and no BIOS file: useBios=false keeps the HLE BIOS,
     * skipBios starts at the ROM entry point. */
    mCoreInitConfig(core, NULL);
    mCoreConfigLoadDefaults(&core->config, &core_options);
    mCoreLoadConfig(core);
    core->setVideoBuffer(core, pixels, WIDTH);
    if (!mCoreLoadFile(core, options.rom)) {
        (void)fprintf(stderr, "mgba_frames: could not load %s\n", options.rom);
        core->deinit(core);
        return 1;
    }
    core->reset(core);

    for (uint32_t frame = 1; frame <= options.frames && status == 0; frame++) {
        core->setKeys(core, keys_for_frame(frame));
        core->runFrame(core);
        for (unsigned i = 0; i < options.shot_count; i++) {
            if (options.shots[i].frame == frame && write_png(options.shots[i].path, pixels) != 0)
                status = 1;
        }
    }

    mCoreConfigDeinit(&core->config);
    core->deinit(core);
    return status;
}
