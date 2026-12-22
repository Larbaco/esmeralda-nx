/*
 * bios_decompress.c: LZ77UnComp (SWI 11h/12h) and RLUnComp (SWI 14h/15h).
 *
 * Stands in for the BIOS's decompressors (GBATEK "BIOS Decompression
 * Functions", https://problemkaputt.de/gbatek.htm#biosdecompressionfunctions),
 * which the game uses for its .lz graphics and tilemaps. The header and the
 * 8- and 16-bit writers are in bios_stream.c; the formats are here, each as
 * GBATEK describes it:
 *
 * LZ77: flag bytes, each followed by eight blocks, the flags MSB first; a
 * 0 block is one literal byte, a 1 block two bytes, length-3 in bits 4-7 of
 * the first, disp in bits 0-3 of the first and all of the second, copying
 * length bytes from dest-disp-1, one at a time so a copy may overlap its
 * own output.
 *
 * Run-length: a flag byte, bit 7 set for a run of (bits 0-6)+3 copies of
 * the next byte, clear for (bits 0-6)+1 literal bytes.
 *
 * Every decoder stops after exactly the header's size, even inside a block,
 * and validates the destination for that size first. Where the hardware would
 * read memory before the output, these return BIOS_ERR_STREAM instead. The
 * stream itself is trusted, as the hardware trusts it (the header gives no
 * input length).
 */
#include "bios.h"
#include "bios_internal.h"
#include "bios_stream.h"

/* LZ77 (GBATEK). */
#define LZ77_BLOCKS_PER_FLAG 8u
#define LZ77_FLAG_COMPRESSED 0x80u
#define LZ77_LENGTH_SHIFT 4u
#define LZ77_MIN_LENGTH 3u
#define LZ77_DISP_HIGH_MASK 0x0Fu

/* Run-length (GBATEK). */
#define RL_FLAG_COMPRESSED 0x80u
#define RL_LENGTH_MASK 0x7Fu
#define RL_MIN_RUN 3u
#define RL_MIN_LITERALS 1u

/* ---- LZ77 ---------------------------------------------------------------- */

static int lz77_copy(struct bios_source *in, struct bios_sink *out)
{
    uint8_t first = bios_source_byte(in);
    uint8_t second = bios_source_byte(in);
    size_t length = ((unsigned)first >> LZ77_LENGTH_SHIFT) + LZ77_MIN_LENGTH;
    size_t distance = ((((unsigned)first & LZ77_DISP_HIGH_MASK) << BIOS_BITS_PER_BYTE) | second) + 1u;
    if (distance > out->position) {
        return BIOS_ERR_STREAM; /* would read before the start of the output */
    }
    for (size_t i = 0; i < length && !bios_sink_full(out); i++) {
        bios_sink_put(out, bios_sink_read_back(out, distance));
    }
    return BIOS_OK;
}

static int lz77_uncomp(const char *function, const void *src, void *dest, enum bios_write_width width)
{
    struct bios_source in;
    struct bios_stream_header header;
    struct bios_sink out;
    int error = bios_stream_open(&in, function, src, BIOS_STREAM_LZ77, &header);
    /* A header that asks for no bytes writes nothing, whatever its type, on
     * the GBA and in mGBA alike. pret's trainer back pics are not compressed
     * (DecompressTrainerBackPic: "Trainer back pics aren't compressed!") and
     * each starts with a zero word, so their LZ77 call is this empty stream
     * at the start of every battle the player's trainer slides into. */
    if (error == BIOS_ERR_HEADER && header.size == 0) {
        error = BIOS_OK;
    }
    if (error == BIOS_OK) {
        error = bios_sink_open(&out, function, dest, header.size, width);
    }
    while (error == BIOS_OK && !bios_sink_full(&out)) {
        uint8_t flags = bios_source_byte(&in);
        for (unsigned block = 0; block < LZ77_BLOCKS_PER_FLAG && error == BIOS_OK && !bios_sink_full(&out); block++) {
            if (((unsigned)flags << block) & LZ77_FLAG_COMPRESSED) {
                error = lz77_copy(&in, &out);
            } else {
                bios_sink_put(&out, bios_source_byte(&in));
            }
        }
    }
    return error;
}

void LZ77UnCompWram(const uint32_t *src, void *dest)
{
    bios_stream_report("LZ77UnCompWram", lz77_uncomp("LZ77UnCompWram", src, dest, BIOS_WRITE_8BIT));
}

void LZ77UnCompVram(const uint32_t *src, void *dest)
{
    bios_stream_report("LZ77UnCompVram", lz77_uncomp("LZ77UnCompVram", src, dest, BIOS_WRITE_16BIT));
}

/* ---- Run-length ---------------------------------------------------------- */

static int rl_uncomp(const char *function, const void *src, void *dest, enum bios_write_width width)
{
    struct bios_source in;
    struct bios_stream_header header;
    struct bios_sink out;
    int error = bios_stream_open(&in, function, src, BIOS_STREAM_RUN_LENGTH, &header);
    if (error == BIOS_OK) {
        error = bios_sink_open(&out, function, dest, header.size, width);
    }
    while (error == BIOS_OK && !bios_sink_full(&out)) {
        uint8_t flag = bios_source_byte(&in);
        bool run = (flag & RL_FLAG_COMPRESSED) != 0;
        size_t length = (flag & RL_LENGTH_MASK) + (run ? RL_MIN_RUN : RL_MIN_LITERALS);
        uint8_t value = run ? bios_source_byte(&in) : 0;
        for (size_t i = 0; i < length && !bios_sink_full(&out); i++) {
            if (!run) {
                value = bios_source_byte(&in);
            }
            bios_sink_put(&out, value);
        }
    }
    return error;
}

void RLUnCompWram(const uint32_t *src, void *dest)
{
    bios_stream_report("RLUnCompWram", rl_uncomp("RLUnCompWram", src, dest, BIOS_WRITE_8BIT));
}

void RLUnCompVram(const uint32_t *src, void *dest)
{
    bios_stream_report("RLUnCompVram", rl_uncomp("RLUnCompVram", src, dest, BIOS_WRITE_16BIT));
}
