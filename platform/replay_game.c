/*
 * replay_game.c: the replay driver's view of pret's game (replay_game.h).
 *
 * Reads pret's own globals through its headers, as save_seam.c does, and
 * answers with keys. The walking and battle rules mirror the game's code
 * they are named after (event_object_movement.c GetCollisionAtCoords,
 * field_player_avatar.c CheckForObjectEventCollision,
 * battle_controller_player.c HandleInputChooseAction/Move), so a path the
 * planner finds is one the game lets the player walk.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "battle.h"
#include "battle_main.h"
#include "event_data.h"
#include "event_object_movement.h"
#include "field_player_avatar.h"
#include "fieldmap.h"
#include "item.h"
#include "item_menu.h"
#include "m4a.h"
#include "main.h"
#include "metatile_behavior.h"
#include "overworld.h"
#include "palette.h"
#include "pokemon.h"
#include "script.h"
#include "task.h"
#include "constants/battle.h"
#include "constants/battle_script_commands.h"
#include "constants/event_object_movement.h"
#include "constants/moves.h"

#include "frame.h"
#include "platform/port_settings.h"
#include "ppu.h"
#include "replay_game.h"
#include "replay_names.h"
#include "replay_symbols.h"

static bool warp_at(int x, int y);

/* pret src/event_object_movement.c (global, not in a header). */
extern bool8 (*const gOppositeDirectionBlockedMetatileFuncs[])(u8);
extern bool8 (*const gDirectionBlockedMetatileFuncs[])(u8);

/* Static functions rg_auto tells states apart by. */
static struct {
    const void *choose_action;  /* battle_controller_player.c */
    const void *choose_move;    /* battle_controller_player.c */
    const void *choose_target;  /* battle_controller_player.c: only the "messages" verb needs it */
    const void *evolution_cb2;  /* evolution_scene.c CB2_EvolutionSceneUpdate */
    const void *evolution_task; /* evolution_scene.c Task_EvolutionScene */
} code;

/* evolution_scene.c's task data and states (enum values in that file). */
#define EVO_TASK_STATE 0
#define EVO_TASK_LEARN_STATE 6
#define EVO_TASK_LEARN_YES_STATE 7
#define EVOSTATE_TRY_LEARN_MOVE 15
#define MVSTATE_HANDLE_YES_NO 4
#define MVSTATE_SHOW_MOVE_SELECT 5

int rg_init(void)
{
    code.choose_action = replay_symbol_find("battle_controller_player.c:HandleInputChooseAction");
    code.choose_move = replay_symbol_find("battle_controller_player.c:HandleInputChooseMove");
    code.choose_target = replay_symbol_find("battle_controller_player.c:HandleInputChooseTarget");
    code.evolution_cb2 = replay_symbol_find("evolution_scene.c:CB2_EvolutionSceneUpdate");
    code.evolution_task = replay_symbol_find("evolution_scene.c:Task_EvolutionScene");
    if (code.choose_action == NULL || code.choose_move == NULL || code.evolution_cb2 == NULL
        || code.evolution_task == NULL) {
        (void)fprintf(stderr, "replay: the battle and evolution functions are not in the symbol table\n");
        return -1;
    }
    return 0;
}

/* --- facts ------------------------------------------------------------------ */

static bool save_blocks_ready(void)
{
    return gSaveBlock1Ptr != NULL && gSaveBlock2Ptr != NULL;
}

long rg_map(void)
{
    if (!save_blocks_ready())
        return -1;
    return gSaveBlock1Ptr->location.mapNum | (gSaveBlock1Ptr->location.mapGroup << 8);
}

static struct ObjectEvent *player_object(void)
{
    struct ObjectEvent *player;

    if (!save_blocks_ready() || gPlayerAvatar.objectEventId >= OBJECT_EVENTS_COUNT)
        return NULL;
    player = &gObjectEvents[gPlayerAvatar.objectEventId];
    return player->active && player->isPlayer ? player : NULL;
}

bool rg_player_pos(int *x, int *y)
{
    const struct ObjectEvent *player = player_object();

    if (player == NULL)
        return false;
    *x = player->currentCoords.x - MAP_OFFSET;
    *y = player->currentCoords.y - MAP_OFFSET;
    return true;
}

bool rg_field_free(void)
{
    return gMain.callback2 == CB2_Overworld && gMain.callback1 == CB1_Overworld && !ArePlayerFieldControlsLocked()
        && !gPaletteFade.active && player_object() != NULL;
}

bool rg_in_battle(void)
{
    return gMain.inBattle;
}

bool rg_battle_choosing(void)
{
    return gMain.inBattle && (const void *)gBattlerControllerFuncs[0] == code.choose_action;
}

static long fact_frame(long arg)
{
    (void)arg;
    return (long)frame_count();
}

static long fact_map(long arg)
{
    (void)arg;
    return rg_map();
}

static long fact_x(long arg)
{
    int x, y;
    (void)arg;
    return rg_player_pos(&x, &y) ? x : -1;
}

static long fact_y(long arg)
{
    int x, y;
    (void)arg;
    return rg_player_pos(&x, &y) ? y : -1;
}

static long fact_facing(long arg)
{
    const struct ObjectEvent *player = player_object();
    (void)arg;
    return player != NULL ? player->facingDirection : 0;
}

static long fact_field(long arg)
{
    (void)arg;
    return rg_field_free();
}

static long fact_locked(long arg)
{
    (void)arg;
    return ArePlayerFieldControlsLocked();
}

static long fact_in_battle(long arg)
{
    (void)arg;
    return gMain.inBattle;
}

static long fact_outcome(long arg)
{
    (void)arg;
    return gBattleOutcome;
}

static long fact_party_count(long arg)
{
    (void)arg;
    return gPlayerPartyCount;
}

static long party_data(long slot, s32 field)
{
    if (slot < 0 || slot >= PARTY_SIZE || slot >= gPlayerPartyCount)
        return 0;
    return (long)GetMonData(&gPlayerParty[slot], field, NULL);
}

static long fact_level(long slot)
{
    return party_data(slot, MON_DATA_LEVEL);
}

static long fact_hp(long slot)
{
    return party_data(slot, MON_DATA_HP);
}

static long fact_max_hp(long slot)
{
    return party_data(slot, MON_DATA_MAX_HP);
}

static long fact_hp_pct(long slot)
{
    long max = fact_max_hp(slot);
    return max > 0 ? fact_hp(slot) * 100 / max : 0;
}

static long fact_battle_choosing(long arg)
{
    (void)arg;
    return rg_battle_choosing();
}

static long fact_species(long slot)
{
    return party_data(slot, MON_DATA_SPECIES);
}

static long fact_knows(long move)
{
    long count = 0;

    for (int slot = 0; slot < gPlayerPartyCount && slot < PARTY_SIZE; slot++) {
        for (int i = 0; i < MAX_MON_MOVES; i++)
            count += party_data(slot, MON_DATA_MOVE1 + i) == move;
    }
    return count;
}

static long fact_flag(long id)
{
    if (!save_blocks_ready() || id < 0 || id > 0xFFFF)
        return 0;
    return FlagGet((u16)id);
}

static long fact_var(long id)
{
    if (!save_blocks_ready() || id < 0 || id > 0xFFFF)
        return 0;
    return VarGet((u16)id);
}

static long fact_bag(long item)
{
    if (!save_blocks_ready() || item <= ITEM_NONE || item >= ITEMS_COUNT)
        return 0;
    return CountTotalItemQuantityInBag((u16)item);
}

static long fact_bag_pocket(long arg)
{
    (void)arg;
    return gBagPosition.pocket;
}

static long fact_cb2(long arg)
{
    (void)arg;
    return (long)(uintptr_t)gMain.callback2;
}

static long fact_task(long func)
{
    for (unsigned i = 0; i < NUM_TASKS; i++) {
        if (gTasks[i].isActive && (long)(uintptr_t)gTasks[i].func == func)
            return 1;
    }
    return 0;
}

static long fact_u8(long address)
{
    return *(const u8 *)(uintptr_t)address;
}

static long fact_u16(long address)
{
    return *(const u16 *)(uintptr_t)address;
}

static bool player_plays(const struct MusicPlayerInfo *player)
{
    return (player->status & MUSICPLAYER_STATUS_TRACK) && !(player->status & MUSICPLAYER_STATUS_PAUSE);
}

static long fact_bgm_paused(long arg)
{
    (void)arg;
    return (gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_PAUSE) != 0;
}

static long fact_se2_playing(long arg)
{
    (void)arg;
    return player_plays(&gMPlayInfo_SE2);
}

static long fact_fn(long address)
{
    return (long)(uintptr_t)*(void (*const *)(void))(uintptr_t)address;
}

static long fact_fade(long arg)
{
    (void)arg;
    return gPaletteFade.active;
}

static long fact_foe_species(long arg)
{
    (void)arg;
    return gMain.inBattle ? gBattleMons[1].species : 0;
}

static long fact_foe_hp(long arg)
{
    (void)arg;
    return gMain.inBattle ? gBattleMons[1].hp : 0;
}

static long fact_setting(long setting)
{
    return PlatformSettingGet((int)setting);
}

static long fact_wide(long arg)
{
    (void)arg;
    return ppu_line_width() == PPU_VIEW_WIDTH;
}

const struct rg_fact rg_facts[] = {
    {"frame", RG_NONE, RG_NUMBER, "frames run since power-on", fact_frame},
    {"map", RG_NONE, RG_NUMBER, "the current map, a MAP_* constant", fact_map},
    {"x", RG_NONE, RG_NUMBER, "the player's tile, map coordinates", fact_x},
    {"y", RG_NONE, RG_NUMBER, "the player's tile, map coordinates", fact_y},
    {"facing", RG_NONE, RG_NUMBER, "the player's facing: DOWN, UP, LEFT, RIGHT", fact_facing},
    {"field", RG_NONE, RG_NUMBER, "1 when the overworld takes the player's keys", fact_field},
    {"locked", RG_NONE, RG_NUMBER, "1 while the field controls are locked (a script)", fact_locked},
    {"in_battle", RG_NONE, RG_NUMBER, "1 during a battle", fact_in_battle},
    {"outcome", RG_NONE, RG_NUMBER, "the last battle's B_OUTCOME_*", fact_outcome},
    {"party_count", RG_NONE, RG_NUMBER, "Pokemon in the party", fact_party_count},
    {"level", RG_NUMBER, RG_NUMBER, "level:SLOT, a party Pokemon's level", fact_level},
    {"hp", RG_NUMBER, RG_NUMBER, "hp:SLOT", fact_hp},
    {"max_hp", RG_NUMBER, RG_NUMBER, "max_hp:SLOT", fact_max_hp},
    {"hp_pct", RG_NUMBER, RG_NUMBER, "hp_pct:SLOT, HP as a percentage of the maximum", fact_hp_pct},
    {"choosing", RG_NONE, RG_NUMBER, "1 while the player picks a battle action", fact_battle_choosing},
    {"species", RG_NUMBER, RG_NUMBER, "species:SLOT, a SPECIES_* constant", fact_species},
    {"knows", RG_NUMBER, RG_NUMBER, "knows:MOVE_*, how many party Pokemon know the move", fact_knows},
    {"flag", RG_NUMBER, RG_NUMBER, "flag:FLAG_*, 0 or 1", fact_flag},
    {"var", RG_NUMBER, RG_NUMBER, "var:VAR_*", fact_var},
    {"bag", RG_NUMBER, RG_NUMBER, "bag:ITEM_*, how many the bag holds", fact_bag},
    {"bag_pocket", RG_NONE, RG_NUMBER, "the bag's open pocket: 0 items, 1 balls, 2 TMs, 3 berries, 4 key items", fact_bag_pocket},
    {"cb2", RG_NONE, RG_CODE, "gMain.callback2, compared with a function name", fact_cb2},
    {"task", RG_CODE, RG_NUMBER, "task:FUNCTION, 1 while a task runs it", fact_task},
    {"u8", RG_CODE, RG_NUMBER, "u8:VARIABLE, a byte variable of the game by symbol (file.c:name if static)",
     fact_u8},
    {"u16", RG_CODE, RG_NUMBER, "u16:VARIABLE, a 16-bit variable of the game by symbol (file.c:name if static)",
     fact_u16},
    {"bgm_paused", RG_NONE, RG_NUMBER, "1 while the BGM player is paused, as for a fanfare", fact_bgm_paused},
    {"se2_playing", RG_NONE, RG_NUMBER, "1 while the SE2 player, the fanfares' (and some sound effects'), plays",
     fact_se2_playing},
    {"fn", RG_CODE, RG_CODE, "fn:VARIABLE, a function pointer variable, compared with a function name", fact_fn},
    {"fade", RG_NONE, RG_NUMBER, "1 while a palette fade runs", fact_fade},
    {"foe_species", RG_NONE, RG_NUMBER, "the opposing Pokemon in a battle", fact_foe_species},
    {"foe_hp", RG_NONE, RG_NUMBER, "its HP", fact_foe_hp},
    {"setting", RG_NUMBER, RG_NUMBER, "setting:PORT_SETTING_*, a port setting's value (PORT_SCREEN_*, ...)",
     fact_setting},
    {"wide", RG_NONE, RG_NUMBER, "1 while frames are 284 wide (widescreen on), 0 at 240", fact_wide},
    {NULL, RG_NONE, RG_NONE, NULL, NULL},
};

const struct rg_fact *rg_fact_find(const char *name)
{
    for (const struct rg_fact *f = rg_facts; f->name != NULL; f++) {
        if (strcmp(f->name, name) == 0)
            return f;
    }
    return NULL;
}

int rg_parse_value(const char *text, enum rg_kind kind, long *out)
{
    static const struct {
        const char *name;
        long value;
    } directions[] = {{"DOWN", DIR_SOUTH}, {"UP", DIR_NORTH}, {"LEFT", DIR_WEST}, {"RIGHT", DIR_EAST}};
    char *end;

    if (kind == RG_CODE) {
        const void *address = replay_symbol_find(text);
        *out = (long)(uintptr_t)address;
        return address != NULL ? 0 : -1;
    }
    *out = strtol(text, &end, 0);
    if (end != text && *end == '\0')
        return 0;
    for (unsigned i = 0; i < sizeof directions / sizeof directions[0]; i++) {
        if (strcmp(text, directions[i].name) == 0) {
            *out = directions[i].value;
            return 0;
        }
    }
    for (unsigned i = 0; i < replay_name_count; i++) {
        if (strcmp(text, replay_names[i].name) == 0) {
            *out = replay_names[i].value;
            return 0;
        }
    }
    return -1;
}

const char *rg_name_of(const char *prefix, long value)
{
    size_t length = strlen(prefix);

    for (unsigned i = 0; i < replay_name_count; i++) {
        if (replay_names[i].value == value && strncmp(replay_names[i].name, prefix, length) == 0)
            return replay_names[i].name;
    }
    return NULL;
}

static const char *species_name(long species)
{
    const char *name = rg_name_of("SPECIES_", species);
    return name != NULL ? name + strlen("SPECIES_") : "?";
}

void rg_describe_battle(char *out, size_t size)
{
    (void)snprintf(out, size, "%s %s L%u vs %s L%u hp %u/%u",
                   (gBattleTypeFlags & BATTLE_TYPE_TRAINER) ? "trainer" : "wild", species_name(gBattleMons[1].species),
                   gBattleMons[1].level, species_name(gBattleMons[0].species), gBattleMons[0].level, gBattleMons[0].hp,
                   gBattleMons[0].maxHP);
}

void rg_describe_party(char *out, size_t size)
{
    size_t used = 0;

    out[0] = '\0';
    for (long slot = 0; slot < gPlayerPartyCount && used < size; slot++) {
        int n = snprintf(out + used, size - used, "%s%s L%ld hp %ld/%ld", slot ? ", " : "",
                         species_name(fact_species(slot)), fact_level(slot), fact_hp(slot), fact_max_hp(slot));
        if (n < 0)
            break;
        used += (size_t)n;
    }
}

/* --- walking ------------------------------------------------------------------ */

/* The largest map layout (pret's maps are at most 255 tiles a side). */
#define MAX_SIDE 256
#define ELEVATIONS 16

static const s8 kStep[5][2] = {{0, 0}, {0, 1}, {0, -1}, {-1, 0}, {1, 0}}; /* DIR_SOUTH..DIR_EAST */
static const u16 kDirKey[5] = {0, DPAD_DOWN, DPAD_UP, DPAD_LEFT, DPAD_RIGHT};

struct grid {
    int width, height;
};

static bool in_map(const struct grid *g, int x, int y)
{
    return x >= 0 && y >= 0 && x < g->width && y < g->height;
}

/* event_object_movement.c AreElevationsCompatible and DoesObjectCollideWithObjectAt. */
static bool object_at(int gx, int gy, u8 elevation, const struct ObjectEvent *self)
{
    for (unsigned i = 0; i < OBJECT_EVENTS_COUNT; i++) {
        const struct ObjectEvent *o = &gObjectEvents[i];
        if (!o->active || o == self)
            continue;
        if ((o->currentCoords.x == gx && o->currentCoords.y == gy)
            || (o->previousCoords.x == gx && o->previousCoords.y == gy)) {
            if (elevation == ELEVATION_TRANSITION || o->currentElevation == ELEVATION_TRANSITION
                || elevation == o->currentElevation)
                return true;
        }
    }
    return false;
}

bool rg_is_warp(int x, int y)
{
    return warp_at(x, y);
}

static bool warp_at(int x, int y)
{
    const struct MapEvents *events = gMapHeader.events;

    for (unsigned i = 0; events != NULL && i < events->warpCount; i++) {
        if (events->warps[i].x == x && events->warps[i].y == y)
            return true;
    }
    return false;
}

/* event_object_movement.c IsElevationMismatchAt. */
static bool elevation_mismatch(u8 elevation, int gx, int gy)
{
    u8 tile = MapGridGetElevationAt(gx, gy);

    if (elevation == ELEVATION_TRANSITION || tile == ELEVATION_TRANSITION || tile == ELEVATION_MULTI_LEVEL)
        return false;
    return tile != elevation;
}

/* event_object_movement.c ObjectEventUpdateElevation, for a step from
 * (fx, fy) to (tx, ty) (grid coordinates). */
static u8 elevation_after(u8 elevation, int fx, int fy, int tx, int ty)
{
    u8 to = MapGridGetElevationAt(tx, ty), from = MapGridGetElevationAt(fx, fy);

    if (to == ELEVATION_MULTI_LEVEL || from == ELEVATION_MULTI_LEVEL)
        return elevation;
    return to;
}

/* Where a step from (x, y) (map coordinates) in direction dir lands, or
 * false if the game would refuse it. */
static bool try_step(const struct grid *g, const struct ObjectEvent *player, int x, int y, u8 elevation, u8 dir,
                     int target_x, int target_y, int *out_x, int *out_y, u8 *out_elevation)
{
    int nx = x + kStep[dir][0], ny = y + kStep[dir][1];
    int gx = x + MAP_OFFSET, gy = y + MAP_OFFSET, ngx = nx + MAP_OFFSET, ngy = ny + MAP_OFFSET;

    if (!in_map(g, nx, ny))
        return false;
    /* field_player_avatar.c CheckForObjectEventCollision: a ledge comes first. */
    if (GetLedgeJumpDirection(ngx, ngy, dir) != DIR_NONE) {
        int lx = nx + kStep[dir][0], ly = ny + kStep[dir][1];
        if (!in_map(g, lx, ly) || MapGridGetCollisionAt(lx + MAP_OFFSET, ly + MAP_OFFSET)
            || object_at(lx + MAP_OFFSET, ly + MAP_OFFSET, elevation, player))
            return false;
        *out_x = lx;
        *out_y = ly;
        *out_elevation = elevation_after(elevation, gx, gy, lx + MAP_OFFSET, ly + MAP_OFFSET);
        return true;
    }
    /* A warp target is entered whatever its tile says: a door is a wall
     * that warps when the player walks into it (field_control_avatar.c
     * TryDoorWarp). */
    if (nx == target_x && ny == target_y && warp_at(nx, ny)) {
        *out_x = nx;
        *out_y = ny;
        *out_elevation = elevation;
        return true;
    }
    if (MapGridGetCollisionAt(ngx, ngy)
        || gOppositeDirectionBlockedMetatileFuncs[dir - 1](MapGridGetMetatileBehaviorAt(gx, gy))
        || gDirectionBlockedMetatileFuncs[dir - 1](MapGridGetMetatileBehaviorAt(ngx, ngy))
        || elevation_mismatch(elevation, ngx, ngy) || object_at(ngx, ngy, elevation, player))
        return false;
    if (warp_at(nx, ny))
        return false;
    *out_x = nx;
    *out_y = ny;
    *out_elevation = elevation_after(elevation, gx, gy, ngx, ngy);
    return true;
}

/* Breadth-first over (x, y, elevation); the first step of a shortest path to
 * (tx, ty), or DIR_NONE. Directions are tried in pret's DIR_* order, so the
 * path is the same on every host. */
static u8 first_step(const struct ObjectEvent *player, int tx, int ty)
{
    static u8 first[MAX_SIDE * MAX_SIDE * ELEVATIONS];
    static u32 queue[MAX_SIDE * MAX_SIDE * ELEVATIONS];
    struct grid g = {gMapHeader.mapLayout->width, gMapHeader.mapLayout->height};
    size_t head = 0, tail = 0;
    int sx = player->currentCoords.x - MAP_OFFSET, sy = player->currentCoords.y - MAP_OFFSET;

    if (g.width > MAX_SIDE || g.height > MAX_SIDE || !in_map(&g, sx, sy) || !in_map(&g, tx, ty))
        return DIR_NONE;
    memset(first, 0xFF, (size_t)g.width * (size_t)g.height * ELEVATIONS);
#define STATE(x, y, e) (((u32)(y) * (u32)g.width + (u32)(x)) * ELEVATIONS + (e))
    first[STATE(sx, sy, player->currentElevation)] = DIR_NONE;
    queue[tail++] = STATE(sx, sy, player->currentElevation);
    while (head < tail) {
        u32 s = queue[head++];
        int e = (int)(s % ELEVATIONS), x = (int)(s / ELEVATIONS % (u32)g.width),
            y = (int)(s / ELEVATIONS / (u32)g.width);
        if (x == tx && y == ty)
            return first[s];
        for (u8 dir = DIR_SOUTH; dir <= DIR_EAST; dir++) {
            int nx, ny;
            u8 ne;
            if (!try_step(&g, player, x, y, (u8)e, dir, tx, ty, &nx, &ny, &ne))
                continue;
            u32 n = STATE(nx, ny, ne);
            if (first[n] != 0xFF)
                continue;
            first[n] = first[s] == DIR_NONE ? dir : first[s];
            queue[tail++] = n;
        }
    }
#undef STATE
    return DIR_NONE;
}

enum rg_walk rg_walk(int x, int y, struct rg_keys *keys)
{
    const struct ObjectEvent *player = player_object();
    u8 dir;

    keys->keys = 0;
    keys->tap = false;
    if (!rg_field_free()) {
        rg_auto(keys);
        return RG_WALK_BUSY;
    }
    if (player->currentCoords.x - MAP_OFFSET == x && player->currentCoords.y - MAP_OFFSET == y)
        return gPlayerAvatar.tileTransitionState == T_NOT_MOVING ? RG_WALK_ARRIVED : RG_WALK_STEP;
    dir = first_step(player, x, y);
    if (dir == DIR_NONE)
        return RG_WALK_NO_PATH;
    keys->keys = kDirKey[dir];
    return RG_WALK_STEP;
}

/* --- battles, evolutions, text --------------------------------------------- */

static u8 type_multiplier(u8 move_type, u8 defender_type)
{
    for (unsigned i = 0; gTypeEffectiveness[i] != TYPE_ENDTABLE; i += 3) {
        if (gTypeEffectiveness[i] == TYPE_FORESIGHT)
            continue;
        if (gTypeEffectiveness[i] == move_type && gTypeEffectiveness[i + 1] == defender_type)
            return gTypeEffectiveness[i + 2];
    }
    return TYPE_MUL_NORMAL;
}

/* The move slot with the most expected damage against battler 1: power,
 * same-type bonus, type effectiveness and accuracy; ties go to the lower
 * slot. Slot 0 when nothing damages (the game picks Struggle without PP). */
static u8 best_move(void)
{
    const struct BattlePokemon *me = &gBattleMons[0], *foe = &gBattleMons[1];
    u32 best_score = 0;
    u8 best = 0;

    for (u8 slot = 0; slot < MAX_MON_MOVES; slot++) {
        const struct BattleMove *move = &gBattleMoves[me->moves[slot]];
        if (me->moves[slot] == MOVE_NONE || me->pp[slot] == 0 || move->power <= 1)
            continue;
        u32 score = move->power * 10u;
        if (move->type == me->types[0] || move->type == me->types[1])
            score = score * 3 / 2;
        score = score * type_multiplier(move->type, foe->types[0]) / 10;
        if (foe->types[1] != foe->types[0])
            score = score * type_multiplier(move->type, foe->types[1]) / 10;
        score = score * (move->accuracy != 0 ? move->accuracy : 100) / 100;
        if (score > best_score) {
            best_score = score;
            best = slot;
        }
    }
    return best;
}

/* Menus laid out 2x2 (0 1 / 2 3): the key that moves the cursor one step
 * toward target, A on it. */
static u16 toward(u8 cursor, u8 target)
{
    if (cursor == target)
        return A_BUTTON;
    if ((cursor & 1) != (target & 1))
        return (target & 1) ? DPAD_RIGHT : DPAD_LEFT;
    return (target & 2) ? DPAD_DOWN : DPAD_UP;
}

static bool should_run(void)
{
    return !(gBattleTypeFlags & BATTLE_TYPE_TRAINER) && gBattleMons[0].hp * 4 < gBattleMons[0].maxHP;
}

static bool leave_menus;

static u16 battle_keys(void)
{
    void (*controller)(void) = gBattlerControllerFuncs[0];

    if (leave_menus) { /* the player's menus, of either of the two battlers of a double battle, are somebody else's */
        for (u8 b = 0; b < MAX_BATTLERS_COUNT; b += 2) {
            const void *f = (const void *)gBattlerControllerFuncs[b];

            if (f != NULL && (f == code.choose_action || f == code.choose_move || f == code.choose_target))
                return 0; /* the companion app's phone (tests/companion/ctl_proto.py) */
        }
    }
    if ((const void *)controller == code.choose_action)
        return toward(gActionSelectionCursor[0], should_run() ? 3 : 0);
    if ((const void *)controller == code.choose_move)
        return toward(gMoveSelectionCursor[0], best_move());
    if (gBattlescriptCurrInstr != NULL && gBattlescriptCurrInstr[0] == B_SCR_OP_YESNOBOXLEARNMOVE)
        return B_BUTTON; /* "Delete a move to make room?" NO */
    if (gBattlescriptCurrInstr != NULL && gBattlescriptCurrInstr[0] == B_SCR_OP_YESNOBOXSTOPLEARNINGMOVE)
        return A_BUTTON; /* "Stop learning it?" YES */
    return A_BUTTON;
}

static u16 evolution_keys(void)
{
    for (unsigned i = 0; i < NUM_TASKS; i++) {
        const struct Task *t = &gTasks[i];
        if (!t->isActive || (const void *)t->func != code.evolution_task)
            continue;
        if (t->data[EVO_TASK_STATE] == EVOSTATE_TRY_LEARN_MOVE
            && t->data[EVO_TASK_LEARN_STATE] == MVSTATE_HANDLE_YES_NO)
            return t->data[EVO_TASK_LEARN_YES_STATE] == MVSTATE_SHOW_MOVE_SELECT ? B_BUTTON : A_BUTTON;
    }
    return A_BUTTON; /* B would stop the evolution */
}

/* rg_auto without the battle menus: the text, the prompts and the evolutions only. A person at the phone chooses; a
 * person at the console advances the messages. */
void rg_messages(struct rg_keys *keys)
{
    leave_menus = true;
    rg_auto(keys);
    leave_menus = false;
}

void rg_auto(struct rg_keys *keys)
{
    keys->tap = true;
    if ((const void *)gMain.callback2 == code.evolution_cb2)
        keys->keys = evolution_keys();
    else if (gMain.inBattle)
        keys->keys = battle_keys();
    else if (gPaletteFade.active)
        keys->keys = 0;
    else
        keys->keys = B_BUTTON;
}

/* --- the map as text --------------------------------------------------------- */

static char tile_char(int x, int y, int px, int py)
{
    int gx = x + MAP_OFFSET, gy = y + MAP_OFFSET;
    u32 behavior = (u32)MapGridGetMetatileBehaviorAt(gx, gy);

    if (x == px && y == py)
        return '@';
    if (warp_at(x, y))
        return 'W';
    for (unsigned i = 0; i < OBJECT_EVENTS_COUNT; i++) {
        if (gObjectEvents[i].active && !gObjectEvents[i].isPlayer && gObjectEvents[i].currentCoords.x == gx
            && gObjectEvents[i].currentCoords.y == gy)
            return 'o';
    }
    if (MetatileBehavior_IsJumpSouth(behavior))
        return 'v';
    if (MetatileBehavior_IsJumpNorth(behavior))
        return '^';
    if (MetatileBehavior_IsJumpWest(behavior))
        return '<';
    if (MetatileBehavior_IsJumpEast(behavior))
        return '>';
    if (MapGridGetCollisionAt(gx, gy))
        return '#';
    if (MetatileBehavior_IsSurfableWaterOrUnderwater(behavior))
        return '~';
    if (MetatileBehavior_IsTallGrass(behavior))
        return '"';
    return '.';
}

int rg_dump_map(const char *path)
{
    const struct MapEvents *events = gMapHeader.events;
    int width = gMapHeader.mapLayout->width, height = gMapHeader.mapLayout->height, px = -1, py = -1;
    const char *map = rg_name_of("MAP_", rg_map());
    FILE *f = fopen(path, "w");

    if (f == NULL)
        return -1;
    (void)rg_player_pos(&px, &py);
    (void)fprintf(f, "%s %dx%d, player @ (%d,%d)\n", map != NULL ? map : "?", width, height, px, py);
    (void)fprintf(f, "# wall  . floor  \" grass  ~ water  v^<> ledge  W warp  o object  @ player\n    ");
    for (int x = 0; x < width; x++)
        (void)fputc('0' + x % 10, f);
    (void)fputc('\n', f);
    for (int y = 0; y < height; y++) {
        (void)fprintf(f, "%3d ", y);
        for (int x = 0; x < width; x++)
            (void)fputc(tile_char(x, y, px, py), f);
        (void)fprintf(f, "  ");
        for (int x = 0; x < width; x++)
            (void)fputc("0123456789ABCDEF"[MapGridGetElevationAt(x + MAP_OFFSET, y + MAP_OFFSET) & 15], f);
        (void)fputc('\n', f);
    }
    for (unsigned i = 0; events != NULL && i < events->warpCount; i++) {
        const struct WarpEvent *w = &events->warps[i];
        const char *to = rg_name_of("MAP_", w->mapNum | (w->mapGroup << 8));
        (void)fprintf(f, "warp %u (%d,%d) -> %s warp %u\n", i, w->x, w->y, to != NULL ? to : "?", w->warpId);
    }
    for (unsigned i = 0; events != NULL && i < events->coordEventCount; i++) {
        const struct CoordEvent *c = &events->coordEvents[i];
        (void)fprintf(f, "trigger (%d,%d) when var 0x%04X = %u\n", c->x, c->y, c->trigger, c->index);
    }
    for (unsigned i = 0; i < OBJECT_EVENTS_COUNT; i++) {
        const struct ObjectEvent *o = &gObjectEvents[i];
        if (o->active && !o->isPlayer)
            (void)fprintf(f, "object local %u gfx %u (%d,%d) elevation %u%s\n", o->localId, o->graphicsId,
                          o->currentCoords.x - MAP_OFFSET, o->currentCoords.y - MAP_OFFSET, o->currentElevation,
                          o->trainerType ? " trainer" : "");
    }
    return fclose(f) == 0 ? 0 : -1;
}
