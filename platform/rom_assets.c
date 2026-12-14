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

int rom_assets_fill(const uint8_t *rom, size_t rom_size, size_t *bytes)
{
    int count = 0;

    *bytes = 0;
    for (const struct romasset_site *site = __start_romasset_sites; site < __stop_romasset_sites; site++) {
        if (site->size == 0)
            continue; /* the linker's padding between two objects' entries */
        if (site->rom_offset > rom_size || site->size > rom_size - site->rom_offset)
            return -1;
        memcpy((void *)site->dst, rom + site->rom_offset, site->size);
        *bytes += site->size;
        count++;
    }
    return count;
}
