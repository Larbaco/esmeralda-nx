/*
 * companion_state.c: the companion app's snapshot (companion_state.h), the
 * wire format of docs/COMPANION.md, "The snapshot (wire format)". GAME THREAD ONLY, and the one
 * file of the companion that includes pret's headers.
 *
 * The rules this file keeps (docs/COMPANION.md, "What the snapshot builder reads" and "Never reveal what the game does not show"):
 *  - It changes nothing the game does. It calls only pret functions that
 *    write nothing but their own destination: GetMonData (which decrypts and
 *    re-encrypts the mon it reads, as every read of the game does), the name
 *    tables through PortText, GetMapName into a local buffer, GetMoney.
 *    Not GetMonAbility (it writes gLastUsedAbility), not GetSetPokedexFlag
 *    (it clears bits that disagree), not QolMoveEffect (it reads
 *    gActiveBattler, which is scratch).
 *  - The save blocks move: gSaveBlock1Ptr and gSaveBlock2Ptr are read afresh
 *    on every sample and never kept.
 *  - It shows what the game shows and nothing more: the foe is listed only
 *    while its health box is drawn, only as that box shows it; an egg is an
 *    egg; IVs, EVs, Hidden Power's real type, effectiveness and the foe's
 *    types follow the QoL settings that show the same on the game's screens.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "global.h"
#include "battle.h"
#include "battle_interface.h"
#include "battle_main.h"
#include "contest_util.h"
#include "data.h"
#include "event_data.h"
#include "item.h"
#include "item_icon.h"
#include "menu_specialized.h"
#include "main.h"
#include "money.h"
#include "overworld.h"
#include "party_menu.h"
#include "text_window.h"
#include "pokemon.h"
#include "pokemon_icon.h"
#include "pokemon_summary_screen.h"
#include "region_map.h"
#include "graphics.h"
#include "sprite.h"
#include "string_util.h"
#include "wild_encounter.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/battle_move_effects.h"
#include "constants/battle_script_commands.h"
#include "constants/battle_frontier.h"
#include "constants/characters.h"
#include "constants/flags.h"
#include "constants/game_stat.h"
#include "constants/item.h"
#include "constants/items.h"
#include "constants/map_groups.h"
#include "constants/maps.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/region_map_sections.h"
#include "constants/species.h"
#include "constants/trainers.h"
#include "constants/vars.h"
#include "platform/language.h"
#include "platform/port_settings.h"

#include "companion_json.h"
#include "companion_lz.h"
#include "companion_mailbox.h"
#include "companion_net.h"
#include "companion_state.h"
#include "companion_text.h"
#include "replay_symbols.h"
#include "companion_control.h"

#define SCHEMA_VERSION 1
#define NAME_UTF8_SIZE 64 /* a 10-letter name has at most 40 bytes of UTF-8 */
#define BAR_PIXELS 48     /* the health box's bar (battle_interface.c B_HEALTHBAR_PIXELS) */

/* The settings that change what a snapshot may say, read once per build. */
struct view {
    bool ptbr;
    bool nav;        /* the PokeNav is the player's: its Condition screen is the contest hexagon's source */
    bool ivs;        /* qol_summary_ivs: IVs, EVs and Hidden Power's real type */
    bool effect;     /* qol_move_effectiveness: the foe's types and each move's eff */
};

/* --- text: the game's charmap to UTF-8 --------------------------------------- */

static unsigned ext_ctrl_length(uint8_t code)
{
    return GetExtCtrlCodeLength(code);
}

static void game_text(const u8 *s, size_t max, char *out, size_t cap)
{
    companion_text_utf8(s, max, out, cap, ext_ctrl_length);
}

/* A game text in the language the game shows: PortText picks the Portuguese row. */
static void put_game_text(struct jw *w, const u8 *source, size_t max)
{
    char text[NAME_UTF8_SIZE];

    game_text(PortText(source), max, text, sizeof text);
    jw_str(w, text);
}

#define PUT_ROW(w, row) put_game_text(w, row, sizeof(row))

/* --- small readers ------------------------------------------------------------ */

static const char *status_text(u32 status1)
{
    if (status1 & STATUS1_SLEEP)
        return "SLP";
    if (status1 & STATUS1_PSN_ANY)
        return "PSN";
    if (status1 & STATUS1_BURN)
        return "BRN";
    if (status1 & STATUS1_FREEZE)
        return "FRZ";
    if (status1 & STATUS1_PARALYSIS)
        return "PAR";
    return "";
}

static const char *gender_text(u8 gender)
{
    return gender == MON_MALE ? "M" : gender == MON_FEMALE ? "F" : "";
}

static void put_type_name(struct jw *w, u8 type)
{
    PUT_ROW(w, gTypeNames[type < NUMBER_OF_MON_TYPES ? type : TYPE_MYSTERY]);
}

static void put_move_name(struct jw *w, u16 move)
{
    PUT_ROW(w, gMoveNames[move < MOVES_COUNT ? move : MOVE_NONE]);
}

/* The type Hidden Power shows for these IVs (pokemon_summary_screen.c
 * QolSummaryMoveType, the same as Cmd_hiddenpowercalc). */
static u8 hidden_power_type(u32 hp, u32 atk, u32 def, u32 spe, u32 spa, u32 spd)
{
    u8 bits = (hp & 1) | ((atk & 1) << 1) | ((def & 1) << 2) | ((spe & 1) << 3) | ((spa & 1) << 4) | ((spd & 1) << 5);
    u8 type = ((NUMBER_OF_MON_TYPES - 3) * bits) / 63 + 1;

    return type >= TYPE_MYSTERY ? type + 1 : type;
}

/* The six IVs of one Pokemon, in the order of the wire format. */
struct ivs {
    u8 hp, atk, def, spa, spd, spe;
};

static u8 hidden_power_of(const struct ivs *iv)
{
    return hidden_power_type(iv->hp, iv->atk, iv->def, iv->spe, iv->spa, iv->spd);
}

/* A move's type id as the game's move menu draws it: Hidden Power's own type
 * (Normal) unless qol_summary_ivs shows the real one. */
static u8 shown_move_type(const struct view *v, u16 move, const struct ivs *iv)
{
    if (v->ivs && gBattleMoves[move].effect == EFFECT_HIDDEN_POWER)
        return hidden_power_of(iv);
    return gBattleMoves[move].type;
}

static void put_stat_set(struct jw *w, const char *key, u8 hp, u8 atk, u8 def, u8 spa, u8 spd, u8 spe)
{
    jw_key(w, key);
    jw_obj_begin(w);
    jw_kint(w, "hp", hp);
    jw_kint(w, "atk", atk);
    jw_kint(w, "def", def);
    jw_kint(w, "spa", spa);
    jw_kint(w, "spd", spd);
    jw_kint(w, "spe", spe);
    jw_obj_end(w);
}

/* --- the party ---------------------------------------------------------------- */

/* One move: name, type id, PP and PP with PP Ups (the fields of a move menu). */
static void put_move(struct jw *w, const struct view *v, u16 move, const struct ivs *iv, u8 pp, u8 ppBonuses,
                     u8 index)
{
    jw_key(w, "n");
    put_move_name(w, move);
    jw_kint(w, "t", shown_move_type(v, move, iv));
    jw_kint(w, "pp", pp);
    jw_kint(w, "max", CalculatePPWithBonus(move, ppBonuses, index));
}

static struct ivs read_ivs(struct Pokemon *mon)
{
    return (struct ivs){
        .hp = GetMonData(mon, MON_DATA_HP_IV),
        .atk = GetMonData(mon, MON_DATA_ATK_IV),
        .def = GetMonData(mon, MON_DATA_DEF_IV),
        .spa = GetMonData(mon, MON_DATA_SPATK_IV),
        .spd = GetMonData(mon, MON_DATA_SPDEF_IV),
        .spe = GetMonData(mon, MON_DATA_SPEED_IV),
    };
}

/* name, nick, gender of a party Pokemon (not an egg): what the party list and the health box show */
static void put_names(struct jw *w, struct Pokemon *mon, u16 species)
{
    u8 nick[POKEMON_NAME_LENGTH * 2 + 4];
    char text[NAME_UTF8_SIZE];

    jw_key(w, "name");
    PUT_ROW(w, gSpeciesNames[species]);
    GetMonData(mon, MON_DATA_NICKNAME, nick);
    game_text(nick, sizeof nick, text, sizeof text);
    jw_kstr(w, "nick", text);
}

static u16 icon_of(struct Pokemon *mon, u16 species)
{
    return GetIconSpecies(species, GetMonData(mon, MON_DATA_PERSONALITY));
}

/* 1 when the game draws this Pokemon's picture with its rare palette: the palette is what the game shows (the
 * summary screen, the battle), so the phone's picture follows it; nothing else is said about it. */
static void put_pal(struct jw *w, struct Pokemon *mon)
{
    if (IsShinyOtIdPersonality(GetMonData(mon, MON_DATA_OT_ID), GetMonData(mon, MON_DATA_PERSONALITY)))
        jw_kint(w, "pal", 1);
}

/*
 * The PokeNav's Condition screen draws a Pokemon's five contest conditions as a graph whose corners are 4 to 35
 * pixels from the centre (32 steps for the 256 values) and its sheen as 0 to 9 sparkles
 * (pokenav_conditions.c, menu_specialized.c). The snapshot says what the graph can say, no more: each condition
 * in those 32 steps (the value divided by 8), then the sparkles, in the game's order: Cool, Beauty, Cute, Smart,
 * Tough, sparkles. Only once the PokeNav is the player's (FLAG_SYS_POKENAV_GET), as the Condition screen is.
 */
static void put_cond(struct jw *w, struct Pokemon *mon)
{
    static const u8 fields[] = {MON_DATA_COOL, MON_DATA_BEAUTY, MON_DATA_CUTE, MON_DATA_SMART, MON_DATA_TOUGH};
    u8 sheen = GetMonData(mon, MON_DATA_SHEEN);
    unsigned sparkles = GET_NUM_CONDITION_SPARKLES(sheen);

    jw_key(w, "cond");
    jw_arr_begin(w);
    for (unsigned i = 0; i < sizeof fields; i++)
        jw_int(w, GetMonData(mon, fields[i]) >> 3);
    jw_int(w, sparkles);
    jw_arr_end(w);
}

static void put_party_mon(struct jw *w, const struct view *v, u8 slot, struct Pokemon *mon)
{
    u16 species = GetMonData(mon, MON_DATA_SPECIES_OR_EGG);
    u16 item;
    u8 ppBonuses;
    struct ivs iv = {0};
    const struct SpeciesInfo *info;
    u8 ability;

    if (species == SPECIES_NONE || species > SPECIES_EGG)
        return;
    jw_obj_begin(w);
    jw_kint(w, "slot", slot);
    if (species == SPECIES_EGG) {
        jw_kint(w, "icon", SPECIES_EGG);
        jw_kbool(w, "egg", true);
        jw_obj_end(w);
        return;
    }
    info = &gSpeciesInfo[species];
    item = GetMonData(mon, MON_DATA_HELD_ITEM);
    ppBonuses = GetMonData(mon, MON_DATA_PP_BONUSES);
    if (v->ivs)
        iv = read_ivs(mon);
    jw_kint(w, "icon", icon_of(mon, species));
    put_pal(w, mon);
    jw_kbool(w, "egg", false);
    jw_kint(w, "species", species);
    put_names(w, mon, species);
    jw_kint(w, "lv", GetMonData(mon, MON_DATA_LEVEL));
    jw_kint(w, "hp", GetMonData(mon, MON_DATA_HP));
    jw_kint(w, "max", GetMonData(mon, MON_DATA_MAX_HP));
    jw_kstr(w, "status", status_text(GetMonData(mon, MON_DATA_STATUS)));
    jw_kstr(w, "gender", gender_text(GetMonGender(mon)));
    jw_key(w, "item");
    if (item == ITEM_NONE || item >= ITEMS_COUNT) {
        jw_str(w, "");
    } else {
        put_game_text(w, GetItemName(item), ITEM_NAME_LENGTH + 1);
        jw_kint(w, "iid", item);
    }
    jw_key(w, "types");
    jw_arr_begin(w);
    jw_int(w, info->types[0]);
    if (info->types[1] != info->types[0])
        jw_int(w, info->types[1]);
    jw_arr_end(w);
    ability = info->abilities[GetMonData(mon, MON_DATA_ABILITY_NUM) ? 1 : 0];
    jw_key(w, "ability");
    PUT_ROW(w, gAbilityNames[ability < ABILITIES_COUNT ? ability : ABILITY_NONE]);
    jw_key(w, "nature");
    put_game_text(w, gNatureNamePointers[GetNature(mon)], 16);
    jw_key(w, "stats");
    jw_obj_begin(w);
    jw_kint(w, "atk", GetMonData(mon, MON_DATA_ATK));
    jw_kint(w, "def", GetMonData(mon, MON_DATA_DEF));
    jw_kint(w, "spa", GetMonData(mon, MON_DATA_SPATK));
    jw_kint(w, "spd", GetMonData(mon, MON_DATA_SPDEF));
    jw_kint(w, "spe", GetMonData(mon, MON_DATA_SPEED));
    jw_obj_end(w);
    if (v->nav)
        put_cond(w, mon);
    jw_key(w, "moves");
    jw_arr_begin(w);
    for (u8 i = 0; i < MAX_MON_MOVES; i++) {
        u16 move = GetMonData(mon, MON_DATA_MOVE1 + i);

        if (move == MOVE_NONE || move >= MOVES_COUNT)
            continue;
        jw_obj_begin(w);
        put_move(w, v, move, &iv, GetMonData(mon, MON_DATA_PP1 + i), ppBonuses, i);
        jw_obj_end(w);
    }
    jw_arr_end(w);
    if (v->ivs) {
        put_stat_set(w, "ivs", iv.hp, iv.atk, iv.def, iv.spa, iv.spd, iv.spe);
        put_stat_set(w, "evs", GetMonData(mon, MON_DATA_HP_EV), GetMonData(mon, MON_DATA_ATK_EV),
                     GetMonData(mon, MON_DATA_DEF_EV), GetMonData(mon, MON_DATA_SPATK_EV),
                     GetMonData(mon, MON_DATA_SPDEF_EV), GetMonData(mon, MON_DATA_SPEED_EV));
    }
    jw_obj_end(w);
}

static void put_party(struct jw *w, const struct view *v)
{
    u8 count = gPlayerPartyCount < PARTY_SIZE ? gPlayerPartyCount : PARTY_SIZE;

    jw_arr_begin(w);
    for (u8 i = 0; i < count; i++)
        put_party_mon(w, v, i, &gPlayerParty[i]);
    jw_arr_end(w);
}

/* --- the trainer card, the place, the bag -------------------------------------- */

/*
 * The Pokedex bit of species n (national number) as GetSetPokedexFlag reads
 * it, without its clean-up: a bit counts only when the copies of it agree.
 */
static bool dex_bit(u16 national, bool owned)
{
    u16 index;
    u8 mask, seen, caught, seen1, seen2;

    if (national == 0 || national > NATIONAL_DEX_COUNT)
        return false;
    index = (national - 1) / 8;
    mask = 1 << ((national - 1) % 8);
    seen = gSaveBlock2Ptr->pokedex.seen[index] & mask;
    caught = gSaveBlock2Ptr->pokedex.owned[index] & mask;
    seen1 = gSaveBlock1Ptr->seen1[index] & mask;
    seen2 = gSaveBlock1Ptr->seen2[index] & mask;
    if (owned)
        return caught && caught == seen && caught == seen1 && caught == seen2;
    return seen && seen == seen1 && seen == seen2;
}

/* The count the trainer card prints (trainer_card.c GetCaughtMonsCount): the
 * National Pokedex when it is enabled, else the Hoenn one. */
static unsigned dex_count(bool owned)
{
    unsigned count = 0;

    if (IsNationalPokedexEnabled()) {
        for (u16 i = 1; i <= NATIONAL_DEX_COUNT; i++)
            count += dex_bit(i, owned);
    } else {
        for (u16 i = 1; i <= HOENN_DEX_COUNT; i++)
            count += dex_bit(HoennToNationalOrder(i), owned);
    }
    return count;
}

/* The stars of the trainer card of this game (trainer_card.c SetPlayerCardData and TrainerCard_GenerateCardForPlayer
 * for CARD_TYPE_EMERALD), read the way they are without HasAllHoennMons' clean-up of the Pokedex: the Hall of Fame,
 * every Pokemon of Hoenn but Jirachi and Deoxys, the museum's paintings, every Frontier symbol. The card's color
 * is its tier. */
static unsigned trainer_stars(void)
{
    unsigned stars = 0;
    bool hoenn = true, symbols = true;
    u32 hall = GetGameStat(GAME_STAT_ENTERED_HOF) ? GetGameStat(GAME_STAT_FIRST_HOF_PLAY_TIME) : 0;

    for (u16 i = 1; i <= HOENN_DEX_COUNT - 2 && hoenn; i++)
        hoenn = dex_bit(HoennToNationalOrder(i), true);
    for (u8 i = 0; i < NUM_FRONTIER_FACILITIES && symbols; i++)
        symbols = FlagGet(FLAG_SYS_TOWER_SILVER + 2 * i) && FlagGet(FLAG_SYS_TOWER_GOLD + 2 * i);
    stars += hall != 0;
    stars += hoenn;
    stars += CountPlayerMuseumPaintings() >= CONTEST_CATEGORIES_COUNT;
    stars += symbols;
    return stars;
}

static void put_trainer(struct jw *w)
{
    static const u16 badge_flags[NUM_BADGES] = {FLAG_BADGE01_GET, FLAG_BADGE02_GET, FLAG_BADGE03_GET,
                                                FLAG_BADGE04_GET, FLAG_BADGE05_GET, FLAG_BADGE06_GET,
                                                FLAG_BADGE07_GET, FLAG_BADGE08_GET};
    const struct SaveBlock2 *sb2 = gSaveBlock2Ptr;
    char name[NAME_UTF8_SIZE];
    unsigned hours = sb2->playTimeHours, minutes = sb2->playTimeMinutes, seconds = sb2->playTimeSeconds;

    game_text(sb2->playerName, sizeof sb2->playerName, name, sizeof name);
    jw_obj_begin(w);
    jw_kstr(w, "name", name);
    jw_kstr(w, "gender", sb2->playerGender == FEMALE ? "F" : "M");
    jw_kint(w, "id", (sb2->playerTrainerId[1] << 8) | sb2->playerTrainerId[0]);
    jw_kint(w, "pic", FacilityClassToPicIndex(sb2->playerGender == FEMALE ? FACILITY_CLASS_MAY : FACILITY_CLASS_BRENDAN));
    jw_kint(w, "stars", trainer_stars());
    jw_kint(w, "money", GetMoney(&gSaveBlock1Ptr->money));
    jw_key(w, "badges");
    jw_arr_begin(w);
    for (unsigned i = 0; i < NUM_BADGES; i++)
        jw_int(w, FlagGet(badge_flags[i]) ? 1 : 0);
    jw_arr_end(w);
    jw_key(w, "play");
    jw_arr_begin(w);
    if (hours > 999) {
        hours = 999;
        minutes = 59;
        seconds = 59;
    }
    jw_int(w, hours);
    jw_int(w, minutes > 59 ? 59 : minutes);
    jw_int(w, seconds > 59 ? 59 : seconds);
    jw_arr_end(w);
    jw_key(w, "dex");
    if (FlagGet(FLAG_SYS_POKEDEX_GET)) {
        jw_obj_begin(w);
        jw_kint(w, "seen", dex_count(false));
        jw_kint(w, "owned", dex_count(true));
        jw_obj_end(w);
    } else {
        jw_null(w);
    }
    jw_obj_end(w);
}

/* The place, as the area popup names it. */
struct where {
    u8 mapsec;
    char map[NAME_UTF8_SIZE];
};

/*
 * While a map loads (DoMapLoadLoop) the location already names the new map
 * and the map header is still the old one; the two agree once it is loaded.
 * Until then the last place read is kept: stale is better than early. A load
 * takes about a second at most, so after 5 seconds of disagreement the
 * location is believed.
 */
#define WHERE_HOLD_SAMPLES 50

static const struct where *read_where(void)
{
    static struct where last;
    static bool have_last;
    static unsigned disagreements;
    u8 mapsec;

    if (gSaveBlock1Ptr->location.mapGroup >= MAP_GROUPS_COUNT)
        return have_last ? &last : NULL;
    mapsec = GetCurrentRegionMapSectionId();
    disagreements = mapsec == gMapHeader.regionMapSectionId ? 0 : disagreements + 1;
    if (have_last && disagreements > 0 && disagreements < WHERE_HOLD_SAMPLES)
        return &last;
    if (!have_last || mapsec != last.mapsec) {
        u8 name[48];

        last.mapsec = mapsec;
        last.map[0] = '\0';
        if (mapsec < MAPSEC_NONE) {
            GetMapName(name, mapsec, 0);
            game_text(name, sizeof name, last.map, sizeof last.map);
        }
        have_last = true;
    }
    return &last;
}

/*
 * The Area strip: the species the Pokedex's AREA screen would mark for this place, and no others: the wild
 * Pokemon of the maps that share this map's region map section (pokedex_area_screen.c FindMapsWithMon,
 * the other way round: land, water, fishing and rock smash tables), only the ones the player has SEEN, each with
 * whether it is caught. A species not seen is not named, counted or hinted at. Not until the Pokedex is the
 * player's. Wynaut is hidden as the Area screen hides it (Mirage Island), and of the nine Altering Cave tables
 * only the current one counts, as there.
 */
#define AREA_MAX 24

struct area {
    unsigned count;
    u16 species[AREA_MAX];
    bool caught[AREA_MAX];
};

static void area_add(struct area *a, const struct WildPokemonInfo *info, unsigned size)
{
    if (info == NULL || info->wildPokemon == NULL)
        return;
    for (unsigned i = 0; i < size && a->count < AREA_MAX; i++) {
        u16 species = info->wildPokemon[i].species, national;
        bool duplicate = false;

        if (species == SPECIES_NONE || species >= SPECIES_EGG || species == SPECIES_WYNAUT)
            continue;
        for (unsigned k = 0; k < a->count; k++)
            duplicate |= a->species[k] == species;
        national = SpeciesToNationalPokedexNum(species);
        if (duplicate || !dex_bit(national, false))
            continue;
        a->species[a->count] = species;
        a->caught[a->count++] = dex_bit(national, true);
    }
}

static void read_area(u8 mapsec, struct area *a)
{
    unsigned altering_cave = 0, altering_wanted = VarGet(VAR_ALTERING_CAVE_WILD_SET);

    a->count = 0;
    if (altering_wanted >= NUM_ALTERING_CAVE_TABLES)
        altering_wanted = 0;
    for (unsigned i = 0; gWildMonHeaders[i].mapGroup != MAP_GROUP(MAP_UNDEFINED); i++) {
        const struct WildPokemonHeader *header = &gWildMonHeaders[i];
        const struct MapHeader *map = Overworld_GetMapHeaderByGroupAndId(header->mapGroup, header->mapNum);

        if (map == NULL || map->regionMapSectionId != mapsec)
            continue;
        if (mapsec == MAPSEC_ALTERING_CAVE && ++altering_cave != altering_wanted + 1)
            continue;
        area_add(a, header->landMonsInfo, LAND_WILD_COUNT);
        area_add(a, header->waterMonsInfo, WATER_WILD_COUNT);
        area_add(a, header->rockSmashMonsInfo, ROCK_WILD_COUNT);
        area_add(a, header->fishingMonsInfo, FISH_WILD_COUNT);
    }
}

static void put_area(struct jw *w, u8 mapsec)
{
    struct area a;

    read_area(mapsec, &a);
    jw_key(w, "area");
    jw_arr_begin(w);
    for (unsigned i = 0; i < a.count; i++) {
        jw_obj_begin(w);
        jw_kint(w, "s", a.species[i]);
        jw_key(w, "n");
        PUT_ROW(w, gSpeciesNames[a.species[i]]);
        jw_kint(w, "c", a.caught[i] ? 1 : 0);
        jw_obj_end(w);
    }
    jw_arr_end(w);
}

/*
 * The Hoenn map (v2): where the PokeNav's region map puts the player's icon, and the places it marks. All of it is the
 * game's own answer, asked of the game's own code: the icon's tile is what ShowRegionMapForPokedexAreaScreen computes
 * (the Pokedex's AREA screen puts the same icon in the same place) on a scratch struct, with the static pointer the
 * region map keeps put back as it was; the marks are GetMapsecType (the Fly map's own rule) for the sixteen towns and
 * cities and the two landmarks that appear only with their flag. Not until the PokeNav is the player's (the port's own
 * map shortcut asks the same, start_menu.c).
 */
static struct RegionMap sScratchRegionMap;

static bool region_cell(u8 mapsec, u16 *x, u16 *y)
{
    static struct RegionMap **slot;
    static bool looked_up;
    struct RegionMap *kept;

    if (!looked_up) {
        slot = (struct RegionMap **)replay_symbol_find("region_map.c:sRegionMap");
        looked_up = true;
    }
    if (slot == NULL || mapsec >= MAPSEC_NONE)
        return false;
    kept = *slot;
    memset(&sScratchRegionMap, 0, sizeof sScratchRegionMap);
    ShowRegionMapForPokedexAreaScreen(&sScratchRegionMap);
    *slot = kept;
    *x = sScratchRegionMap.cursorPosX;
    *y = sScratchRegionMap.cursorPosY;
    return true;
}

static void put_region(struct jw *w, u8 mapsec)
{
    static const u8 marked[] = {MAPSEC_LITTLEROOT_TOWN, MAPSEC_OLDALE_TOWN, MAPSEC_DEWFORD_TOWN, MAPSEC_LAVARIDGE_TOWN,
                                MAPSEC_FALLARBOR_TOWN, MAPSEC_VERDANTURF_TOWN, MAPSEC_PACIFIDLOG_TOWN, MAPSEC_PETALBURG_CITY,
                                MAPSEC_SLATEPORT_CITY, MAPSEC_MAUVILLE_CITY, MAPSEC_RUSTBORO_CITY, MAPSEC_FORTREE_CITY,
                                MAPSEC_LILYCOVE_CITY, MAPSEC_MOSSDEEP_CITY, MAPSEC_SOOTOPOLIS_CITY, MAPSEC_EVER_GRANDE_CITY,
                                MAPSEC_BATTLE_FRONTIER, MAPSEC_SOUTHERN_ISLAND};
    static u8 (*type_of)(mapsec_u16_t);
    static bool looked_up;
    u16 x, y;

    if (!looked_up) {
        type_of = (u8 (*)(mapsec_u16_t))replay_symbol_find("region_map.c:GetMapsecType");
        looked_up = true;
    }
    if (type_of == NULL)
        return;
    if (region_cell(mapsec, &x, &y)) {
        jw_key(w, "cell");
        jw_arr_begin(w);
        jw_int(w, x);
        jw_int(w, y);
        jw_arr_end(w);
    }
    jw_key(w, "marks");
    jw_arr_begin(w);
    for (unsigned i = 0; i < sizeof marked; i++) {
        u8 type = type_of(marked[i]), name[48];
        char text[NAME_UTF8_SIZE];

        if (type == MAPSECTYPE_NONE)
            continue; /* the game shows neither the Frontier nor the Southern Island before its flag */
        GetMapName(name, marked[i], 0);
        game_text(name, sizeof name, text, sizeof text);
        jw_obj_begin(w);
        jw_kint(w, "s", marked[i]);
        jw_kstr(w, "n", text);
        jw_kint(w, "f", type == MAPSECTYPE_CITY_CANFLY || type == MAPSECTYPE_BATTLE_FRONTIER);
        jw_obj_end(w);
    }
    jw_arr_end(w);
}

static void put_where(struct jw *w)
{
    const struct where *where = read_where();

    if (where == NULL) {
        jw_null(w);
        return;
    }
    jw_obj_begin(w);
    jw_kstr(w, "map", where->map);
    jw_kint(w, "mapsec", where->mapsec);
    if (FlagGet(FLAG_SYS_POKEDEX_GET))
        put_area(w, where->mapsec);
    if (FlagGet(FLAG_SYS_POKENAV_GET))
        put_region(w, where->mapsec);
    jw_obj_end(w);
}

static void put_bag_pocket(struct jw *w, u8 pocket)
{
    static const char *const keys[] = {NULL, "items", "balls", "tms", "berries", "key"};
    u8 capacity = gBagPockets[pocket - 1].capacity;

    jw_key(w, keys[pocket]);
    jw_arr_begin(w);
    for (u16 pos = 0; pos < capacity; pos++) {
        u16 item = BagGetItemIdByPocketPosition(pocket, pos);
        u16 quantity = BagGetQuantityByPocketPosition(pocket, pos);

        if (item == ITEM_NONE || item >= ITEMS_COUNT || quantity == 0)
            continue;
        jw_obj_begin(w);
        jw_kint(w, "id", item);
        jw_key(w, "n");
        put_game_text(w, GetItemName(item), ITEM_NAME_LENGTH + 1);
        if (pocket != POCKET_KEY_ITEMS)
            jw_kint(w, "q", quantity);
        if (pocket == POCKET_TM_HM && item >= ITEM_TM01 && item <= ITEM_HM08) {
            jw_key(w, "mv");
            put_move_name(w, ItemIdToBattleMoveId(item));
        }
        jw_obj_end(w);
    }
    jw_arr_end(w);
}

static void put_bag(struct jw *w)
{
    jw_obj_begin(w);
    for (u8 pocket = POCKET_ITEMS; pocket <= POCKET_KEY_ITEMS; pocket++)
        put_bag_pocket(w, pocket);
    jw_obj_end(w);
}

/* --- the battle ----------------------------------------------------------------- */

/*
 * The health box of a battler is on screen once the game has made its sprite
 * visible (SetHealthboxSpriteVisible: wild Pokemon, a trainer's send-out, a
 * switch-in) and until it hides it again (a faint, a switch-out). The
 * snapshot lists a battler, the foe above all, only in that time.
 */
static bool healthbox_drawn(u8 battler)
{
    u8 sprite_id;

    if (gBattleSpritesDataPtr == NULL || battler >= gBattlersCount || battler >= MAX_BATTLERS_COUNT)
        return false;
    sprite_id = gHealthboxSpriteIds[battler];
    return sprite_id < MAX_SPRITES && gSprites[sprite_id].inUse && !gSprites[sprite_id].invisible;
}

/*
 * The status icon of a battler runs behind its status1: SetMoveEffect writes
 * the status, the effect's script then plays the status animation and prints
 * the message, and only after it the icon changes. The snapshot keeps the
 * status it showed before from the moment the script stands at its
 * statusanimation command until the animation ends (statusAnimActive), so the
 * phone shows the status when the game starts to say it, not before. The
 * message and the icon come a little later.
 */
static u32 sShownStatus1[MAX_BATTLERS_COUNT];

static u32 shown_status1(u8 battler)
{
    bool pending = gBattleSpritesDataPtr->healthBoxesData[battler].statusAnimActive
                   || (gBattlescriptCurrInstr != NULL && *gBattlescriptCurrInstr == B_SCR_OP_STATUSANIMATION);

    if (!pending)
        sShownStatus1[battler] = gBattleMons[battler].status1;
    return sShownStatus1[battler];
}

/*
 * Stat stages. The game says each change in a message ("ZIGZAGOON's ATTACK fell!") and shows no running total;
 * the snapshot carries the totals of every battler as they stand at the moment the game asks the player what to do
 * next (HandleTurnActionSelectionState), when every message of the turn has been printed, and holds the last
 * ones in between: never ahead of the messages (SetMoveEffect and the stat commands write the stage before the
 * animation and the message). A new Pokemon in the place (a switch, a replacement) starts from none. The order is
 * Attack, Defense, Sp. Atk, Sp. Def, Speed, Accuracy, Evasion, each from -6 to +6; the key is left out while all
 * seven are 0.
 */
#define STAGES_SHOWN 7

static struct {
    u16 species;
    u8 index;
    s8 stage[STAGES_SHOWN];
} sShownStages[MAX_BATTLERS_COUNT];

static bool waiting_for_the_player(void)
{
    static const void *selecting;
    static bool looked_up;

    if (!looked_up) {
        selecting = replay_symbol_find("battle_main.c:HandleTurnActionSelectionState");
        looked_up = true;
    }
    return selecting != NULL && (const void *)gBattleMainFunc == selecting;
}

static void put_stages(struct jw *w, u8 battler, u16 species)
{
    static const u8 order[STAGES_SHOWN] = {STAT_ATK, STAT_DEF, STAT_SPATK, STAT_SPDEF, STAT_SPEED, STAT_ACC, STAT_EVASION};
    const struct BattlePokemon *bm = &gBattleMons[battler];
    bool any = false;

    if (sShownStages[battler].species != species || sShownStages[battler].index != gBattlerPartyIndexes[battler]) {
        memset(&sShownStages[battler], 0, sizeof sShownStages[battler]);
        sShownStages[battler].species = species;
        sShownStages[battler].index = gBattlerPartyIndexes[battler];
    }
    if (waiting_for_the_player()) {
        for (unsigned i = 0; i < STAGES_SHOWN; i++)
            sShownStages[battler].stage[i] = (s8)bm->statStages[order[i]] - DEFAULT_STAT_STAGE;
    }
    for (unsigned i = 0; i < STAGES_SHOWN; i++)
        any |= sShownStages[battler].stage[i] != 0;
    if (!any)
        return;
    jw_key(w, "st");
    jw_arr_begin(w);
    for (unsigned i = 0; i < STAGES_SHOWN; i++)
        jw_int(w, sShownStages[battler].stage[i]);
    jw_arr_end(w);
}

/* The type a move has for the attacker as the in-game effectiveness icon
 * takes it (battle_controller_player.c QolMoveType, which reads gActiveBattler). */
static u8 battler_move_type(u8 attacker, u16 move)
{
    const struct BattlePokemon *mon = &gBattleMons[attacker];

    if (gBattleMoves[move].effect == EFFECT_HIDDEN_POWER)
        return hidden_power_type(mon->hpIV, mon->attackIV, mon->defenseIV, mon->speedIV, mon->spAttackIV,
                                 mon->spDefenseIV);
    if (gBattleMoves[move].effect == EFFECT_WEATHER_BALL) {
        if (gBattleWeather & B_WEATHER_RAIN)
            return TYPE_WATER;
        if (gBattleWeather & B_WEATHER_SANDSTORM)
            return TYPE_ROCK;
        if (gBattleWeather & B_WEATHER_SUN)
            return TYPE_FIRE;
        if (gBattleWeather & B_WEATHER_HAIL)
            return TYPE_ICE;
    }
    return gBattleMoves[move].type;
}

/* The type chart as Cmd_typecalc reads it, without abilities
 * (battle_controller_player.c QolMoveEffect, which reads gActiveBattler). */
static u8 move_effect(u8 attacker, u16 move, u8 target)
{
    u8 move_type = battler_move_type(attacker, move);
    u8 type1 = gBattleMons[target].types[0], type2 = gBattleMons[target].types[1];
    u16 multiplier = TYPE_MUL_NORMAL;

    if (gBattleMoves[move].power == 0)
        return PORT_EFFECT_STATUS;
    for (u32 i = 0; TYPE_EFFECT_ATK_TYPE(i) != TYPE_ENDTABLE; i += 3) {
        if (TYPE_EFFECT_ATK_TYPE(i) == TYPE_FORESIGHT) {
            if (gBattleMons[target].status2 & STATUS2_FORESIGHT)
                break;
            continue;
        }
        if (TYPE_EFFECT_ATK_TYPE(i) != move_type)
            continue;
        if (TYPE_EFFECT_DEF_TYPE(i) == type1)
            multiplier = multiplier * TYPE_EFFECT_MULTIPLIER(i) / TYPE_MUL_NORMAL;
        if (TYPE_EFFECT_DEF_TYPE(i) == type2 && type1 != type2)
            multiplier = multiplier * TYPE_EFFECT_MULTIPLIER(i) / TYPE_MUL_NORMAL;
    }
    if (multiplier == 0)
        return PORT_EFFECT_NONE;
    switch (gBattleMoves[move].effect) {
    case EFFECT_LEVEL_DAMAGE:
    case EFFECT_SONICBOOM:
    case EFFECT_DRAGON_RAGE:
    case EFFECT_SUPER_FANG:
    case EFFECT_PSYWAVE:
    case EFFECT_ENDEAVOR:
    case EFFECT_OHKO:
    case EFFECT_COUNTER:
    case EFFECT_MIRROR_COAT:
    case EFFECT_BIDE:
        return PORT_EFFECT_NEUTRAL;
    }
    if (multiplier > TYPE_MUL_NORMAL)
        return PORT_EFFECT_SUPER;
    if (multiplier < TYPE_MUL_NORMAL)
        return PORT_EFFECT_NOT_VERY;
    return PORT_EFFECT_NEUTRAL;
}

/* A battler's party Pokemon, the player's own or the foe's, or NULL when the
 * party index or the species make no sense (a stale or half-set battle). */
static struct Pokemon *battler_mon(u8 battler, u16 *species)
{
    u16 index = gBattlerPartyIndexes[battler];
    struct Pokemon *mon;

    if (index >= PARTY_SIZE)
        return NULL;
    mon = GET_BATTLER_SIDE2(battler) == B_SIDE_PLAYER ? &gPlayerParty[index] : &gEnemyParty[index];
    *species = GetMonData(mon, MON_DATA_SPECIES_OR_EGG);
    return *species == SPECIES_NONE || *species >= SPECIES_EGG ? NULL : mon;
}

/* The battlers of one side whose health box is drawn, in battler order. */
static unsigned drawn_battlers(u8 side, u8 *list)
{
    unsigned count = 0;

    for (u8 b = 0; b < MAX_BATTLERS_COUNT; b++) {
        u16 species = SPECIES_NONE;

        if (GET_BATTLER_SIDE2(b) == side && healthbox_drawn(b) && gBattleMons[b].species != SPECIES_NONE
            && battler_mon(b, &species) != NULL)
            list[count++] = b;
    }
    return count;
}

static const char *battle_kind(void)
{
    if (gBattleTypeFlags & BATTLE_TYPE_SAFARI)
        return "safari";
    if (gBattleTypeFlags & (BATTLE_TYPE_FRONTIER | BATTLE_TYPE_TRAINER_HILL | BATTLE_TYPE_EREADER_TRAINER
                            | BATTLE_TYPE_WALLY_TUTORIAL | BATTLE_TYPE_LINK | BATTLE_TYPE_RECORDED))
        return "other";
    return gBattleTypeFlags & BATTLE_TYPE_TRAINER ? "trainer" : "wild";
}

static void put_you(struct jw *w, const struct view *v, u8 battler, const u8 *foes, unsigned foe_count)
{
    const struct BattlePokemon *bm = &gBattleMons[battler];
    const struct ivs iv = {bm->hpIV, bm->attackIV, bm->defenseIV, bm->spAttackIV, bm->spDefenseIV, bm->speedIV};
    u16 species = SPECIES_NONE;
    struct Pokemon *mon = battler_mon(battler, &species);

    jw_obj_begin(w);
    if (companion_control_enabled())
        jw_kint(w, "b", battler); /* the battler id a target choice names (v2 phone control) */
    jw_kint(w, "slot", gBattlerPartyIndexes[battler]);
    jw_kint(w, "icon", icon_of(mon, species));
    put_pal(w, mon);
    put_names(w, mon, species);
    jw_kint(w, "lv", bm->level);
    jw_kint(w, "hp", bm->hp);
    jw_kint(w, "max", bm->maxHP);
    jw_kstr(w, "status", status_text(shown_status1(battler)));
    jw_kstr(w, "gender", gender_text(GetMonGender(mon)));
    put_stages(w, battler, species);
    jw_key(w, "moves");
    jw_arr_begin(w);
    for (u8 i = 0; i < MAX_MON_MOVES; i++) {
        u16 move = bm->moves[i];

        if (move == MOVE_NONE || move >= MOVES_COUNT)
            continue;
        jw_obj_begin(w);
        put_move(w, v, move, &iv, bm->pp[i], bm->ppBonuses, i);
        if (v->effect) {
            jw_key(w, "eff");
            jw_arr_begin(w);
            for (unsigned f = 0; f < foe_count; f++)
                jw_int(w, move_effect(battler, move, foes[f]));
            jw_arr_end(w);
        }
        jw_obj_end(w);
    }
    jw_arr_end(w);
    jw_obj_end(w);
}

/* The foe as its health box shows it: name, level, gender, status, and the
 * bar's pixels, never the numbers behind them. */
static void put_foe(struct jw *w, const struct view *v, u8 battler)
{
    u16 species = SPECIES_NONE, max;
    struct Pokemon *mon = battler_mon(battler, &species);

    max = GetMonData(mon, MON_DATA_MAX_HP);
    jw_obj_begin(w);
    if (companion_control_enabled())
        jw_kint(w, "b", battler);
    jw_kint(w, "icon", icon_of(mon, species));
    put_pal(w, mon);
    jw_key(w, "name");
    PUT_ROW(w, gSpeciesNames[species]);
    jw_kint(w, "lv", GetMonData(mon, MON_DATA_LEVEL));
    jw_kint(w, "bar", max == 0 ? 0 : GetScaledHPFraction(GetMonData(mon, MON_DATA_HP), max, BAR_PIXELS));
    jw_kstr(w, "status", status_text(shown_status1(battler)));
    jw_kstr(w, "gender", gender_text(GetMonGender(mon)));
    put_stages(w, battler, species);
    if (v->effect) {
        const struct BattlePokemon *bm = &gBattleMons[battler];

        jw_key(w, "types");
        jw_arr_begin(w);
        jw_int(w, bm->types[0]);
        if (bm->types[1] != bm->types[0])
            jw_int(w, bm->types[1]);
        jw_arr_end(w);
    }
    jw_obj_end(w);
}

static void put_battle(struct jw *w, const struct view *v)
{
    u8 you[MAX_BATTLERS_COUNT], foe[MAX_BATTLERS_COUNT];
    unsigned you_count = gBattleTypeFlags & BATTLE_TYPE_SAFARI ? 0 : drawn_battlers(B_SIDE_PLAYER, you);
    unsigned foe_count = drawn_battlers(B_SIDE_OPPONENT, foe);

    jw_obj_begin(w);
    jw_kstr(w, "kind", battle_kind());
    jw_kbool(w, "double", (gBattleTypeFlags & BATTLE_TYPE_DOUBLE) != 0);
    jw_key(w, "you");
    jw_arr_begin(w);
    for (unsigned i = 0; i < you_count; i++)
        put_you(w, v, you[i], foe, foe_count);
    jw_arr_end(w);
    jw_key(w, "foe");
    jw_arr_begin(w);
    for (unsigned i = 0; i < foe_count; i++)
        put_foe(w, v, foe[i]);
    jw_arr_end(w);
    jw_obj_end(w);
}

/* Phone control (companion_control.h): which menu waits for the player, as the game's own controller says it. Only
 * while control is ON; with it OFF the key is not there at all. */
static void put_ctl(struct jw *w)
{
    static const char *const kinds[] = {NULL, "action", "move", "target"};
    struct companion_ctl_view v;

    companion_control_view(&v);
    if (!v.on)
        return;
    jw_key(w, "ctl");
    jw_obj_begin(w);
    jw_kint(w, "q", v.q);
    jw_key(w, "k");
    if (kinds[v.kind] == NULL)
        jw_null(w);
    else
        jw_str(w, kinds[v.kind]);
    if (v.kind != CTL_NONE) {
        jw_kint(w, "b", v.battler);
        jw_kint(w, "cur", v.cursor);
        if (v.kind == CTL_MOVE)
            jw_kint(w, "mv", v.moves);
        if (v.kind == CTL_TARGET) {
            jw_key(w, "tg");
            jw_arr_begin(w);
            for (unsigned b = 0; b < MAX_BATTLERS_COUNT; b++)
                if (v.targets & (1u << b))
                    jw_int(w, (long)b);
            jw_arr_end(w);
        }
        jw_kbool(w, "back", v.back);
    }
    if (v.last_end != NULL) {
        jw_key(w, "last");
        jw_obj_begin(w);
        jw_kint(w, "n", v.last_n);
        jw_kstr(w, "r", v.last_end);
        jw_obj_end(w);
    }
    jw_obj_end(w);
}

/* --- the scene ------------------------------------------------------------------ */

/*
 * The intro, the title, the main menu (its Continue screen, the new-game
 * speech and the naming screen the speech opens) belong to no game yet,
 * although the save is already in RAM (LoadGameSave at the copyright
 * screen). Two signs say so. The play-time counter is stopped until a game
 * starts (PlayTimeCounter_Start in CB2_NewGame and CB2_ContinueSavedGame;
 * its state is a static of play_time.c, found through the symbol table once).
 * After a soft reset the counter may still run, so the main callback's source
 * file says it too: the intro, title and main menu files.
 */
static bool no_game_yet(void)
{
    static const volatile u8 *counter;
    static bool counter_looked_up;
    static MainCallback last_callback;
    static bool last_in_title_files;
    MainCallback callback = gMain.callback2;

    if (!counter_looked_up) {
        counter = replay_symbol_find("play_time.c:sPlayTimeCounterState");
        counter_looked_up = true;
    }
    if (counter != NULL && *counter == 0)
        return true;
    if (callback != last_callback) {
        last_callback = callback;
        last_in_title_files = false;
        for (unsigned i = 0; i < replay_symbol_count; i++) {
            const struct replay_symbol *s = &replay_symbols[i];

            if (s->address != (const void *)callback)
                continue;
            last_in_title_files = strcmp(s->file, "intro.c") == 0 || strcmp(s->file, "title_screen.c") == 0
                                  || strcmp(s->file, "main_menu.c") == 0;
            break;
        }
    }
    return last_in_title_files;
}

enum scene { SCENE_TITLE, SCENE_FIELD, SCENE_BATTLE };

static enum scene current_scene(void)
{
    if (gSaveBlock1Ptr == NULL || gSaveBlock2Ptr == NULL || no_game_yet())
        return SCENE_TITLE;
    return gMain.inBattle ? SCENE_BATTLE : SCENE_FIELD;
}

static void put_types(struct jw *w)
{
    jw_key(w, "types");
    jw_arr_begin(w);
    for (u8 t = 0; t < NUMBER_OF_MON_TYPES; t++)
        put_type_name(w, t);
    jw_arr_end(w);
}

size_t companion_state_build(char *out, size_t cap, uint32_t seq)
{
    static const char *const scene_names[] = {"title", "field", "battle"};
    struct view view = {
        .ptbr = PlatformSettingGet(PORT_SETTING_LANGUAGE) == PORT_LANGUAGE_PT_BR,
        .ivs = PlatformSettingGet(PORT_SETTING_QOL_SUMMARY_IVS) == PORT_QOL_ON,
        .effect = PlatformSettingGet(PORT_SETTING_QOL_MOVE_EFFECT) == PORT_QOL_ON,
        .nav = false,
    };
    enum scene scene = current_scene();
    struct jw w;
    struct jw_mark before_bag;

    if (scene != SCENE_TITLE)
        view.nav = FlagGet(FLAG_SYS_POKENAV_GET);

    jw_init(&w, out, cap > COMPANION_JSON_MAX + 1 ? COMPANION_JSON_MAX + 1 : cap);
    /* The symbol table is searched by name, a scan of tens of thousands of rows, once: the first sample does it (on the
     * title screen), not the first battle's. (The 8-12 ms samples the A/B shows in Ryujinx at the first sample of each
     * new state are not this: they are the emulator translating code run for the first time; docs/COMPANION.md, "Frame cost".) */
    (void)waiting_for_the_player();
    if (scene != SCENE_BATTLE) {
        memset(sShownStatus1, 0, sizeof sShownStatus1);
        memset(sShownStages, 0, sizeof sShownStages);
    }
    jw_obj_begin(&w);
    jw_kint(&w, "v", SCHEMA_VERSION);
    jw_kint(&w, "seq", seq);
    jw_kstr(&w, "lang", view.ptbr ? "pt-BR" : "en");
    jw_kstr(&w, "scene", scene_names[scene]);
    put_types(&w);
    jw_key(&w, "frame");
    if (scene == SCENE_TITLE)
        jw_null(&w);
    else
        jw_int(&w, gSaveBlock2Ptr->optionsWindowFrameType < WINDOW_FRAMES_COUNT ? gSaveBlock2Ptr->optionsWindowFrameType : 0);
    jw_key(&w, "trainer");
    if (scene == SCENE_TITLE)
        jw_null(&w);
    else
        put_trainer(&w);
    jw_key(&w, "where");
    if (scene == SCENE_TITLE)
        jw_null(&w);
    else
        put_where(&w);
    jw_key(&w, "party");
    if (scene == SCENE_TITLE)
        jw_null(&w);
    else
        put_party(&w, &view);
    jw_key(&w, "battle");
    if (scene == SCENE_BATTLE)
        put_battle(&w, &view);
    else
        jw_null(&w);
    put_ctl(&w);
    if (w.overflow)
        return 0; /* nothing but the bag may be dropped */
    before_bag = jw_mark(&w);
    jw_key(&w, "bag");
    if (scene == SCENE_TITLE)
        jw_null(&w);
    else
        put_bag(&w);
    jw_obj_end(&w);
    if (w.overflow) {
        jw_rollback(&w, &before_bag);
        jw_key(&w, "bag");
        jw_null(&w);
        jw_kbool(&w, "truncated", true);
        jw_obj_end(&w);
    }
    return w.overflow ? 0 : w.len;
}

const char *companion_state_body(const char *json)
{
    const char *p = strstr(json, "\"seq\":");

    return p == NULL ? json : strchr(p, ',') + 1;
}

/* --- icons (any thread) ----------------------------------------------------------- */

#define ICON_PALETTES 3
#define ICON_PALETTE_BYTES 32
#define ICON_TILE_BYTES 1024

size_t companion_state_icon(unsigned id, uint8_t *out, size_t cap)
{
    unsigned palette;

    if (out == NULL || cap < ICON_PALETTE_BYTES + ICON_TILE_BYTES || id == SPECIES_NONE || id > SPECIES_UNOWN_Z)
        return 0;
    palette = gMonIconPaletteIndices[id];
    if (palette >= ICON_PALETTES || gMonIconTable[id] == NULL)
        return 0;
    memcpy(out, gMonIconPalettes[palette], ICON_PALETTE_BYTES);
    memcpy(out + ICON_PALETTE_BYTES, gMonIconTable[id], ICON_TILE_BYTES);
    return ICON_PALETTE_BYTES + ICON_TILE_BYTES;
}

/* --- the Hoenn map's picture (any thread, built once) ------------------------------ */

/*
 * What the region map's background is, read from the game's own tables (filled from the owner's ROM at start-up): the
 * 233 tiles of 8 bits, their LZ77 stream, a 64x32 map of tile numbers of which the top left 32x20 is the picture, the
 * palette (32 colours, loaded by the game at colour 112), the 28x15 grid of section ids the cursor reads, and the
 * rectangle of every section. One answer of about 16 KB, decoded on the first request and kept: the tables never
 * change. Layout (little endian):
 *   0  "HRM1"   4 tiles_w=32 tiles_h=20 ox=1 oy=2   8 cols=28 rows=15 first_color=112 colors=32
 *   12 u16 ntiles, u16 nsec; 16 palette (colors u16 BGR555), tiles (ntiles*64), map (tiles_w*tiles_h), grid (cols*rows),
 *   sections (nsec*4: x y w h, in grid cells; add ox, oy for the picture's tiles)
 */
#define REGION_TILES_W 32
#define REGION_TILES_H 20
#define REGION_COLS 28
#define REGION_ROWS 15
#define REGION_COLORS 32
#define REGION_FIRST_COLOR 112
#define REGION_NTILES 233
#define REGION_NSEC MAPSEC_DYNAMIC /* the sections the region grid can hold: Hoenn's, before the dynamic ones and Kanto's */
#define REGION_HEADER 16
#define REGION_MAX (REGION_HEADER + REGION_COLORS * 2 + REGION_NTILES * 64 + REGION_TILES_W * REGION_TILES_H \
                    + REGION_COLS * REGION_ROWS + 4 * REGION_NSEC)

size_t companion_state_region(const uint8_t **out)
{
    static uint8_t buf[REGION_MAX];
    static size_t size;
    static bool built;

    if (!built) {
        static uint8_t tiles[REGION_NTILES * 64 + 64], tilemap[4096 + 64];
        const void *pal = replay_symbol_find("region_map.c:sRegionMapBg_Pal");
        const void *gfx = replay_symbol_find("region_map.c:sRegionMapBg_GfxLZ");
        const void *map = replay_symbol_find("region_map.c:sRegionMapBg_TilemapLZ");
        const u8 (*grid)[REGION_COLS] = replay_symbol_find("region_map.c:sRegionMap_MapSectionLayout");
        size_t n_tiles, n_map, at;
        unsigned nsec = REGION_NSEC;

        built = true;
        if (pal == NULL || gfx == NULL || map == NULL || grid == NULL)
            return 0;
        n_tiles = companion_lz77(gfx, tiles, sizeof tiles);
        n_map = companion_lz77(map, tilemap, sizeof tilemap);
        if (n_tiles != REGION_NTILES * 64 || n_map != 4096)
            return 0; /* the arrays are not filled (no ROM): no map */
        memcpy(buf, "HRM1", 4);
        buf[4] = REGION_TILES_W;
        buf[5] = REGION_TILES_H;
        buf[6] = 1;
        buf[7] = 2;
        buf[8] = REGION_COLS;
        buf[9] = REGION_ROWS;
        buf[10] = REGION_FIRST_COLOR;
        buf[11] = REGION_COLORS;
        buf[12] = REGION_NTILES & 255;
        buf[13] = REGION_NTILES >> 8;
        buf[14] = (uint8_t)nsec;
        buf[15] = (uint8_t)(nsec >> 8);
        at = REGION_HEADER;
        memcpy(buf + at, pal, REGION_COLORS * 2);
        at += REGION_COLORS * 2;
        memcpy(buf + at, tiles, REGION_NTILES * 64);
        at += REGION_NTILES * 64;
        for (unsigned y = 0; y < REGION_TILES_H; y++) {
            memcpy(buf + at, tilemap + y * 64, REGION_TILES_W);
            at += REGION_TILES_W;
        }
        for (unsigned y = 0; y < REGION_ROWS; y++) {
            memcpy(buf + at, grid[y], REGION_COLS);
            at += REGION_COLS;
        }
        for (unsigned i = 0; i < nsec; i++) {
            buf[at++] = gRegionMapEntries[i].x;
            buf[at++] = gRegionMapEntries[i].y;
            buf[at++] = gRegionMapEntries[i].width;
            buf[at++] = gRegionMapEntries[i].height;
        }
        size = at;
    }
    *out = buf;
    return size;
}

/* --- the other pictures (any thread) ------------------------------------------------ */

#define ART_PALETTE_BYTES 32
#define FRAME_TILE_BYTES 0x120 /* 9 tiles: LoadWindowGfx loads 0x120 bytes of a frame */

#define PIC_BYTES (MON_PIC_SIZE)      /* 64x64, 4 bits a pixel */
#define ITEM_PIC_BYTES 288            /* 24x24 */
#define TRAINER_PIC_COUNT (TRAINER_PIC_RS_MAY + 1)

/* A picture the game keeps as two LZ77 streams: the palette (32 bytes) first in the answer, then the pixels. */
static size_t art_lz(const u32 *pixels, const u32 *palette, size_t pixel_bytes, uint8_t *out, size_t cap)
{
    if (pixels == NULL || palette == NULL || cap < ART_PALETTE_BYTES + pixel_bytes)
        return 0;
    if (companion_lz77_prefix((const uint8_t *)palette, out, ART_PALETTE_BYTES) != ART_PALETTE_BYTES)
        return 0;
    /* a still picture of some species (Poochyena, Blaziken) holds two 64x64 frames: the first is the one the game shows */
    if (companion_lz77_prefix((const uint8_t *)pixels, out + ART_PALETTE_BYTES, pixel_bytes) != pixel_bytes)
        return 0;
    return ART_PALETTE_BYTES + pixel_bytes;
}

size_t companion_state_art(unsigned kind, unsigned id, unsigned shiny, uint8_t *out, size_t cap)
{
    if (out == NULL)
        return 0;
    switch (kind) {
    case COMPANION_ART_FRONT:
        if (id == SPECIES_NONE || id > SPECIES_UNOWN_Z)
            return 0;
        return art_lz(gMonStillFrontPicTable[id].data, shiny ? gMonShinyPaletteTable[id].data : gMonPaletteTable[id].data,
                      PIC_BYTES, out, cap);
    case COMPANION_ART_ITEM:
        if (id >= ITEMS_COUNT)
            return 0;
        return art_lz(GetItemIconPicOrPalette(id, 0), GetItemIconPicOrPalette(id, 1), ITEM_PIC_BYTES, out, cap);
    case COMPANION_ART_TRAINER:
        if (id >= TRAINER_PIC_COUNT)
            return 0;
        return art_lz(gTrainerFrontPicTable[id].data, gTrainerFrontPicPaletteTable[id].data, PIC_BYTES, out, cap);
    case COMPANION_ART_FRAME: {
        const struct TilesPal *frame;

        if (id >= WINDOW_FRAMES_COUNT || cap < ART_PALETTE_BYTES + FRAME_TILE_BYTES)
            return 0;
        frame = GetWindowFrameTilesPal((u8)id);
        memcpy(out, frame->pal, ART_PALETTE_BYTES);
        memcpy(out + ART_PALETTE_BYTES, frame->tiles, FRAME_TILE_BYTES);
        return ART_PALETTE_BYTES + FRAME_TILE_BYTES;
    }
    default:
        return 0;
    }
}
