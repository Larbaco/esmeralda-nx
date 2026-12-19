/*
 * companion_lz.h: the GBA's LZ77 (BIOS function 11h, type byte 0x10) for the
 * companion server, a pure function with no globals, so the server thread may
 * call it. The game's own decompressor (bios_decompress.c) reports through
 * shared state; this one only reads its source and writes its destination.
 */
#ifndef COMPANION_LZ_H
#define COMPANION_LZ_H

#include <stddef.h>
#include <stdint.h>

/*
 * Decodes the stream at src into dst (cap bytes) and returns the size its
 * header names, or 0 when the header is not LZ77, names no bytes or more than
 * cap, or the stream copies from before its own start. A stream cannot be
 * longer than its header, one flag byte per eight blocks, and its blocks (4 +
 * size + ceil(size / 8) bytes at worst), so the decoder reads no further than
 * that, whatever the bytes say: the caller does not know the array's length.
 */
size_t companion_lz77(const uint8_t *src, uint8_t *dst, size_t cap);

/*
 * The first want bytes of a stream whose header names at least that many: some of the game's "still" front
 * pictures are 64x128 (two frames, 8192 bytes) and the game shows the first 64x64 (the first 2048 bytes). Returns
 * want, or 0 on the same faults as companion_lz77 or when the header names fewer. Reads no further than a
 * stream of want bytes would.
 */
size_t companion_lz77_prefix(const uint8_t *src, uint8_t *dst, size_t want);

#endif /* COMPANION_LZ_H */
