/* companion_lz.c: see companion_lz.h. Format: GBATEK, "BIOS Decompression Functions". */
#include "companion_lz.h"

#define LZ_HEADER_BYTES 4u
#define LZ_TYPE 0x10u
#define LZ_BLOCKS 8u
#define LZ_MIN_LENGTH 3u

size_t companion_lz77(const uint8_t *src, uint8_t *dst, size_t cap)
{
    size_t size, limit, in = LZ_HEADER_BYTES, out = 0;

    if (src == NULL || dst == NULL || src[0] != LZ_TYPE)
        return 0;
    size = (size_t)src[1] | ((size_t)src[2] << 8) | ((size_t)src[3] << 16);
    if (size == 0 || size > cap)
        return 0;
    limit = LZ_HEADER_BYTES + size + (size + LZ_BLOCKS - 1) / LZ_BLOCKS + 1; /* the worst valid stream */
    while (out < size) {
        unsigned flags;

        if (in >= limit)
            return 0;
        flags = src[in++];
        for (unsigned block = 0; block < LZ_BLOCKS && out < size; block++) {
            if (flags & (0x80u >> block)) {
                size_t length, distance;

                if (in + 2 > limit)
                    return 0;
                length = (size_t)(src[in] >> 4) + LZ_MIN_LENGTH;
                distance = ((((size_t)src[in] & 0x0Fu) << 8) | src[in + 1]) + 1u;
                in += 2;
                if (distance > out)
                    return 0;
                for (; length > 0 && out < size; length--, out++)
                    dst[out] = dst[out - distance];
            } else {
                if (in >= limit)
                    return 0;
                dst[out++] = src[in++];
            }
        }
    }
    return size;
}
