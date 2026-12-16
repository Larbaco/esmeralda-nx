/*
 * companion_text.c: the game's charmap to UTF-8 (companion_text.h). The table
 * is generated from pret's charmap.txt by tools/companion/gen_charmap.py.
 */
#include "companion_text.h"

#include <string.h>

#include "companion_charmap.h"

/* include/constants/characters.h */
#define CHAR_DYNAMIC 0xF7 /* F7, F8, F9, FD: the byte, then one argument */
#define CHAR_PROMPT_SCROLL 0xFA
#define CHAR_PROMPT_CLEAR 0xFB
#define EXT_CTRL_CODE_BEGIN 0xFC
#define CHAR_NEWLINE 0xFE
#define EOS 0xFF
#define EXT_CTRL_CODE_JPN 0x15

/* Appends text (UTF-8, NUL ended) to out at *used. */
static void append(char *out, size_t cap, size_t *used, const char *text)
{
    size_t n = strlen(text);

    if (*used + n + 1 > cap)
        return;
    memcpy(out + *used, text, n);
    *used += n;
    out[*used] = '\0';
}

void companion_text_utf8(const uint8_t *s, size_t max, char *out, size_t cap, companion_ctrl_len_fn ctrl_len)
{
    size_t used = 0;

    if (cap == 0)
        return;
    out[0] = '\0';
    for (size_t i = 0; i < max && s[i] != EOS;) {
        uint8_t c = s[i];

        if (c < CHAR_DYNAMIC) {
            if (kCharmap[c] != NULL)
                append(out, cap, &used, kCharmap[c]);
            i++;
        } else if (c == CHAR_NEWLINE) {
            append(out, cap, &used, " ");
            i++;
        } else if (c == CHAR_PROMPT_SCROLL || c == CHAR_PROMPT_CLEAR) {
            i++;
        } else if (c == EXT_CTRL_CODE_BEGIN) {
            uint8_t code = i + 1 < max ? s[i + 1] : 0;
            unsigned length = ctrl_len(code);

            if (code == EXT_CTRL_CODE_JPN) {
                append(out, cap, &used, "?");
                return;
            }
            i += 1 + (length > 0 ? length : 1);
        } else {
            i += 2;
        }
    }
}
