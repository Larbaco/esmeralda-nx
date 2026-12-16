# Sourced by run.sh. A multi battle with an in-game partner (multi.replay):
# Mossdeep's Space Center, STEVEN beside the player against MAXIE and
# TABITHA (BATTLE_TYPE_INGAME_PARTNER | MULTI | DOUBLE | TWO_OPPONENTS), the
# battle that uses the link battles' multi layout: the partner's Pokemon on
# the player's side, two opposing trainers, party screens with both teams.
# The fixture: a level 5 WURMPLE (the foes faint it, so the party screen asks
# for the next one) and a level 100 BLAZIKEN, the grunts beaten
# (VAR_MOSSDEEP_SPACE_CENTER_STATE 2), STEVEN on the map and already talked
# to, the Team Magma people on the map, the player on the tile beside STEVEN.
# Checks: tools/check-battle-margins.py on the battle's frames (every STEP-th
# from before CB2_InitBattle to the field, and the multi battle's own
# callbacks' frames: the party screen, the four trainers' intro), the
# replay's expects (a partner, four battlers), the faint and the win.
# The checker's battle callbacks do not list CB2_PreInitIngamePlayerPartnerBattle,
# CB2_InitBattleInternal or CB2_HandleStartMultiPartnerBattle: their frames
# are checked as the screens they are not, the stricter way (the center 240
# columns whole).
MULTI_STEP=6
if wanted multi; then
  fixture multi party:1 "mon:0:SPECIES_WURMPLE:5:MOVE_TACKLE/MOVE_STRING_SHOT" \
    "mon:1:SPECIES_BLAZIKEN:100:MOVE_BLAZE_KICK/MOVE_SKY_UPPERCUT" \
    clearflag:FLAG_HIDE_MOSSDEEP_CITY_SPACE_CENTER_2F_STEVEN \
    clearflag:FLAG_HIDE_MOSSDEEP_CITY_SPACE_CENTER_2F_TEAM_MAGMA \
    flag:FLAG_INTERACTED_WITH_STEVEN_SPACE_CENTER var:VAR_MOSSDEEP_SPACE_CENTER_STATE:2 \
    var:VAR_MOSSDEEP_CITY_STATE:2 warp:MAP_MOSSDEEP_CITY_SPACE_CENTER_2F:3:8
  play multi multi "$OUT/multi.sav" "$MULTI_STEP" \
    "CB2_PreInitIngamePlayerPartnerBattle|CB2_InitBattleInternal|CB2_HandleStartMultiPartnerBattle" || true
  check "multi: the lead fainted and the party screen sent the next one out" \
    grep -q "the lead fainted: the party screen" "$OUT/multi/trace/run.log"
  check "multi: the battle was won" grep -q "battle over: WON" "$OUT/multi/trace/run.log"
fi
