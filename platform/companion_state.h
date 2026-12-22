/*
 * companion_state.h: the snapshot. GAME THREAD ONLY, and the only part of the
 * companion that includes pret's headers. It reads the game's globals, the
 * language overlay (PortText) and the QoL settings, and writes the versioned
 * JSON text of docs/COMPANION.md, "The snapshot (wire format)", names already in the language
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

/* Any thread (the server's /api/frame, /api/front, /api/item and /api/trainer):
 * the pictures of companion_net.h's enum companion_art_kind, straight from the
 * game's RAM tables, 32 bytes of palette (16 BGR555 little-endian colours)
 * and then the pixels, 4 bits each with the low nibble first, in 8x8 tiles
 * (what the GBA's VRAM holds): a window frame is 9 tiles (3x3, 320 bytes in
 * all); a front or trainer picture 64x64 pixels (8x8 tiles, 2080 bytes); an
 * item icon 24x24 (3x3 tiles, 320 bytes). The compressed ones are decoded here
 * (companion_lz.c). shiny picks a front picture's shiny palette. 0 for an
 * unknown id or a buffer that is too small. Reads only tables that never
 * change after start-up. */
size_t companion_state_art(unsigned kind, unsigned id, unsigned shiny, uint8_t *out, size_t cap);

/* Any thread (the server's /api/region, v2): the Hoenn region map's picture and its sections, decoded from the game's
 * own tables on the first call and kept (companion_state.c has the layout). The pointer stays valid; 0 when the tables
 * are not filled (no ROM). Reads only data that never changes after start-up. */
size_t companion_state_region(const uint8_t **out);

#endif /* COMPANION_STATE_H */
