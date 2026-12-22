#!/usr/bin/env bash
# The companion app's snapshot builder (platform/companion_state.c,
# docs/COMPANION.md, "The snapshot (wire format)"), headless on the host build, no sockets: each
# replay runs with --companion-log, which writes every published snapshot as a
# line, and the lines are checked.
#   1  the pieces with no game in them: the charmap table over every name the
#      game has in both languages, the JSON writer, the LZ77 decoder, the QR code and its overlay; and (after the runs) the
#      checker's own faults: 30 faults put into real snapshots, all rejected
#   2  the title, the Continue screen and the new-game speech: "title" with
#      everything else null, although a save is in RAM; the first game's
#      first snapshot is "field"
#   3  the field from a fixture save (six Pokemon: an Egg, a poisoned one, a
#      Japanese-language one, a Hidden Power knower; bag, money): English and
#      Portuguese, qol_summary_ivs off and on, compared field by field with
#      what pret's source text and the save's own bytes say
#   4  a wild battle (foe's box, your battlers, move effectiveness against the
#      type chart), a status move, a double trainer battle, the Safari Zone
#   5  the size limit: a maxed party and a full bag, with and without IVs
#   6  the snapshot changes nothing: tests/route/menus.replay and first-gym.replay
#      with and without --companion-log give the same run log, trace and pictures
#   7  the icons of companion_state_icon and the other pictures of companion_state_art
#      (gdb on the host build; the pictures against pret's own gbagfx)
#   8  stat stages: held until the game asks the player again (gdb on the host build)
#   9  v2: the Hoenn map (where.cell and where.marks against pret's data and the save's flags, 30 places, GET /api/region
#      against gbagfx) and phone control's part of the snapshot (ctl and the PIN's masking)
# Every line of every log passes docs/companion.schema.json and the rules of
# tools/companion/check-schema.py. COMPANION_FIXTURES=DIR also writes the
# fixtures of docs/evidence/companion/ (state-*.json) there.
# usage: tests/companion/state.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
: "${ESMERALDA_ROM:?set ESMERALDA_ROM to the game ROM}"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="${2:-$ROOT/build/companion-state}"
PRET="$BUILD/pret"
CHECK="$ROOT/tools/companion/check-schema.py"
rm -rf "$OUT"
mkdir -p "$OUT"
failed=0

not() { ! "$@"; }
check() { # check NAME COMMAND...
  if "${@:2}"; then echo "PASS $1"; else echo "FAIL $1"; failed=1; fi
}
run() { # run NAME REPLAY SAVE SETTINGS [OPTION...]: the replay passes; the snapshots are in $OUT/NAME/snap.log
  mkdir -p "$OUT/$1"
  printf '%b' "$4" > "$OUT/$1/settings.txt"
  "$BUILD/esmeralda" --headless --mute ${3:+--save "$3"} --settings "$OUT/$1/settings.txt" --replay "$2" \
    --replay-out "$OUT/$1" --companion-log "$OUT/$1/snap.log" "${@:5}" > "$OUT/$1/stdout.log" 2> "$OUT/$1/stderr.log"
}
snaps() { python3 -I "$CHECK" "$@"; }
cross() { # cross NAME RUN_LOG OPTIONS...: the replay's own account of the run (replay_game.c) against the snapshots
  python3 -I "$HERE/crosscheck.py" "$(log "$1")" "$2" "$PRET" "${@:3}"
}
log() { echo "$OUT/$1/snap.log"; }
scenes() { # scenes NAME: the scenes of the log in order, runs squeezed ("title field")
  python3 -I -c 'import itertools, json, sys; print(" ".join(k for k, _ in itertools.groupby(json.loads(l)["scene"] for l in open(sys.argv[1]))))' "$(log "$1")"
}
all_scenes_are() { # all_scenes_are NAME SCENE
  python3 -I -c 'import json, sys; sys.exit(0 if all(json.loads(l)["scene"] == sys.argv[2] for l in open(sys.argv[1])) else 1)' "$(log "$1")" "$2"
}
has() { # has NAME PYTHON-EXPRESSION over d, the snapshot: some snapshot makes it true
  python3 -I -c 'import json, sys; sys.exit(0 if any(eval(sys.argv[2], {"d": json.loads(l)}) for l in open(sys.argv[1])) else 1)' "$(log "$1")" "$2"
}
fixture() { # fixture NAME ARGS...: $OUT/NAME.sav by tools/save-fixture.py from the base save
  python3 -I "$ROOT/tools/save-fixture.py" "$OUT/base.sav" "$OUT/$1.sav" "${@:2}"
}
fixture2() { # fixture2 NAME FROM ARGS...: $OUT/NAME.sav by tests/companion/fixture.py from $OUT/FROM.sav
  python3 -I "$HERE/fixture.py" "$OUT/$2.sav" "$OUT/$1.sav" "${@:3}"
}
fixture_out() { # fixture_out FILE LOG PYTHON-EXPRESSION: the last snapshot of LOG for which the expression holds, as docs/evidence/companion/FILE
  [[ -n "${COMPANION_FIXTURES:-}" ]] || return 0
  mkdir -p "$COMPANION_FIXTURES"
  python3 -I -c '
import json, sys
docs = [l for l in open(sys.argv[2], encoding="utf-8").read().splitlines() if eval(sys.argv[3], {"d": json.loads(l)})]
open(sys.argv[1], "w", encoding="utf-8").write(docs[-1] + "\n")' "$COMPANION_FIXTURES/$1" "$(log "$2")" "$3"
}

# --- 1. the pieces with no game in them ------------------------------------------
UNIT="$OUT/unit"
mkdir -p "$UNIT"
python3 -I "$HERE/names.py" "$PRET" "$UNIT/vectors.txt" > "$UNIT/names.out"
if cc -Wall -Wextra -O1 -I "$ROOT/platform" -I "$BUILD" "$HERE/text_test.c" "$ROOT/platform/companion_text.c" -o "$UNIT/text_test"; then
  check "text: every name of the game, English and Portuguese ($(cut -d' ' -f1 "$UNIT/names.out") vectors), the control codes" \
    "$UNIT/text_test" "$UNIT/vectors.txt"
else
  echo "FAIL text: text_test.c does not build"; failed=1
fi
if cc -Wall -Wextra -O1 -I "$ROOT/platform" "$HERE/json_test.c" "$ROOT/platform/companion_json.c" -o "$UNIT/json_test"; then
  check "json: commas, escapes, overflow, rollback" "$UNIT/json_test"
else
  echo "FAIL json: json_test.c does not build"; failed=1
fi
if cc -Wall -Wextra -O1 -fsanitize=address,undefined -I "$ROOT/platform" "$HERE/lz_test.c" "$ROOT/platform/companion_lz.c" -o "$UNIT/lz_test"; then
  check "lz: the GBA's LZ77 against an encoder of its own (round trips, hand-made streams, refusals), under ASan and UBSan" "$UNIT/lz_test"
else
  echo "FAIL lz: lz_test.c does not build"; failed=1
fi
if cc -Wall -Wextra -O1 -fsanitize=address,undefined -pthread -I "$ROOT/platform" "$HERE/qr_test.c" "$ROOT/platform/companion_qr.c" \
  "$ROOT/platform/qrcodegen.c" "$ROOT/platform/companion_os_host.c" -o "$UNIT/qr_test"; then
  check "qr: the address's URL, a version 3 code with its finder and timing patterns, the refusals, the wanted/shown cycle, under ASan and UBSan" "$UNIT/qr_test"
  check "qr: four addresses decode to themselves (OpenCV, when it is installed; else the matrices only)" python3 -I "$HERE/qr_check.py" "$UNIT/qr_test"
else
  echo "FAIL qr: qr_test.c does not build"; failed=1
fi
# The overlay on a software renderer needs SDL2, which the plain host build does not have: SDL2_PREFIX, or the owner's cache.
SDL2_PREFIX="${SDL2_PREFIX:-$HOME/.cache/emeraldrecomp/sdl2-2.32.10}"
if [[ -f "$SDL2_PREFIX/include/SDL2/SDL.h" ]]; then
  mkdir -p "$UNIT/overlay"
  if cc -Wall -Wextra -O1 -pthread -I "$ROOT/platform" -I "$SDL2_PREFIX/include/SDL2" "$HERE/qr_overlay_test.c" "$ROOT/platform/companion_qr.c" \
    "$ROOT/platform/qrcodegen.c" "$ROOT/platform/companion_os_host.c" -L"$SDL2_PREFIX/lib" -Wl,-rpath,"$SDL2_PREFIX/lib" -lSDL2 -o "$UNIT/qr_overlay_test"; then
    check "qr: the overlay draws the code on a 1280x720 frame (6 px modules) and on the host's 284x160 target, and nothing when not wanted" \
      bash -c 'SDL_VIDEODRIVER=dummy "$1" "$2" && python3 -I "$3" "$2"' _ "$UNIT/qr_overlay_test" "$UNIT/overlay" "$HERE/qr_overlay_check.py"
  else
    echo "FAIL qr: qr_overlay_test.c does not build"; failed=1
  fi
else
  echo "SKIP qr overlay: no SDL2 (set SDL2_PREFIX)"
fi
if ls "$ROOT"/docs/evidence/companion/state-*.json > /dev/null 2>&1; then
  check "the fixtures in docs/evidence/companion pass the schema" snaps "$ROOT"/docs/evidence/companion/state-*.json
fi

# --- the base save and the fixtures ------------------------------------------------
check "base: tests/route/menus.replay passes and the field fixture is built" "$HERE/make-field-save.sh" "$BUILD" "$OUT"
fixture status party:0 mon:0:SPECIES_MUDKIP:12:MOVE_THUNDER_WAVE/MOVE_TACKLE money:100
fixture stages party:0 mon:0:SPECIES_MUDKIP:12:MOVE_GROWL/MOVE_TACKLE money:100
fixture double party:0 mon:0:SPECIES_COMBUSKEN:20:MOVE_EMBER/MOVE_SCRATCH/MOVE_DOUBLE_KICK/MOVE_GROWL \
  mon:1:SPECIES_MARSHTOMP:20:MOVE_WATER_GUN/MOVE_TACKLE/MOVE_MUD_SHOT/MOVE_GROWL warp:MAP_ROUTE104:25:16
fixture safari party:1 mon:0:SPECIES_COMBUSKEN:20:MOVE_EMBER/MOVE_SCRATCH item:ITEM_POKEBLOCK_CASE:1 money:3000 \
  warp:MAP_ROUTE121_SAFARI_ZONE_ENTRANCE:10:4
fixture maxed party:0 \
  mon:0:SPECIES_BLAZIKEN:50:MOVE_DYNAMIC_PUNCH/MOVE_FEATHER_DANCE/MOVE_SWORDS_DANCE/MOVE_HIDDEN_POWER:ITEM_SILVER_POWDER \
  mon:1:SPECIES_SWAMPERT:50:MOVE_SELF_DESTRUCT/MOVE_DOUBLE_EDGE/MOVE_SOLAR_BEAM/MOVE_FUTURE_SIGHT:ITEM_MIRACLE_SEED \
  mon:2:SPECIES_MIGHTYENA:50:MOVE_SUPERSONIC/MOVE_MORNING_SUN/MOVE_DETECT/MOVE_BULK_UP:ITEM_SOFT_SAND \
  mon:3:SPECIES_ZIGZAGOON:50:MOVE_SELF_DESTRUCT/MOVE_DOUBLE_EDGE/MOVE_SOLAR_BEAM/MOVE_FUTURE_SIGHT:ITEM_NEVER_MELT_ICE \
  mon:4:SPECIES_WAILMER:50:MOVE_DYNAMIC_PUNCH/MOVE_FEATHER_DANCE/MOVE_SWORDS_DANCE/MOVE_HIDDEN_POWER:ITEM_SHARP_BEAK \
  mon:5:SPECIES_SHEDINJA:50:MOVE_SUPERSONIC/MOVE_MORNING_SUN/MOVE_DETECT/MOVE_BULK_UP:ITEM_POISON_BARB money:999999
fixture2 maxfull maxed nick:0:ABCDEFGHIJ nick:1:KLMNOPQRST nick:2:UVWXYZabcd nick:3:efghijklmn nick:4:opqrstuvwx \
  nick:5:yz0123456 ivs:0:31/30/31/30/30/30 evs:0:255/255/255/255/255/255 bag-full
fixture2 framed field frame:9
python3 -I "$ROOT/tools/save-fixture.py" "$OUT/field.sav" "$OUT/nav0.sav" flag:FLAG_SYS_POKENAV_GET
fixture2 nav nav0 cond:0:255/128/64/32/0/255 cond:2:7/9/200/31/32/100
fixture2 area field dex:SPECIES_WURMPLE:seen dex:SPECIES_ZIGZAGOON:owned dex:SPECIES_MARILL:seen dex:SPECIES_MAGIKARP:owned \
  dex:SPECIES_KECLEON:seen dex:SPECIES_RALTS:seen
ON='qol_summary_ivs=on\nqol_move_effectiveness=on\n'
PT='language=pt-BR\n'
PTON='language=pt-BR\nqol_summary_ivs=on\nqol_move_effectiveness=on\n'

# --- 2. no game yet ---------------------------------------------------------------
check "title: the title screen and the main menu pass" run title "$HERE/title.replay" "" ""
check "title: the first snapshot is seq 1 and \"title\"" grep -q '^{"v":1,"seq":1,"lang":"en","scene":"title"' "$(log title)"
check "title: every snapshot is \"title\"" all_scenes_are title title
check "title: valid" snaps --lang en "$(log title)"
check "continue: the Continue screen with a save of six Pokemon in RAM passes" run continue "$HERE/title.replay" "$OUT/field.sav" ""
check "continue: every snapshot is \"title\" although the party is loaded" all_scenes_are continue title
check "continue: valid" snaps --lang en "$(log continue)"
check "newgame: the new-game speech passes" run newgame "$HERE/newgame.replay" "" ""
check "newgame: title through the speech and the naming screen, then field (the truck)" test "$(scenes newgame)" = "title field"
check "newgame: valid" snaps --lang en "$(log newgame)"
fixture_out state-title.json title 'd["scene"] == "title"'

# --- 3. the field ------------------------------------------------------------------
for v in "en off|" "en on|$ON" "pt off|$PT" "pt on|$PTON"; do
  label="${v%%|*}"; settings="${v#*|}"
  lang=en; [[ $label == pt* ]] && lang=pt-BR
  ivs=off; [[ $label == *on ]] && ivs=on
  name="field-${label// /-}"
  check "field $label: field.replay passes" run "$name" "$HERE/field.replay" "$OUT/field.sav" "$settings"
  check "field $label: valid, lang $lang, ivs $ivs, effect $ivs" snaps --lang "$lang" --ivs "$ivs" --effect "$ivs" "$(log "$name")"
  check "field $label: the party, trainer card, place, bag and Pokedex are what pret and the save say" \
    python3 -I "$HERE/expect.py" "$(log "$name")" "$OUT/field.sav" "$PRET" --lang "$lang" --ivs "$ivs"
done
check "frame: the field replay on a save with FRAME TYPE 10 passes" run field-frame "$HERE/field.replay" "$OUT/framed.sav" ""
check "frame: frame is 9 from the first game snapshot to the last, null on the title screen only" python3 -I -c '
import json, sys
docs = [json.loads(l) for l in open(sys.argv[1])]
ok = docs and all(d["frame"] == 9 for d in docs if d["scene"] != "title") and all(d["frame"] is None for d in docs if d["scene"] == "title")
sys.exit(0 if ok and any(d["scene"] != "title" for d in docs) else 1)' "$(log field-frame)"
check "frame: valid" snaps --lang en --ivs off --effect off "$(log field-frame)"
check "cond: the field replay on a save with the PokeNav and contest conditions passes" run field-nav "$HERE/field.replay" "$OUT/nav.sav" ""
check "cond: valid" snaps --lang en --ivs off --effect off "$(log field-nav)"
check "cond: the five conditions in the 32 steps of the PokeNav's graph, then the sparkles (mon 0: 255/128/64/32/0 and sheen 255, mon 2: 7/9/200/31/32 and sheen 100)" \
  has field-nav 'd["party"] and d["party"][0]["cond"] == [31, 16, 8, 4, 0, 9] and d["party"][2]["cond"] == [0, 1, 25, 3, 4, 3]'
check "cond: an Egg has none, and the other Pokemon have their own (sheen 0: no sparkle)" has field-nav \
  'd["party"] and "cond" not in d["party"][4] and d["party"][1]["cond"] == [0, 0, 0, 0, 0, 0]'
fixture_out state-field-nav.json field-nav 'd["scene"] == "field" and d["party"] and len(d["party"]) == 6'
check "cond: without the PokeNav no snapshot has cond" not has field-en-off 'any("cond" in p for p in (d["party"] or []))'
for lang in en pt; do
  settings=""; [[ $lang == pt ]] && settings="$PT"
  check "area $lang: the field replay on a save with five species seen (two caught) passes" run "area-$lang" "$HERE/field.replay" "$OUT/area.sav" "$settings"
  check "area $lang: valid" snaps --lang "$([[ $lang == pt ]] && echo pt-BR || echo en)" --ivs off --effect off "$(log "area-$lang")"
  check "area $lang: the strip is what pret's tables say for the place, seen species only, caught marked, never an unseen one" \
    python3 -I "$HERE/expect_area.py" "$(log "area-$lang")" "$OUT/area.sav" "$PRET" --lang "$([[ $lang == pt ]] && echo pt-BR || echo en)" \
    --seen WURMPLE,MARILL,KECLEON,RALTS --owned ZIGZAGOON,MAGIKARP
done
fixture_out state-field-area.json area-en 'd["scene"] == "field" and d["where"] and d["where"].get("area")'
check "field: the places walked through are the places named, in order" cross field-en-off "$OUT/field-en-off/stdout.log" --maps
check "field: with the title, continue screen and field in order" test "$(scenes field-en-off)" = "title field"
check "field: an Egg is only slot, icon and egg" has field-en-off \
  'any(p == {"slot": p["slot"], "icon": 412, "egg": True} for p in (d["party"] or []))'
check "field: the Unown's icon is its letter's" has field-en-off 'any(p.get("species") == 201 and p["icon"] > 412 for p in (d["party"] or []))'
check "field: no snapshot has ivs, evs or a real Hidden Power type with qol_summary_ivs off" \
  not has field-en-off 'any("ivs" in p or "evs" in p for p in (d["party"] or []))'
check "field: Hidden Power shows its real type with qol_summary_ivs on (FLYING for these IVs)" \
  has field-en-on 'any(m["n"] == "HIDDEN POWER" and m["t"] == 2 for p in (d["party"] or []) if not p["egg"] for m in p["moves"])'
check "field: the place changes with the map" has field-en-off 'd["where"] and d["where"]["map"] == "ROUTE 102"'
check "field: the Portuguese run has other type names than the English one" test \
  "$(python3 -I -c 'import json, sys; print(json.loads(open(sys.argv[1]).readline())["types"] == json.loads(open(sys.argv[2]).readline())["types"])' "$(log field-en-off)" "$(log field-pt-off)")" = False
fixture_out state-field-en.json field-en-off 'd["scene"] == "field" and d["party"] and len(d["party"]) == 6'
fixture_out state-field-ptbr-ivs.json field-pt-on 'd["scene"] == "field" and d["party"] and len(d["party"]) == 6'

# --- 4. battles ----------------------------------------------------------------------
for v in "off|" "on|$ON" "pt|$PT"; do
  label="${v%%|*}"; settings="${v#*|}"
  lang=en; [[ $label == pt ]] && lang=pt-BR
  eff=off; [[ $label == on ]] && eff=on
  name="wild-$label"
  check "wild $label: wild.replay passes" run "$name" "$HERE/wild.replay" "$OUT/field.sav" "$settings"
  check "wild $label: valid, lang $lang, effect $eff" snaps --lang "$lang" --ivs "$eff" --effect "$eff" "$(log "$name")"
  check "wild $label: a wild battle, its foe's box, the types and effectiveness by pret's chart" \
    python3 -I "$HERE/expect_battle.py" "$(log "$name")" "$PRET" --lang "$lang" --effect "$eff" --kind wild
  check "wild $label: the replay's own battle and party lines agree with the snapshots" \
    cross "$name" "$OUT/$name/stdout.log" --battles --maps
  check "wild $label: the foe is listed only once its box is drawn, then your Pokemon" \
    has "$name" 'd["scene"] == "battle" and not d["battle"]["foe"] and not d["battle"]["you"]'
  check "wild $label: the foe's bar is 48 at the start and 0 at the end" bash -c '
    python3 -I -c "
import json, sys
bars = [f[\"bar\"] for l in open(sys.argv[1]) for d in [json.loads(l)] if d[\"scene\"] == \"battle\" for f in d[\"battle\"][\"foe\"]]
sys.exit(0 if bars and bars[0] == 48 and bars[-1] == 0 else 1)" "$1"' _ "$(log "$name")"
done
fixture_out state-wild-battle-effect.json wild-on 'd["scene"] == "battle" and d["battle"]["foe"] and d["battle"]["you"]'
check "status: a status move passes (THUNDER WAVE on the wild foe)" run status "$HERE/status.replay" "$OUT/status.sav" ""
check "status: valid" snaps --lang en --ivs off --effect off "$(log status)"
check "status: the replay's own battle and party lines agree with the snapshots" \
  cross status "$OUT/status/stdout.log" --battles --maps
check "status: the foe's PAR is published, after the move's animation" has status \
  'd["scene"] == "battle" and any(f["status"] == "PAR" for f in d["battle"]["foe"])'
fixture_out state-status-par.json status 'd["scene"] == "battle" and any(f["status"] == "PAR" for f in d["battle"]["foe"])'
check "stages: GROWL on the wild foe passes (tests/companion/stages.replay)" run stages "$HERE/stages.replay" "$OUT/stages.sav" ""
check "stages: valid" snaps --lang en --ivs off --effect off "$(log stages)"
check "stages: the foe's Attack is -1 (and nothing else) once the game asks again (its GROWL lowers yours too: both are listed)" has stages \
  'd["scene"] == "battle" and any(f.get("st") == [-1, 0, 0, 0, 0, 0, 0] for f in d["battle"]["foe"])'
check "stages: no snapshot has a stage before GROWL was used" python3 -I -c '
import json, sys
docs = [json.loads(l) for l in open(sys.argv[1])]
first = next(i for i, d in enumerate(docs) if d["scene"] == "battle" and any("st" in f for f in d["battle"]["foe"]))
used = next(i for i, d in enumerate(docs) if d["scene"] == "battle" and any(m["pp"] < m["max"] for b in d["battle"]["you"] for m in b["moves"]))
sys.exit(0 if used < first else 1)' "$(log stages)"
fixture_out state-battle-stages.json stages 'd["scene"] == "battle" and any("st" in f for f in d["battle"]["foe"])'
check "double: a double trainer battle passes (tests/wide-battles2/double.replay)" \
  run double "$ROOT/tests/wide-battles2/double.replay" "$OUT/double.sav" "$ON"
check "double: valid" snaps --lang en --ivs on --effect on "$(log double)"
check "double: the replay's own battle and party lines agree with the snapshots" \
  cross double "$OUT/double/stdout.log" --battles --maps
check "double: two foes, two of yours, one eff code per foe, by pret's chart" \
  python3 -I "$HERE/expect_battle.py" "$(log double)" "$PRET" --lang en --effect on --kind trainer --double --foes 2
fixture_out state-double-battle.json double 'd["scene"] == "battle" and len(d["battle"]["foe"]) == 2 and len(d["battle"]["you"]) == 2'
check "safari: a Safari Zone battle passes (tests/wide-battles2/safari.replay)" \
  run safari "$ROOT/tests/wide-battles2/safari.replay" "$OUT/safari.sav" ""
check "safari: valid" snaps --lang en "$(log safari)"
check "safari: the kind is safari, none of yours listed, the foe is" python3 -I "$HERE/expect_battle.py" \
  "$(log safari)" "$PRET" --lang en --effect off --kind safari --foes 1
fixture_out state-safari.json safari 'd["scene"] == "battle" and d["battle"]["foe"]'

check "checker: rejects each of 30 faults put into a real field or battle snapshot, accepts the real ones" \
  python3 -I "$HERE/negative.py" "$(log field-en-off)" "$(log wild-on)" "$CHECK" "$OUT/negative"

# --- 5. the size limit -----------------------------------------------------------------
check "maxed: six Pokemon with long names, IVs and EVs on, a full bag: passes" run maxed-on "$HERE/continue.replay" "$OUT/maxfull.sav" "$ON"
check "maxed: valid, at most 12288 bytes, nothing dropped, over 9000 bytes" python3 -I -c '
import json, sys
last = open(sys.argv[1]).read().splitlines()[-1]
d = json.loads(last)
sys.exit(0 if "truncated" not in d and d["bag"] and len(d["party"]) == 6 and 9000 < len(last.encode()) <= 12288 else 1)' "$(log maxed-on)"
check "maxed: valid" snaps --lang en --ivs on --effect on "$(log maxed-on)"
check "maxed: the same fixture with IVs off fits with its bag, over 8000 bytes" run maxed-off "$HERE/continue.replay" "$OUT/maxfull.sav" ""
check "maxed off: valid" snaps --lang en --ivs off "$(log maxed-off)"
check "maxed off: a full bag, no truncation, over 8000 bytes" python3 -I -c '
import json, sys
last = open(sys.argv[1]).read().splitlines()[-1]
d = json.loads(last)
sys.exit(0 if "truncated" not in d and d["bag"] and len(last.encode()) > 8000 and len(d["bag"]["tms"]) > 50 else 1)' "$(log maxed-off)"
check "capped: the same snapshot cut at 8192 bytes (--companion-cap) passes" run maxed-cap "$HERE/continue.replay" "$OUT/maxfull.sav" "$ON" --companion-cap 8192
check "capped: valid, at most 8192 bytes" python3 -I -c '
import json, sys
lines = open(sys.argv[1]).read().splitlines()
sys.exit(0 if lines and all(len(l.encode()) <= 8192 for l in lines) and all(json.loads(l) for l in lines) else 1)' "$(log maxed-cap)"
check "capped: valid" snaps --lang en --ivs on --effect on "$(log maxed-cap)"
check "capped: the bag is dropped and \"truncated\":true follows it" has maxed-cap 'd.get("truncated") is True and d["bag"] is None and d["party"]'
check "capped: nothing else is dropped (six Pokemon, four moves each, ivs and evs)" has maxed-cap \
  'd.get("truncated") and len(d["party"]) == 6 and all(len(p["moves"]) == 4 and "ivs" in p for p in d["party"])'
fixture_out state-truncated.json maxed-cap 'd.get("truncated")'

# --- 6. the snapshot changes nothing -------------------------------------------------------
same_run() { # same_run NAME_A NAME_B: the same run log, trace and pictures
  cmp -s "$OUT/$1/run.log" "$OUT/$2/run.log" && cmp -s "$OUT/$1.trace" "$OUT/$2.trace" || return 1
  for png in "$OUT/$1"/*.png; do cmp -s "$png" "$OUT/$2/$(basename "$png")" || return 1; done
}
quiet_run() { # quiet_run NAME REPLAY [--companion-log PATH]
  mkdir -p "$OUT/$1"
  "$BUILD/esmeralda" --headless --mute --replay "$2" --replay-out "$OUT/$1" --trace "$OUT/$1.trace" "${@:3}" \
    > "$OUT/$1/stdout.log" 2> "$OUT/$1/stderr.log"
}
quiet_run menus-off "$ROOT/tests/route/menus.replay" &
quiet_run menus-on "$ROOT/tests/route/menus.replay" --companion-log "$OUT/menus-on.log" &
quiet_run gym-off "$ROOT/tests/route/first-gym.replay" &
quiet_run gym-on "$ROOT/tests/route/first-gym.replay" --companion-log "$OUT/gym-on.log" &
wait
check "non-interference: menus.replay, the same run log, trace and pictures with --companion-log" same_run menus-off menus-on
check "non-interference: first-gym.replay, the same run log, trace and pictures with --companion-log" same_run gym-off gym-on
check "non-interference: first-gym.replay passed and its snapshots are valid ($(wc -l < "$OUT/gym-on.log") of them)" \
  snaps --lang en --ivs off --effect off "$OUT/gym-on.log"
mkdir -p "$OUT/gym-on" && ln -sf "$OUT/gym-on.log" "$OUT/gym-on/snap.log"
check "non-interference: first-gym.replay's snapshots agree with the replay's own log (every battle, every party, every place)" \
  cross gym-on "$OUT/gym-on/stdout.log" --battles --maps
check "non-interference: first-gym.replay's snapshots hold a wild, a trainer and an other battle" python3 -I -c '
import json, sys
kinds = {json.loads(l)["battle"]["kind"] for l in open(sys.argv[1]) if json.loads(l)["scene"] == "battle"}
sys.exit(0 if kinds >= {"wild", "trainer", "other"} else 1)' "$OUT/gym-on.log"

# --- 7. the icons ------------------------------------------------------------------------------
if command -v gdb > /dev/null; then
  cat > "$OUT/icon.gdb" <<'EOF_GDB'
set pagination off
set confirm off
break companion_frame
run
set $buf = (unsigned char *)malloc(4096)
printf "ICON bulbasaur %d\n", (int)companion_state_icon(1, $buf, 4096)
set $i = 0
set $a = 0
while $i < 1056
  set $a = $a + $buf[$i]
  set $i = $i + 1
end
printf "SUM bulbasaur %d\n", $a
printf "ICON egg %d\n", (int)companion_state_icon(412, $buf, 4096)
printf "ICON unown-z %d\n", (int)companion_state_icon(437, $buf, 4096)
printf "ICON none %d\n", (int)companion_state_icon(0, $buf, 4096)
printf "ICON past-unown-z %d\n", (int)companion_state_icon(438, $buf, 4096)
printf "ICON huge %d\n", (int)companion_state_icon(100000, $buf, 4096)
printf "ICON small-buffer %d\n", (int)companion_state_icon(1, $buf, 1055)
printf "ICON null-buffer %d\n", (int)companion_state_icon(1, 0, 4096)
kill
quit
EOF_GDB
  timeout 120 gdb -batch -x "$OUT/icon.gdb" --args "$BUILD/esmeralda" --headless --mute --frames 30 \
    --companion-log "$OUT/icon.log" > "$OUT/icon.out" 2>&1 || true
  check "icons: bulbasaur, the egg and unown Z are 1056 bytes (32 of palette, 1024 of tiles)" \
    bash -c 'grep -qx "ICON bulbasaur 1056" "$1" && grep -qx "ICON egg 1056" "$1" && grep -qx "ICON unown-z 1056" "$1"' _ "$OUT/icon.out"
  check "icons: the data is not empty" bash -c '! grep -qx "SUM bulbasaur 0" "$1" && grep -q "^SUM bulbasaur [1-9]" "$1"' _ "$OUT/icon.out"
  check "icons: no icon for none, past Unown Z, a huge id, a small buffer or a null buffer" \
    bash -c 'for k in none past-unown-z huge small-buffer null-buffer; do grep -qx "ICON $k 0" "$1" || exit 1; done' _ "$OUT/icon.out"
  # the other pictures, against pret's own graphics tool (tests/companion/art.py)
  mkdir -p "$OUT/art"
  python3 -I "$HERE/art.py" gdb "$OUT/art" "$PRET" > "$OUT/art.gdb"
  timeout 120 gdb -batch -x "$OUT/art.gdb" --args "$BUILD/esmeralda" --headless --mute --frames 30 \
    --companion-log "$OUT/art.log" > "$OUT/art/art.out" 2>&1 || true
  check "art: the window frames, front pictures, item icons and trainer pictures are pret's bytes, and the refusals hold" \
    python3 -I "$HERE/art.py" check "$OUT/art" "$PRET"
else
  echo "SKIP icons and art: gdb is not installed"
fi

# --- 8. stat stages are held until the game asks the player again ---------------------------------------
if command -v gdb > /dev/null; then
  cat > "$OUT/stages.gdb" <<'EOF_GDB'
set pagination off
set confirm off
break companion_frame if gBattleMons[1].statStages[1] != 6 && gBattleMainFunc != 'battle_main.c'::HandleTurnActionSelectionState
commands 1
  silent
  if $_isvoid($buf)
    set $buf = (char *)malloc(16384)
  end
  set $n = (int)companion_state_build($buf, 16384, 9999)
  printf "EARLY %s\n", $buf
  continue
end
break companion_frame if gBattleMons[1].statStages[1] != 6 && gBattleMainFunc == 'battle_main.c'::HandleTurnActionSelectionState
commands 2
  silent
  if $_isvoid($buf)
    set $buf = (char *)malloc(16384)
  end
  set $n = (int)companion_state_build($buf, 16384, 9999)
  printf "LATE %s\n", $buf
  continue
end
run
quit
EOF_GDB
  printf '' > "$OUT/stages-gdb.settings"
  timeout 600 gdb -batch -x "$OUT/stages.gdb" --args "$BUILD/esmeralda" --headless --mute --save "$OUT/stages.sav" --settings "$OUT/stages-gdb.settings" \
    --replay "$HERE/stages.replay" --replay-out "$OUT/stages-gdb" --companion-log "$OUT/stages-gdb.log" > "$OUT/stages-gdb.out" 2>&1 || true
  check "stages: while the turn's messages are printing (the foe's stage is already -1 in the game), the snapshot has no stage ($(grep -c '^EARLY ' "$OUT/stages-gdb.out") samples)" \
    bash -c 'n=$(grep -c "^EARLY " "$1"); [[ $n -gt 0 ]] && ! grep "^EARLY " "$1" | grep -q "\"st\":"' _ "$OUT/stages-gdb.out"
  check "stages: when the game asks the player again, the snapshot has it ($(grep -c '^LATE ' "$OUT/stages-gdb.out") samples)" \
    bash -c 'n=$(grep -c "^LATE " "$1"); [[ $n -gt 0 ]] && ! grep "^LATE " "$1" | grep -qv "\"st\":\[-1,0,0,0,0,0,0\]"' _ "$OUT/stages-gdb.out"
else
  echo "SKIP stages: gdb is not installed"
fi

# --- 9. v2: the Hoenn map, and phone control's part of the snapshot ------------------------------------------------
# where.cell and where.marks (docs/COMPANION.md, "The Hoenn map") exist only with the PokeNav; the marks are the towns the save
# has visited and the two landmarks its flags allow, the cell is where the game's own function puts the icon.
VISITED=(flag:FLAG_VISITED_LITTLEROOT_TOWN flag:FLAG_VISITED_OLDALE_TOWN flag:FLAG_VISITED_PETALBURG_CITY
         flag:FLAG_VISITED_RUSTBORO_CITY flag:FLAG_VISITED_SLATEPORT_CITY flag:FLAG_VISITED_DEWFORD_TOWN)
fixture map flag:FLAG_SYS_POKENAV_GET "${VISITED[@]}" warp:MAP_ROUTE104:25:16
fixture mapfront flag:FLAG_SYS_POKENAV_GET "${VISITED[@]}" flag:FLAG_LANDMARK_BATTLE_FRONTIER flag:FLAG_LANDMARK_SOUTHERN_ISLAND warp:MAP_ROUTE104:25:16
fixture nomap "${VISITED[@]}" warp:MAP_ROUTE104:25:16
CONTROL='companion_control=on\ncompanion_pin=482916\n'
check "map: the replay on a save with the PokeNav and six visited places passes" run map "$HERE/map.replay" "$OUT/map.sav" ""
check "map: valid, and no ctl and no battler ids with phone control off" snaps --lang en --control off "$(log map)"
check "map: the marks are the sixteen towns and cities with the save's visited flags, no Frontier and no Southern Island, the cell a tile of the picture"   python3 -I "$HERE/expect_region.py" marks "$(log map)" "$OUT/map.sav" "$PRET"
check "map: the cell of Route 104 is the game's own answer, [1, 9] (the top of the route's column, under Rustboro)" has map \
  'd["where"] and d["where"]["map"] == "ROUTE 104" and d["where"]["cell"] == [1, 9]'
check "map: the visited places have f 1 and the others f 0" has map \
  'd["where"] and [m["f"] for m in d["where"]["marks"]][:3] == [1, 1, 1] and [m["f"] for m in d["where"]["marks"]].count(1) == 6'
check "map pt: the same on a Portuguese run, with the game's Portuguese names (VILA LITTLEROOT)" run map-pt "$HERE/map.replay" "$OUT/map.sav" "$PT"
check "map pt: valid, and the first mark is named in Portuguese" bash -c 'python3 -I "$1" --lang pt-BR --control off "$2" && python3 -I -c "
import json, sys
docs = [json.loads(l) for l in open(sys.argv[1])]
sys.exit(0 if any(d[\"where\"] and d[\"where\"].get(\"marks\") and d[\"where\"][\"marks\"][0][\"n\"].startswith(\"VILA\") for d in docs) else 1)" "$2"' _ "$CHECK" "$(log map-pt)"
check "frontier: the replay on a save with both landmark flags passes" run mapfront "$HERE/map.replay" "$OUT/mapfront.sav" ""
check "frontier: with their flags the Battle Frontier (f 1) and the Southern Island (f 0) are marked, 18 marks; without, 16" \
  bash -c 'python3 -I "$1" marks "$2" "$3" "$4" && python3 -I -c "
import json, sys
d = [json.loads(l) for l in open(sys.argv[1])][-1][\"where\"][\"marks\"]
sys.exit(0 if [m[\"s\"] for m in d][-2:] == [58, 73] and d[-2][\"f\"] == 1 and d[-1][\"f\"] == 0 and len(d) == 18 else 1)" "$2"' _ \
  "$HERE/expect_region.py" "$(log mapfront)" "$OUT/mapfront.sav" "$PRET"
check "nomap: the same save without the PokeNav passes" run nomap "$HERE/map.replay" "$OUT/nomap.sav" ""
check "nomap: valid, and no snapshot has a cell or marks (the v1.1 snapshot)" bash -c 'python3 -I "$1" --lang en --control off "$2" && python3 -I "$3" marks "$2" "$4" "$5"' _ \
  "$CHECK" "$(log nomap)" "$HERE/expect_region.py" "$OUT/nomap.sav" "$PRET"
check "nomap: ... and none has the word cell or marks at all" not grep -qE '"(cell|marks)"' "$(log nomap)"
check "positions: thirty places (towns, routes, caves, indoors, the sea, the S.S. Tidal): the icon is where pret's rules put it" \
  python3 -I "$HERE/expect_region.py" positions "$BUILD" "$OUT/positions" "$OUT/base.sav" "$PRET"
if command -v gdb > /dev/null; then
  mkdir -p "$OUT/region"
  python3 -I "$HERE/region.py" gdb "$OUT/region" > "$OUT/region/region.gdb"
  printf '' > "$OUT/region/settings.txt"
  timeout 120 gdb -batch -x "$OUT/region/region.gdb" --args "$BUILD/esmeralda" --headless --mute --frames 30 --settings "$OUT/region/settings.txt" \
    --companion-log "$OUT/region/region.log" > "$OUT/region/region.out" 2>&1 || true
  check "region: GET /api/region's answer is pret's own tiles, palette, map, grid and section rectangles (gbagfx, map.bin, the layout)" \
    python3 -I "$HERE/region.py" check "$OUT/region" "$PRET"
else
  echo "SKIP region: gdb is not installed"
fi
check "control on: the field replay with PHONE CONTROL on and its PIN in settings.txt passes" run ctl-on "$HERE/map.replay" "$OUT/map.sav" "$CONTROL" --companion-port 0
check "control on: every snapshot has ctl, k null in the field, and passes" snaps --lang en --control on "$(log ctl-on)"
check "control on: the first line of the settings log masks the PIN, and no file of the run but settings.txt holds it" bash -c \
  'grep -q "companion_pin=\*\*\*\*\*\*" "$1/stderr.log" && [[ -z "$(grep -rl 482916 "$1" | grep -v settings.txt)" ]]' _ "$OUT/ctl-on"
check "control off: the same run with PHONE CONTROL off: no ctl, no battler ids" bash -c 'grep -q "\"ctl\"" "$1" && exit 1; exit 0' _ "$(log map)"

if ((failed)); then echo "== companion state: FAILED (logs in $OUT)"; exit 1; fi
echo "== companion state: all passed"
