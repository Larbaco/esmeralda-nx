/*
 * companion_state.h: the snapshot. GAME THREAD ONLY, and the only part of the
 * companion that includes pret's headers. It reads the game's globals, the
 * language overlay (PortText) and the QoL settings, and writes the versioned
 * JSON text of docs/COMPANION.md section 4.1, names already in the language
 * the game shows. Nothing here ever reads what the game hides.
 */
#ifndef COMPANION_STATE_H
#define COMPANION_STATE_H

#include <stddef.h>
#include <stdint.h>

/* Builds the whole snapshot with the given seq into out (cap bytes, NUL
 * ended) and returns its length (at most COMPANION_JSON_MAX), or 0 if it
 * cannot. When the text would pass the limit the bag is dropped first and
 * "truncated":true is set. */
size_t companion_state_build(char *out, size_t cap, uint32_t seq);

/* The part of a text built by companion_state_build that does not depend on
 * seq (everything after the seq field), for change detection. */
const char *companion_state_body(const char *json);

/* Any thread (the server's /api/icon/<id>): 32 bytes of palette (16 BGR555
 * little-endian) then the 1024 bytes of the icon's two 32x32 frames of 4x4
 * tiles, 4 bits a pixel, straight from the game's RAM tables. 0 for an id
 * with no icon. Reads only tables that never change after start-up. */
size_t companion_state_icon(unsigned id, uint8_t *out, size_t cap);

#endif /* COMPANION_STATE_H */
