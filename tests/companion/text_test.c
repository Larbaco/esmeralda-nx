/*
 * text_test.c: companion_text_utf8 over the vectors tests/companion/names.py
 * writes (every name of the game in both languages, spelled out as the game
 * stores it, with the UTF-8 it must give back, and the control-code cases).
 * usage: text_test VECTORS
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "companion_text.h"

static unsigned lengths[256];

static unsigned ctrl_len(uint8_t code)
{
    return lengths[code];
}

static size_t unhex(const char *hex, uint8_t *out, size_t cap)
{
    size_t n = 0;

    for (; hex[0] != '\0' && hex[1] != '\0' && n < cap; hex += 2)
        out[n++] = (uint8_t)strtoul((char[3]){hex[0], hex[1], 0}, NULL, 16);
    return n;
}

int main(int argc, char **argv)
{
    FILE *f;
    char line[1024];
    unsigned checked = 0, failed = 0;

    if (argc != 2 || (f = fopen(argv[1], "r")) == NULL) {
        fprintf(stderr, "usage: text_test VECTORS\n");
        return 2;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        uint8_t data[256];
        char out[256], *hex = line, *text, *tab;
        size_t max, n;

        line[strcspn(line, "\n")] = '\0';
        if (strncmp(line, "CTRL ", 5) == 0) {
            char *p = line + 5;

            for (unsigned code = 0; *p != '\0'; code++)
                lengths[code] = (unsigned)strtoul(p, &p, 10);
            continue;
        }
        max = sizeof data;
        if (strncmp(line, "CUT ", 4) == 0) {
            max = strtoul(line + 4, &hex, 10);
            hex = strchr(hex, '\t') + 1;
        }
        tab = strchr(hex, '\t');
        *tab = '\0';
        text = tab + 1;
        n = unhex(hex, data, sizeof data);
        if (max > n)
            max = n;
        companion_text_utf8(data, max, out, sizeof out, ctrl_len);
        checked++;
        if (strcmp(out, text) != 0) {
            printf("FAIL %s: got \"%s\", want \"%s\"\n", hex, out, text);
            failed++;
        }
    }
    {
        /* A buffer too small keeps what fits and ends with a NUL. */
        uint8_t data[] = {0xBB, 0xBC, 0xBD, 0xFF};
        char out[3];

        companion_text_utf8(data, sizeof data, out, sizeof out, ctrl_len);
        checked++;
        if (strcmp(out, "AB") != 0) {
            printf("FAIL small buffer: got \"%s\"\n", out);
            failed++;
        }
    }
    printf("%s: %u of %u texts\n", failed ? "FAIL" : "ok", checked - failed, checked);
    return failed != 0;
}
