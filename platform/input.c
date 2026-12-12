/*
 * input.c: KEYINPUT (input.h).
 */
#include <strings.h>

#include "gba_memmap.h"
#include "input.h"

#define KEYINPUT_OFFSET UINT32_C(0x130)

void input_write_keyinput(uint16_t keys)
{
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
        {"R", INPUT_R},         {"L", INPUT_L},
    };

    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        if (strcasecmp(name, keys[i].name) == 0)
            return keys[i].key;
    }
    return 0;
}
