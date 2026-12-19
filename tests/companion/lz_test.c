/* companion_lz.c against an encoder of its own: round trips of runs, noise and mixes, hand-made streams, and
 * the refusals (a wrong type, a size past the buffer, a copy from before the start, a bound that is never passed). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "companion_lz.h"

static int failures;
#define CHECK(cond, what)                                                                                     \
    do {                                                                                                      \
        if (!(cond)) {                                                                                        \
            printf("FAIL %s\n", what);                                                                        \
            failures++;                                                                                       \
        }                                                                                                     \
    } while (0)

/* A greedy LZ77 encoder for the GBA format; returns the stream's length. */
static size_t encode(const uint8_t *in, size_t n, uint8_t *out)
{
    size_t o = 4, i = 0;

    out[0] = 0x10;
    out[1] = n & 0xFF;
    out[2] = (n >> 8) & 0xFF;
    out[3] = (n >> 16) & 0xFF;
    while (i < n) {
        size_t flag_at = o++;
        uint8_t flags = 0;

        for (unsigned b = 0; b < 8 && i < n; b++) {
            size_t best = 0, best_d = 0;

            for (size_t d = 1; d <= 4096 && d <= i; d++) {
                size_t l = 0;

                while (l < 18 && i + l < n && in[i + l - d] == in[i + l])
                    l++;
                if (l > best) {
                    best = l;
                    best_d = d;
                }
            }
            if (best >= 3) {
                flags |= 0x80 >> b;
                out[o++] = (uint8_t)(((best - 3) << 4) | ((best_d - 1) >> 8));
                out[o++] = (uint8_t)((best_d - 1) & 0xFF);
                i += best;
            } else {
                out[o++] = in[i++];
            }
        }
        out[flag_at] = flags;
    }
    return o;
}

static void roundtrip(const char *name, const uint8_t *data, size_t n)
{
    uint8_t *packed = malloc(n + n / 8 + 64), *back = malloc(n + 8);
    size_t pn = encode(data, n, packed), got;
    char what[96];

    memset(back, 0xAA, n + 8);
    got = companion_lz77(packed, back, n);
    snprintf(what, sizeof what, "%s: %zu bytes round trip (stream %zu)", name, n, pn);
    CHECK(got == n && memcmp(back, data, n) == 0, what);
    CHECK(back[n] == 0xAA, "the decoder writes no byte past the size the header names");
    free(packed);
    free(back);
}

int main(void)
{
    static uint8_t data[4096 * 3];
    size_t n;

    memset(data, 0x37, sizeof data);
    roundtrip("a run", data, 2048);
    roundtrip("a long run", data, sizeof data);
    srand(7);
    for (n = 0; n < sizeof data; n++)
        data[n] = (uint8_t)rand();
    roundtrip("noise", data, 2048);
    for (n = 0; n < sizeof data; n++)
        data[n] = (uint8_t)((n * n / 7) & 0x0F);
    roundtrip("structure", data, 2048);
    roundtrip("one byte", data, 1);
    roundtrip("a sprite's size", data, 2048);
    roundtrip("a palette's size", data, 32);
    roundtrip("three bytes", data, 3);

    {   /* by hand: 'a', then a copy of length 5 from distance 1: "aaaaaa" */
        const uint8_t s[] = {0x10, 6, 0, 0, 0x40, 'a', 0x20, 0x00};
        uint8_t out[8] = {0};

        CHECK(companion_lz77(s, out, sizeof out) == 6 && memcmp(out, "aaaaaa", 6) == 0, "a hand-made overlapping copy");
        CHECK(companion_lz77(s, out, 5) == 0, "a header size past the buffer is refused");
    }
    {
        const uint8_t wrong_type[] = {0x30, 4, 0, 0, 0, 1, 2, 3, 4};
        const uint8_t zero[] = {0x10, 0, 0, 0};
        const uint8_t before[] = {0x10, 4, 0, 0, 0x80, 0x00, 0x05}; /* a copy at the very start */
        uint8_t out[16];

        CHECK(companion_lz77(wrong_type, out, sizeof out) == 0, "a stream that is not LZ77 is refused");
        CHECK(companion_lz77(zero, out, sizeof out) == 0, "a stream of no bytes is refused");
        CHECK(companion_lz77(before, out, sizeof out) == 0, "a copy from before the start is refused");
        CHECK(companion_lz77(NULL, out, sizeof out) == 0 && companion_lz77(zero, NULL, 4) == 0, "NULL is refused");
    }
    {   /* a stream that claims 2048 bytes but is all 0xFF flags: copies need a source that is never there, and the bound holds */
        uint8_t src[4 + 2048 + 256 + 16];
        uint8_t out[2048];

        memset(src, 0xFF, sizeof src);
        src[0] = 0x10;
        src[1] = 0;
        src[2] = 8;
        src[3] = 0;
        CHECK(companion_lz77(src, out, sizeof out) == 0, "garbage flags are refused");
        memset(src, 0x00, sizeof src);
        src[0] = 0x10;
        src[2] = 8;
        CHECK(companion_lz77(src, out, sizeof out) == 2048, "a stream of literals only is 2048 bytes");
    }
    {   /* a prefix: the first 2048 bytes of a stream that names 8192 (a two-frame picture) */
        static uint8_t big[8192], packed[8192 + 1100], got[8192];
        size_t pn;

        for (n = 0; n < sizeof big; n++)
            big[n] = (uint8_t)((n * 7 + n / 64) & 0xFF);
        pn = encode(big, sizeof big, packed);
        CHECK(pn > 0 && companion_lz77(packed, got, 2048) == 0, "a stream that names more than the buffer is refused whole");
        memset(got, 0xAA, sizeof got);
        CHECK(companion_lz77_prefix(packed, got, 2048) == 2048 && memcmp(got, big, 2048) == 0 && got[2048] == 0xAA, "a prefix of it is its first bytes and no more");
        CHECK(companion_lz77_prefix(packed, got, 8192) == 8192 && memcmp(got, big, 8192) == 0, "the whole of it as a prefix");
        CHECK(companion_lz77_prefix(packed, got, 8193) == 0, "a prefix longer than the stream is refused");
        CHECK(companion_lz77_prefix(packed, got, 0) == 0 && companion_lz77_prefix(NULL, got, 4) == 0 && companion_lz77_prefix(packed, NULL, 4) == 0, "a prefix of nothing, NULL");
    }
    if (failures == 0)
        printf("ok\n");
    return failures != 0;
}
