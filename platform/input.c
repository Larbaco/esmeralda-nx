/*
 * input.c: KEYINPUT (input.h).
 */
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include "frame.h"
#include "settings.h"
#ifdef __SWITCH__
#include "switch/nx_host.h"
#endif

#include "gba_memmap.h"
#include "input.h"

#define KEYINPUT_OFFSET UINT32_C(0x130)

static uint16_t held, suppressed, synthetic;
static int speed = 1;
static int shortcut;
static int quit_requested;

void PlatformControlEvent(const char *event)
{
#ifdef __SWITCH__
    nx_host_log("scene: %s at frame %u", event, (unsigned)frame_count());
#else
    fprintf(stderr, "scene: %s at frame %u\n", event, (unsigned)frame_count());
#endif
}

int PlatformShortcut(void)
{
    return shortcut;
}

void PlatformRequestQuit(void)
{
    quit_requested = 1;
}

int input_quit_requested(void)
{
    return quit_requested;
}

int input_speed(void)
{
    return speed;
}

void input_suppress_held(void)
{
    suppressed |= held;
}

#ifndef __SWITCH__
/* Host tests: ESM_KEYLOG=PATH writes "frame keys phone-keys" (hex) for every frame the keys of KEYINPUT changed, the phone's
 * presses included (docs/COMPANION.md, "Log lines"): the whole input of a run, which a replay of plain buttons reproduces. Read once. */
static FILE *keylog;
static int keylog_state; /* 0 not asked, 1 open, -1 off */

static int keylog_requested(void)
{
    if (keylog_state == 0) {
        const char *path = getenv("ESM_KEYLOG");

        keylog = path != NULL ? fopen(path, "w") : NULL;
        keylog_state = keylog != NULL ? 1 : -1;
    }
    return keylog_state > 0;
}

static void keylog_write(uint16_t keys, uint16_t synth)
{
    static uint16_t last;

    if (keys == last)
        return;
    last = keys;
    fprintf(keylog, "%u %03x %03x\n", (unsigned)frame_count(), keys, synth);
    fflush(keylog);
}
#endif

#define SYNTHETIC_MASK (INPUT_A | INPUT_B | INPUT_RIGHT | INPUT_LEFT | INPUT_UP | INPUT_DOWN)

void input_synthetic(uint16_t actions)
{
    synthetic = actions & SYNTHETIC_MASK;
}

void input_write_keyinput(uint16_t physical)
{
    uint16_t keys = 0, pressed = 0;
    suppressed &= physical;
    for (int i = 0; i < PORT_BUTTON_COUNT; i++) {
        unsigned bit = 1u << i;
        if ((physical & bit) && !(suppressed & bit)) {
            uint16_t action = (uint16_t)(1u << PlatformButtonAction(i));
            keys |= action;
            if (!(held & bit))
                pressed |= action;
        }
    }
    keys |= synthetic;
#ifndef __SWITCH__
    if (keylog_requested())
        keylog_write(keys, synthetic);
#endif
    held = physical;
    shortcut = PORT_SHORTCUT_NONE;
    if (pressed & INPUT_X) {
        shortcut = PORT_SHORTCUT_MAP;
        PlatformControlEvent("X map pressed");
    } else if (pressed & INPUT_Y) {
        shortcut = PORT_SHORTCUT_BAG;
        PlatformControlEvent("Y bag pressed");
    }
    int delta = !!(pressed & INPUT_ZR) - !!(pressed & INPUT_ZL);
    if (delta) {
        char event[64];
        speed += delta * (1 + PlatformSettingGet(PORT_SETTING_SPEED_STEP));
        speed = speed < 1 ? 1 : speed > 8 ? 8 : speed;
        snprintf(event, sizeof event, "%s speed %dx", delta > 0 ? "ZR" : "ZL", speed);
        PlatformControlEvent(event);
    }
    *gba_io_u16(KEYINPUT_OFFSET) = (uint16_t)(~keys & INPUT_ALL);
}

uint16_t input_key_from_name(const char *name)
{
    static const struct {
        const char *name;
        uint16_t key;
    } keys[] = {
        {"A", INPUT_A},         {"B", INPUT_B},       {"SELECT", INPUT_SELECT}, {"START", INPUT_START},
        {"RIGHT", INPUT_RIGHT}, {"LEFT", INPUT_LEFT}, {"UP", INPUT_UP},         {"DOWN", INPUT_DOWN},
        {"R", INPUT_R},         {"L", INPUT_L},      {"X", INPUT_X},            {"Y", INPUT_Y},
        {"ZL", INPUT_ZL},       {"ZR", INPUT_ZR},
    };

    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        if (strcasecmp(name, keys[i].name) == 0)
            return keys[i].key;
    }
    return 0;
}
