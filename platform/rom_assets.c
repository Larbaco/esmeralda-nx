/*
 * rom_assets.c: fills the objects whose bytes the from-ROM build leaves out.
 *
 * With ESMERALDA_ASSETS_FROM_ROM, each INCBIN, INCGFX and .incbin object is
 * zeroed writable storage, and tools/dist/romassets.py puts one entry per
 * file in the section romasset_sites: where the bytes go, and where they are
 * in the ROM (platform/dist/rom_assets.tsv). The linker gathers the entries
 * between __start_ and __stop_romasset_sites; without from-ROM objects the
 * section does not exist and the weak bounds are both NULL.
 */
#include <string.h>

#include "rom_assets.h"

/* tools/dist/romassets.py: 16 bytes, 16-aligned contributions. */
struct romasset_site {
    const void *dst;
    uint32_t rom_offset;
    uint32_t size;
};

extern const struct romasset_site __start_romasset_sites[] __attribute__((weak, visibility("hidden")));
extern const struct romasset_site __stop_romasset_sites[] __attribute__((weak, visibility("hidden")));

/* tools/dist/romsongs.py: tracks followed by an 8-aligned SongHeader.
 * Slots are the offsets of the .word operands in the tracks, never opcodes
 * guessed from the byte stream. Both supported targets are little-endian. */
struct romsong_site {
    uint8_t *dst;
    const void *voice;
    const uint16_t *slots;
    uint32_t offset, voice_offset;
    uint16_t track_size, slot_count, track_count, padding;
};

_Static_assert(sizeof(struct romsong_site) == 40, "romsongs.py site layout");
extern const struct romsong_site __start_romsong_sites[] __attribute__((weak, visibility("hidden")));
extern const struct romsong_site __stop_romsong_sites[] __attribute__((weak, visibility("hidden")));

#define GBA_ROM_BASE 0x08000000u

static uint32_t read_word(const uint8_t *p)
{
    uint32_t value;
    memcpy(&value, p, sizeof(value)); /* a track operand can be unaligned */
    return value;
}

static int fill_song(const struct romsong_site *site, const uint8_t *rom, size_t rom_size)
{
    size_t size = site->track_size + 8u + 4u * site->track_count;
    if (site->offset > rom_size || size > rom_size - site->offset)
        return -1;
    const uint8_t *src = rom + site->offset;
    const uint8_t *header = src + site->track_size;
    if (header[0] != site->track_count || read_word(header + 4) != GBA_ROM_BASE + site->voice_offset)
        return -1;

    uint8_t *tracks = site->dst;
    uint32_t base = GBA_ROM_BASE + site->offset;
    memcpy(tracks, src, site->track_size);
    for (unsigned i = 0; i < site->slot_count; i++) {
        unsigned pos = site->slots[i];
        if (pos + 4 > site->track_size)
            return -1;
        uint32_t target = read_word(src + pos) - base;
        if (target >= site->track_size)
            return -1;
        uint32_t relative = target - pos; /* ReadSlotPtr, including backward jumps */
        memcpy(tracks + pos, &relative, sizeof(relative));
    }

    uint8_t *dst = tracks + ((site->track_size + 7u) & ~7u);
    memcpy(dst, header, 4);
    memcpy(dst + 8, &site->voice, sizeof(site->voice));
    for (unsigned i = 0; i < site->track_count; i++) {
        uint32_t target = read_word(header + 8 + 4 * i) - base;
        if (target >= site->track_size)
            return -1;
        uint8_t *part = tracks + target;
        memcpy(dst + 16 + 8 * i, &part, sizeof(part));
    }
    return (int)size;
}

/* Patch 0110, as in tools/translation/glyphs.py. Latin glyphs are two
 * pairs of 8x8 tiles. A row occupies two bytes in each of two tiles. */
#define LATIN_FONT (1u << 31)

static int add_tildes(uint8_t *dst, size_t size)
{
    static const uint8_t bases[] = {0xbb, 0xd5, 0xc9, 0xe3}; /* A a O o */
    if (size != 512 && size != 512 * 64)
        return -1;
    for (unsigned i = 0; i < 4; i++) {
        if (size == 512) {
            dst[0x2f + i] = dst[bases[i]];
            continue;
        }
        const uint8_t *base = dst + bases[i] * 64;
        const uint8_t *donor = dst + ((i & 1) ? 0x29 : 0x14) * 64; /* ñ Ñ */
        const uint8_t *plain = dst + ((i & 1) ? 0xe2 : 0xc8) * 64; /* n N */
        uint8_t *out = dst + (0x2f + i) * 64;
        for (unsigned y = 0; y < 16; y++) {
            unsigned row = (y / 8) * 32 + (y % 8) * 2;
            int tilde = memcmp(donor + row, plain + row, 2)
                     || memcmp(donor + row + 16, plain + row + 16, 2);
            const uint8_t *src = tilde ? donor : base;
            memcpy(out + row, src + row, 2);
            memcpy(out + row + 16, src + row + 16, 2);
        }
    }
    return 0;
}

int rom_assets_fill(const uint8_t *rom, size_t rom_size, size_t *bytes)
{
    int count = 0;

    *bytes = 0;
    for (const struct romasset_site *site = __start_romasset_sites; site < __stop_romasset_sites; site++) {
        if (site->size == 0)
            continue; /* the linker's padding between two objects' entries */
        uint32_t offset = site->rom_offset & ~LATIN_FONT;
        if (offset > rom_size || site->size > rom_size - offset)
            return -1;
        memcpy((void *)site->dst, rom + offset, site->size);
        if ((site->rom_offset & LATIN_FONT) && add_tildes((void *)site->dst, site->size) < 0)
            return -1;
        *bytes += site->size;
        count++;
    }
    for (const struct romsong_site *site = __start_romsong_sites; site < __stop_romsong_sites; site++) {
        int size = fill_song(site, rom, rom_size);
        if (size < 0)
            return -1;
        *bytes += (size_t)size;
        count++;
    }
    return count;
}
