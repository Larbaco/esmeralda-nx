/* Host-only entry point for catalog.py. Use the game's real linked addresses,
 * setting and lookup code in both builds without starting the game. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rom_assets.h"
#include "settings.h"
#include "platform/language.h"

struct TranslationTable {
    const struct PortTranslation *rows;
    size_t count;
};
#include "platform/ptbr.inc"

struct site {
    const void *dst;
    uint32_t offset, size;
};
extern const struct site __start_romasset_sites[] __attribute__((weak));
extern const struct site __stop_romasset_sites[] __attribute__((weak));

static void emit(const unsigned char *text)
{
    const unsigned char *end = memchr(text, 0xff, 4096);
    assert(end);
    size_t size = end + 1 - text;
    assert(fwrite(text, 1, size, stdout) == size);
}

int __wrap_main(void)
{
    static unsigned char rom[16 << 20];
    size_t copied, count = 0;
    assert(fread(rom, 1, sizeof rom, stdin) == sizeof rom);
    int loaded = rom_assets_fill(rom, sizeof rom, &copied);
    assert(loaded >= 0);
    for (size_t i = 0; i < sizeof tables / sizeof *tables; i++) {
        for (size_t j = 0; j < tables[i].count; j++) {
            const struct PortTranslation *r = tables[i].rows + j;
            if (loaded) {
                const struct site *p = __start_romasset_sites;
                while (p < __stop_romasset_sites && p->dst != r->en)
                    p++;
                assert(p < __stop_romasset_sites);
                assert(memcmp(r->en, rom + p->offset, p->size) == 0);
            }
            settings_override(PORT_SETTING_LANGUAGE, PORT_LANGUAGE_EN);
            assert(PortText(r->en) == r->en);
            emit(r->en);
            settings_override(PORT_SETTING_LANGUAGE, PORT_LANGUAGE_PT_BR);
            const unsigned char *pt = PortText(r->en);
            assert(pt != r->en && PortText(pt) == pt);
            const unsigned char *end = memchr(r->pt, 0xff, 4096);
            assert(end && !memcmp(pt, r->pt, end + 1 - r->pt));
            emit(pt);
            settings_override(PORT_SETTING_LANGUAGE, PORT_LANGUAGE_EN);
            assert(PortText(r->en) == r->en);
            count++;
        }
    }
    fprintf(stderr, "catalog: %zu EN -> PT-BR -> EN rows, %d assets loaded\n", count, loaded);
    return !count;
}
