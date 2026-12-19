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

#endif /* COMPANION_LZ_H */
