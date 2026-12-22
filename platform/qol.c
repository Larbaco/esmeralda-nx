/*
 * qol.c: boot.log lines for the QoL toggles (port_settings.h, docs/FEATURES.md, "The QOL page"
 * "QoL in waves"), so a run on the Switch shows what each feature decided.
 */
#include <stdio.h>
#include <string.h>

#include "frame.h"
#include "replay_names.h"
#include "settings.h"
#ifdef __SWITCH__
#include "switch/nx_host.h"
#endif

static void qol_log(const char *event)
{
#ifdef __SWITCH__
    nx_host_log("qol: %s at frame %u", event, (unsigned)frame_count());
#else
    fprintf(stderr, "qol: %s at frame %u\n", event, (unsigned)frame_count());
#endif
}

/* pret's constant for value, without its prefix ("WATER_GUN" for MOVE_). */
const char *PlatformQolName(const char *prefix, int value)
{
    size_t size = strlen(prefix);

    for (unsigned i = 0; i < replay_name_count; i++) {
        if (replay_names[i].value == value && strncmp(replay_names[i].name, prefix, size) == 0)
            return replay_names[i].name + size;
    }
    return "?";
}

void PlatformQolEvent(const char *format, int value)
{
    char event[96];

    snprintf(event, sizeof event, format, value);
    qol_log(event);
}

void PlatformQolBagPocket(int key, int fromPocket)
{
    char event[64];

    snprintf(event, sizeof event, "bag pocket %c from pocket %d", key, fromPocket);
    qol_log(event);
}

void PlatformQolMoveEffect(int move, int type1, int type2, int effect)
{
    static const char *const kEffects[] = {
        [PORT_EFFECT_NEUTRAL] = "neutral",     [PORT_EFFECT_SUPER] = "super", [PORT_EFFECT_NOT_VERY] = "not very",
        [PORT_EFFECT_NONE] = "no effect",      [PORT_EFFECT_STATUS] = "status",
    };
    char event[128];

    snprintf(event, sizeof event, "effectiveness move=%s vs types=%s,%s -> %s", PlatformQolName("MOVE_", move),
             PlatformQolName("TYPE_", type1), PlatformQolName("TYPE_", type2), kEffects[effect]);
    qol_log(event);
}
