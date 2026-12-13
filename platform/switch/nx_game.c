/* The game's host on the Switch: video.h on nx_host.h, the options file
 * and the start-up error screen (nx_game.h).
 *
 * nx_host_present is the frame boundary: it draws, paces to 59.7275 Hz
 * (or the fast-forward multiple while ZR is held), logs the frame row and
 * reads the pad. So video_present does all of a frame's host work and
 * video_pace has none left to do.
 */
#include "nx_game.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <switch.h>

#include "frame.h"
#include "input.h"
#include "nx_host.h"
#include "ppu.h"
#include "video.h"

#define ARGS_PATH NX_GAME_DIR "/args.txt"
#define MAX_ARGS 600
#define ARGS_TEXT_SIZE (32 * 1024)

_Static_assert(NX_KEY_A == INPUT_A && NX_KEY_B == INPUT_B && NX_KEY_SELECT == INPUT_SELECT
                   && NX_KEY_START == INPUT_START && NX_KEY_RIGHT == INPUT_RIGHT && NX_KEY_LEFT == INPUT_LEFT
                   && NX_KEY_UP == INPUT_UP && NX_KEY_DOWN == INPUT_DOWN && NX_KEY_R == INPUT_R
                   && NX_KEY_L == INPUT_L,
               "nx_host's key bits are KEYINPUT's");

static bool s_started;
static unsigned s_width = PPU_SCREEN_WIDTH;

/* nx_game_start opens the window before the options are read; main's call
 * then gives the PPU's width. */
int video_init(unsigned width)
{
    s_width = width;
    if (s_started)
        return 0;
    if (!nx_host_init("esmeralda-nx")) {
        nx_host_shutdown();
        return -1;
    }
    s_started = true;
    return 0;
}

void video_shutdown(void)
{
    if (s_started)
        nx_host_shutdown();
    s_started = false;
}

/* m4a's SoundMain (platform/m4a), run by the game's V-Blank handler, timed
 * for frames.csv: the link wraps it (-Wl,--wrap=SoundMain). */
void __real_SoundMain(void);
void __wrap_SoundMain(void);
static uint64_t s_sound_main_ns;

void __wrap_SoundMain(void)
{
    const uint64_t t = armGetSystemTick();

    __real_SoundMain();
    s_sound_main_ns = armTicksToNs(armGetSystemTick() - t);
}

/* Rows of the next picture converted by the line workers. */
static atomic_uint s_rows_converted;

void video_line_drawn(unsigned line, const uint16_t *row, unsigned width)
{
    nx_host_convert_row((int)line, row, (int)width);
    atomic_fetch_add_explicit(&s_rows_converted, 1, memory_order_relaxed);
}

bool video_present(const uint16_t *pixels, uint16_t *held)
{
    const uint64_t *stage = frame_stage_ns();
    const uint64_t ns[NX_HOST_STAGES] = {
        stage[FRAME_STAGE_GAME], stage[FRAME_STAGE_LINES], stage[FRAME_STAGE_PPU],
        stage[FRAME_STAGE_VBLANK], s_sound_main_ns, stage[FRAME_STAGE_MIX],
    };

    nx_host_set_stages(ns);
    if (pixels != NULL && atomic_exchange(&s_rows_converted, 0) == FRAME_HEIGHT)
        nx_host_present_converted((int)s_width, FRAME_HEIGHT);
    else
        nx_host_present(pixels, (int)s_width, FRAME_HEIGHT);
    frame_skip_next_picture(!nx_host_picture_wanted());
    *held = nx_host_poll_input().keys;
    return !nx_host_should_quit();
}

void video_pace(void)
{
}

/* Takes the host's options out of args, keeps the game's. */
static int host_option(char **args, int i, int count)
{
    const char *value = i + 1 < count ? args[i + 1] : NULL;

    if (strcmp(args[i], "--ff-mult") == 0 && value != NULL) {
        nx_host_set_ff_multiplier(atoi(value));
        return 2;
    }
    if (strcmp(args[i], "--filter") == 0 && value != NULL) {
        nx_host_set_filter(strcmp(value, "nearest") == 0 ? NX_FILTER_NEAREST : NX_FILTER_SHARP);
        return 2;
    }
    if (strcmp(args[i], "--pace-spin-us") == 0 && value != NULL) {
        nx_host_set_pace_spin((uint64_t)strtoul(value, NULL, 10) * 1000u);
        return 2;
    }
    if (strcmp(args[i], "--uncapped") == 0)
        nx_host_set_uncapped(true);
    return 0;
}

static void read_args(int *argc, char ***argv)
{
    static char text[ARGS_TEXT_SIZE];
    static char *args[MAX_ARGS + 1];
    int count = 0, kept = 1;
    size_t size;
    FILE *f = fopen(ARGS_PATH, "r");

    if (f == NULL)
        return;
    size = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[size] = '\0';
    args[count++] = *argc > 0 ? (*argv)[0] : "esmeralda-nx";
    for (int i = 1; i < *argc && count < MAX_ARGS; i++)
        args[count++] = (*argv)[i];
    for (char *tok = strtok(text, " \t\r\n"); tok != NULL && count < MAX_ARGS; tok = strtok(NULL, " \t\r\n"))
        args[count++] = tok;
    for (int i = 1; i < count;) {
        int taken = host_option(args, i, count);
        if (taken == 0)
            args[kept++] = args[i++];
        else
            i += taken;
    }
    args[kept] = NULL;
    nx_host_log("game: %d option(s) from %s, first: %s", kept - 1, ARGS_PATH, kept > 1 ? args[1] : "none");
    *argc = kept;
    *argv = args;
}

int nx_game_start(int *argc, char ***argv)
{
    if (video_init(PPU_SCREEN_WIDTH) != 0)
        return -1;
    nx_host_log("game: rev %s", NX_GIT_REV);
    read_args(argc, argv);
    return 0;
}

const char *nx_game_replay_dir(void)
{
    static char path[160];

    (void)snprintf(path, sizeof path, "%s/replay", nx_host_run_dir());
    return path;
}

void nx_game_fail(const char *reason)
{
    ErrorApplicationConfig error;
    char details[512];
    Result rc;

    nx_host_log("game: cannot run: %s", reason);
    (void)snprintf(details, sizeof details,
                   "%s\n\nesmeralda-nx runs only beside your own Pokemon Emerald (USA) cartridge dump, "
                   "copied to %s.\nDetails: %s/stderr.log",
                   reason, NX_GAME_ROM, nx_host_run_dir());
    rc = errorApplicationCreate(&error, reason, details);
    if (R_SUCCEEDED(rc))
        rc = errorApplicationShow(&error);
    if (R_FAILED(rc))
        nx_host_log("game: the error applet failed rc=0x%x", (unsigned)rc);
    video_shutdown();
}
