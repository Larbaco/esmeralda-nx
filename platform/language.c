/* The game thread owns this index. Reading the setting and hashing a
 * source address once per string never touches the glyph loop. */
#include <stdint.h>
#include <stddef.h>
#include "platform/language.h"

struct TranslationTable {
    const struct PortTranslation *rows;
    size_t count;
};

#include "platform/ptbr.inc"

enum { slots = 1u << HASH_BITS };
static const struct PortTranslation *index_by_address[slots];
static int ready;

static unsigned bucket(const unsigned char *address)
{
    return ((uintptr_t)address * UINT64_C(0x9e3779b97f4a7c15)) >> (64 - HASH_BITS);
}

static void add_table(const struct PortTranslation *rows, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        unsigned slot = bucket(rows[i].en);
        while (index_by_address[slot] && index_by_address[slot]->en != rows[i].en)
            slot = (slot + 1) & (slots - 1);
        index_by_address[slot] = &rows[i];
    }
}

const unsigned char *PortText(const unsigned char *source)
{
    if (!PortLanguageIsPtBr())
        return source;
    if (!ready) {
        for (size_t i = 0; i < sizeof tables / sizeof tables[0]; i++)
            add_table(tables[i].rows, tables[i].count);
        ready = 1;
    }
    unsigned slot = bucket(source);
    while (index_by_address[slot]) {
        if (index_by_address[slot]->en == source)
            return index_by_address[slot]->pt;
        slot = (slot + 1) & (slots - 1);
    }
    return source;
}
