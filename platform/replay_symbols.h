/*
 * replay_symbols.h: pret's functions and variables by name, for the replay
 * scripts (task:FUNC, cb2=FUNC, u8:VAR, fn:VAR) and --trace. The table is generated at
 * build time by tools/replay/symbols.py and linked in, so a replay finds the
 * same names in the Linux executable and in the Switch NRO. Static names
 * are in it too; pret reuses them across files (HandleInputChooseAction is
 * in three battle controllers), so each row has its source file.
 */
#ifndef PLATFORM_REPLAY_SYMBOLS_H
#define PLATFORM_REPLAY_SYMBOLS_H

struct replay_symbol {
    const char *file; /* the source's base name, "battle_controller_player.c" */
    const char *name;
    const void *address;
};

extern const struct replay_symbol replay_symbols[];
extern const unsigned replay_symbol_count;

/* The address of a function or variable by name: "Func" when one source
 * defines it, "file.c:Func" otherwise. NULL when no row or more than one
 * matches. */
const void *replay_symbol_find(const char *name);

/* The name of the function or variable at address, or NULL. */
const char *replay_symbol_name(const void *address);

#endif /* PLATFORM_REPLAY_SYMBOLS_H */
