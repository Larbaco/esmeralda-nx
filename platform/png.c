/*
 * png.c: PNG writer for screenshots (png.h), with zlib.
 *
 * PNG: an 8-byte signature, then IHDR, IDAT and IEND chunks, each a length,
 * a type, the data and a CRC-32 of type and data. Rows start with filter
 * byte 0 (none). The GBA colour is BGR555; each 5-bit channel c becomes
 * (c << 3) | (c >> 2), as mGBA's screenshots do.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "png.h"

static void put32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static int write_chunk(FILE *f, const char type[4], const unsigned char *data, uint32_t length)
{
    unsigned char header[8], crc_bytes[4];
    uLong crc = crc32(0, (const Bytef *)type, 4);

    put32(header, length);
    memcpy(header + 4, type, 4);
    if (length)
        crc = crc32(crc, data, length);
    put32(crc_bytes, (uint32_t)crc);
    return fwrite(header, 1, 8, f) == 8 && (length == 0 || fwrite(data, 1, length, f) == length)
        && fwrite(crc_bytes, 1, 4, f) == 4 ? 0 : -1;
}

static unsigned char expand5(unsigned c)
{
    return (unsigned char)((c << 3) | (c >> 2));
}

int png_write_bgr555(const char *path, const uint16_t *pixels, unsigned width, unsigned height)
{
    static const unsigned char signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    size_t row = 1 + (size_t)width * 3, raw_size = row * height;
    unsigned char *raw = malloc(raw_size);
    uLongf packed_size = compressBound((uLong)raw_size);
    unsigned char *packed = malloc(packed_size);
    unsigned char ihdr[13];
    FILE *f = NULL;
    int result = -1;

    if (raw == NULL || packed == NULL)
        goto done;
    for (unsigned y = 0; y < height; y++) {
        unsigned char *out = raw + row * y;
        *out++ = 0;
        for (unsigned x = 0; x < width; x++) {
            uint16_t c = pixels[(size_t)y * width + x];
            *out++ = expand5(c & 31u);
            *out++ = expand5((c >> 5) & 31u);
            *out++ = expand5((c >> 10) & 31u);
        }
    }
    if (compress2(packed, &packed_size, raw, (uLong)raw_size, 9) != Z_OK)
        goto done;
    put32(ihdr, width);
    put32(ihdr + 4, height);
    ihdr[8] = 8; /* bit depth */
    ihdr[9] = 2; /* truecolour */
    ihdr[10] = ihdr[11] = ihdr[12] = 0;
    f = fopen(path, "wb");
    if (f == NULL)
        goto done;
    if (fwrite(signature, 1, 8, f) == 8 && write_chunk(f, "IHDR", ihdr, 13) == 0
        && write_chunk(f, "IDAT", packed, (uint32_t)packed_size) == 0 && write_chunk(f, "IEND", NULL, 0) == 0)
        result = 0;
done:
    if (f != NULL && fclose(f) != 0)
        result = -1;
    if (result != 0)
        (void)fprintf(stderr, "png: could not write %s\n", path);
    free(raw);
    free(packed);
    return result;
}
