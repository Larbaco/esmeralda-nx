/* Host-only entry point for catalog.py. Use the game's real linked addresses,
 * setting and lookup code in both builds without starting the game. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rom_assets.h"
#include "settings.h"
#include "platform/language.h"
#include "constants/characters.h"
#include "constants/global.h"
#include "pokemon_size_record.h"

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

extern void SetSaveBlocksPointers(uint16_t offset);
extern unsigned char gStringVar3[];

/* The initial size hash gives both species their Dex height of 50 cm.
 * Read the same records across language switches, without a save file. */
static void check_size_records(void)
{
    static const unsigned char inches[] = {CHAR_1, CHAR_9, CHAR_PERIOD, CHAR_6, EOS};
    static const unsigned char cm[] = {CHAR_5, CHAR_0, CHAR_COMMA, CHAR_0, EOS};
    SetSaveBlocksPointers(0);
    InitSeedotSizeRecord();
    InitLotadSizeRecord();
    for (int i = 0; i < 3; i++) {
        settings_override(PORT_SETTING_LANGUAGE, i == 1 ? PORT_LANGUAGE_PT_BR : PORT_LANGUAGE_EN);
        const unsigned char *expected = i == 1 ? cm : inches;
        GetSeedotSizeRecordInfo();
        assert(!memcmp(gStringVar3, expected, sizeof cm));
        GetLotadSizeRecordInfo();
        assert(!memcmp(gStringVar3, expected, sizeof cm));
    }
    fprintf(stderr, "catalog: SEEDOT and LOTAD 19.6 in -> 50,0 cm -> 19.6 in\n");
}

extern void FormatBlenderBerryName(unsigned char *dest, const unsigned char *name, unsigned char language);

static void check_blender_results(void)
{
    static const unsigned char berry[] = {CHAR_C, CHAR_H, CHAR_E, CHAR_R, CHAR_I, EOS};
    static const unsigned char en[] = {
        CHAR_C, CHAR_H, CHAR_E, CHAR_R, CHAR_I, CHAR_SPACE,
        CHAR_B, CHAR_E, CHAR_R, CHAR_R, CHAR_Y, EOS
    };
    static const unsigned char pt[] = {
        CHAR_F, CHAR_R, CHAR_U, CHAR_T, CHAR_A, CHAR_SPACE,
        CHAR_C, CHAR_H, CHAR_E, CHAR_R, CHAR_I, EOS
    };
    unsigned char result[100];
    for (int i = 0; i < 3; i++) {
        settings_override(PORT_SETTING_LANGUAGE, i == 1 ? PORT_LANGUAGE_PT_BR : PORT_LANGUAGE_EN);
        FormatBlenderBerryName(result, berry, LANGUAGE_ENGLISH);
        assert(!memcmp(result, i == 1 ? pt : en, sizeof en));
    }
    fprintf(stderr, "catalog: CHERI BERRY -> FRUTA CHERI -> CHERI BERRY\n");
}

int __wrap_main(void)
{
    static unsigned char rom[16 << 20];
    size_t copied, count = 0;
    assert(fread(rom, 1, sizeof rom, stdin) == sizeof rom);
    int loaded = rom_assets_fill(rom, sizeof rom, &copied);
    assert(loaded >= 0);
    check_size_records();
    check_blender_results();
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
