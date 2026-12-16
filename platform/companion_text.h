/*
 * companion_text.h: the game's text to UTF-8, for the snapshot. No pret
 * headers, no globals: tests/companion/text_test.c runs it over every name the
 * game has.
 */
#ifndef COMPANION_TEXT_H
#define COMPANION_TEXT_H

#include <stddef.h>
#include <stdint.h>

/* Length in bytes of an extended control code (the byte after 0xFC), that
 * byte included: pret's GetExtCtrlCodeLength. 0 for a code it does not know. */
typedef unsigned (*companion_ctrl_len_fn)(uint8_t code);

/*
 * One game string of at most max bytes as UTF-8 in out (cap bytes, NUL
 * ended). The conversion stops at the game's terminator (0xFF) and skips the
 * control codes with their arguments: F7, F8, F9 and FD take one byte, FA and
 * FB none, FE becomes a space, FC takes the length ctrl_len gives. A string
 * the game marks as Japanese (FC 15, the JPN code pokemon.c puts around such a
 * nickname) becomes "?", as its kana have no UTF-8 spelling here. A byte with
 * no text (the table of companion_charmap.h has no entry) is dropped.
 */
void companion_text_utf8(const uint8_t *s, size_t max, char *out, size_t cap, companion_ctrl_len_fn ctrl_len);

#endif /* COMPANION_TEXT_H */
