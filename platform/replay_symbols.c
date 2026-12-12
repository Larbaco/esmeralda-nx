/*
 * replay_symbols.c: lookups in the linked symbol table (replay_symbols.h).
 */
#include <string.h>

#include "replay_symbols.h"

const void *replay_symbol_find(const char *name)
{
    const char *colon = strchr(name, ':');
    const void *found = NULL;
    unsigned matches = 0;

    for (unsigned i = 0; i < replay_symbol_count; i++) {
        const struct replay_symbol *s = &replay_symbols[i];
        if (colon != NULL) {
            if (strcmp(s->name, colon + 1) != 0 || strncmp(s->file, name, (size_t)(colon - name)) != 0
                || s->file[colon - name] != '\0')
                continue;
        } else if (strcmp(s->name, name) != 0) {
            continue;
        }
        if (found != s->address)
            matches++;
        found = s->address;
    }
    return matches == 1 ? found : NULL;
}

const char *replay_symbol_name(const void *address)
{
    static const struct replay_symbol *last; /* --trace asks every frame */

    if (last != NULL && last->address == address)
        return last->name;
    for (unsigned i = 0; i < replay_symbol_count; i++) {
        if (replay_symbols[i].address == address) {
            last = &replay_symbols[i];
            return last->name;
        }
    }
    return NULL;
}
