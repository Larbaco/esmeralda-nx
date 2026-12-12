/*
 * replay_names.h: pret's constant names and values, for the replay scripts
 * (MAP_*, FLAG_*, VAR_*, SPECIES_*, MOVE_*, ITEM_*, B_OUTCOME_*). The table
 * is generated at build time by tools/replay/gen_names.py.
 */
#ifndef PLATFORM_REPLAY_NAMES_H
#define PLATFORM_REPLAY_NAMES_H

struct replay_name {
    const char *name;
    long value;
};

extern const struct replay_name replay_names[];
extern const unsigned replay_name_count;

#endif /* PLATFORM_REPLAY_NAMES_H */
