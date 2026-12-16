/* A tiny fake bundle for the net tests (what tools/companion/embed.py would
 * generate): a page, a stylesheet and a script big enough that one send()
 * cannot take it, so the partial-write path runs. The script's bytes are a
 * formula the test script repeats (test_net.py, expected_script). */
#include <stdint.h>

#include "companion_net.h"

#define SCRIPT_SIZE 300000u

static const uint8_t page[] = "<!doctype html><title>t</title><script src=\"/app.js\"></script>";
static const uint8_t sheet[] = "body{margin:0}";
static uint8_t script[SCRIPT_SIZE];

__attribute__((constructor)) static void fill_script(void)
{
    for (uint32_t i = 0; i < SCRIPT_SIZE; i++)
        script[i] = (uint8_t)(((i * 131u + (i >> 7)) ^ 0x5au) & 0xffu);
}

const struct companion_asset companion_assets[] = {
    {"/", "text/html; charset=utf-8", page, sizeof page - 1},
    {"/app.css", "text/css; charset=utf-8", sheet, sizeof sheet - 1},
    {"/app.js", "text/javascript; charset=utf-8", script, SCRIPT_SIZE},
};
const unsigned companion_asset_count = 3;
