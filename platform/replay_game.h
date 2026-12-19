/*
 * replay_game.h: what the replay driver (replay.c) reads from pret's game
 * state and how it plays the parts of the game that need judgment: walking
 * to a tile, fighting a battle, getting through an evolution.
 *
 * replay_game.c is the one replay file that includes pret's headers; this
 * interface uses plain C types. Everything here reads the game between
 * frames, from the game's thread (the replay runs in main.c's host_frame).
 * Nothing writes game state: every decision comes out as keys.
 */
#ifndef PLATFORM_REPLAY_GAME_H
#define PLATFORM_REPLAY_GAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* --- facts ---------------------------------------------------------------- */

/* What a fact's argument or value is written as in a script. */
enum rg_kind {
    RG_NONE,   /* no argument */
    RG_NUMBER, /* a number or a pret constant name (MAP_*, FLAG_*, ...) */
    RG_CODE,   /* a function, by symbol name (replay_symbols.h) */
};

struct rg_fact {
    const char *name;
    enum rg_kind arg;
    enum rg_kind value;
    const char *help;
    long (*get)(long arg);
};

/* The fact called name, or NULL. */
const struct rg_fact *rg_fact_find(const char *name);

/* Every fact, for --replay-help; NULL-name terminated. */
extern const struct rg_fact rg_facts[];

/* A script value: a number, a pret constant, a direction (DOWN, UP, LEFT,
 * RIGHT), or for RG_CODE a function. 0, or -1 if it is none of those. */
int rg_parse_value(const char *text, enum rg_kind kind, long *out);

/* The pret constant with this value whose name starts with prefix (the
 * first in the table), or NULL. For the run log: MAP_*, SPECIES_*. */
const char *rg_name_of(const char *prefix, long value);

/* --- the player and the field --------------------------------------------- */

/* gSaveBlock1Ptr->location as mapNum | mapGroup << 8 (pret's MAP_* value),
 * or -1 before the save blocks exist. */
long rg_map(void);

/* The player's tile in map coordinates (pret's map.json and Porymap's),
 * false if there is no player object. */
bool rg_player_pos(int *x, int *y);

/* The overworld is running and takes the player's keys: no script, no
 * fade, no menu. */
bool rg_field_free(void);

/* A battle is running (gMain.inBattle). */
bool rg_in_battle(void);

/* The player is choosing an action in a battle (FIGHT, BAG, ...). */
bool rg_battle_choosing(void);

/* One line about the battle that just started, or the party after one. */
void rg_describe_battle(char *out, size_t size);
void rg_describe_party(char *out, size_t size);

/* --- playing --------------------------------------------------------------- */

/* Keys the driver should send next frame. tap: a press that must be new,
 * so the driver releases the keys for a frame first if they are down. */
struct rg_keys {
    uint16_t keys;
    bool tap;
};

enum rg_walk {
    RG_WALK_ARRIVED, /* on the tile, standing still */
    RG_WALK_STEP,    /* keys hold the next step's direction */
    RG_WALK_NO_PATH, /* nothing reachable now (an NPC in the way, or never) */
    RG_WALK_BUSY,    /* the field is not taking keys: keys are rg_auto's */
};

/* One frame of walking to (x, y) on the current map: a breadth-first path
 * over the map's collision, elevation, ledges, directional blocks and the
 * other objects, recomputed every frame, avoiding warp tiles other than the
 * target; a warp target (a door, stairs, an exit mat) is walked into. When the field is not free (a battle, a trainer's or another
 * script's text) the keys are rg_auto's. */
enum rg_walk rg_walk(int x, int y, struct rg_keys *keys);

/* (x, y) on the current map is a warp tile: walking to it may leave the map. */
bool rg_is_warp(int x, int y);

/* The keys for whatever is on screen when the player is not walking: a
 * battle (the best damaging move; run from a wild battle when the lead's HP
 * is under a quarter), an evolution (let it happen, decline new moves), or
 * text (B, which also answers NO to a question). */
void rg_auto(struct rg_keys *keys);
/* rg_auto that leaves the battle action and move menus to somebody else (the replay verb "messages until COND"). */
void rg_messages(struct rg_keys *keys);

/* Writes the current map as text: collision and features per tile, the
 * objects, warps and triggers. 0, or -1. */
int rg_dump_map(const char *path);

/* Looks up the functions rg_auto tells states apart by. 0, or -1. */
int rg_init(void);

#endif /* PLATFORM_REPLAY_GAME_H */
