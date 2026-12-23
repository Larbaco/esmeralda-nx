#!/usr/bin/env bash
# QoL W3, part two (patches 0230-0233; docs/FEATURES.md, "The QOL page"), headless. Each scenario is played
# with every toggle off (the original game: no "qol:" line) and with its
# toggle on (the replay asserts the change, the log has the action):
#   page      the QOL page's nine rows and EVENT TICKETS (asked, declined,
#             given, given again: nothing), English and Portuguese
#   title     EVENT TICKETS from the title screen's OPTION: faded, A asks nothing
#   intro     SKIP INTRO: the title screen at frame 38, not after the intro
#   party     PARTY/PC MENUS: SELECT swaps, NICKNAME renames; QUICK SAVE
#   pcmenu    PARTY/PC MENUS: MOVE POKEMON first in the PC
#   warp      FAST WARPS: a door and a mat, in fewer frames
#   poison    POISON: 1 HP
#   berries   QUICK BERRIES: pick, plant and water without the questions
#   blender   QUICK BERRIES: the blender's berries thrown in at once
#   matchcall REMATCH CALLS: CALVIN's chat call dropped
#   bagpc     FULL BAG TO PC: a hidden POTION with the ITEMS pocket full
#   relearn   PARTY RELEARN: GROWL relearned for a HEART SCALE
#   all on / all off: every W3 toggle on, then written off
# The fixtures are made from the menus replay's save by fixture.py.
# usage: tests/qol-w3b/run.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="${2:-$ROOT/build/qol-w3b}"
HERE="$ROOT/tests/qol-w3b"
rm -rf "$OUT"
mkdir -p "$OUT"
failed=0

check() { # check NAME COMMAND...
  if "${@:2}"; then echo "PASS $1"; else echo "FAIL $1"; failed=1; fi
}
play() { # play NAME SCRIPT SAVE SETTINGS: the replay passes (SAVE "" for a clean start)
  mkdir -p "$OUT/$1"
  printf '%b' "$4" > "$OUT/$1/settings.txt"
  "$BUILD/esmeralda" --headless ${3:+--save "$3"} --settings "$OUT/$1/settings.txt" \
    --replay "$HERE/$2.replay" --replay-out "$OUT/$1" > "$OUT/$1/stdout.log" 2> "$OUT/$1/stderr.log"
}
differ() { ! cmp -s "$1" "$2"; }
logged() { grep -q "^qol: $2" "$OUT/$1/stderr.log"; }
quiet() { ! grep -q '^qol:' "$OUT/$1/stderr.log"; }
fixture() { python3 -I "$HERE/fixture.py" "$SAVE" "$OUT/$1.sav" "${@:2}"; }
# The frame of a run log's "# TEXT" line.
at() { awk -v text="# $2" '$0 ~ text"$" { print $1; exit }' "$OUT/$1/run.log"; }
off_on() { # off_on NAME SCRIPT SAVE KEY WHAT: the scenario off (quiet) and on (logged WHAT)
  check "$1 off: passes" play "$1-off" "$2" "$3" ""
  check "$1 off: no qol line" quiet "$1-off"
  check "$1 on: passes" play "$1-on" "$2" "$3" "qol_$4=on\n"
  check "$1 on: logged" logged "$1-on" "$5"
}

check "base: tests/route/menus.replay passes" "$BUILD/esmeralda" --headless \
  --replay "$ROOT/tests/route/menus.replay" --replay-out "$OUT/base" > "$OUT/base.log" 2>&1
SAVE="$OUT/base/replay.sav"
SCENES="var:VAR_PETALBURG_CITY_STATE:1 var:VAR_SCOTT_PETALBURG_ENCOUNTER:1"
fixture relearn item:ITEM_HEART_SCALE:2 nomove:0:MOVE_GROWL
fixture poison status:0:8:2
fixture berries $SCENES item:ITEM_WAILMER_PAIL:1 item:ITEM_CHERI_BERRY:1 \
  tree:BERRY_TREE_ROUTE_104_ORAN_2:5:ITEM_ORAN_BERRY:3 tree:BERRY_TREE_ROUTE_104_SOIL_3:0:NONE:0 \
  tree:BERRY_TREE_ROUTE_104_PECHA:1:ITEM_PECHA_BERRY:0
fixture blender warp:MAP_LILYCOVE_CITY_CONTEST_LOBBY:27:10 item:ITEM_POKEBLOCK_CASE:1 item:ITEM_CHERI_BERRY:3
fixture matchcall flag:FLAG_HAS_MATCH_CALL flag:FLAG_REGISTERED_CALVIN
fixture bagpc $SCENES fillitems:30

check "page: page.replay passes" play page page "$SAVE" ""
for key in party_pc_shortcuts skip_intro quick_save fast_warps poison_survive quick_berries \
           rematch_calls_only full_bag_to_pc party_relearn; do
  check "page: settings.txt says qol_$key=on" grep -qx "qol_$key=on" "$OUT/page/settings.txt"
  check "page: qol_$key=on logged" grep -q "^scene: qol_$key=on" "$OUT/page/stderr.log"
done
check "page: EVENT TICKETS is not a setting" eval '! grep -q ticket "$OUT/page/settings.txt"'
check "page: the tickets asked, declined, given" eval 'grep "^qol: event tickets" "$OUT/page/stderr.log" | sed "s/ at frame.*//" | head -9 | diff -q - "$HERE/tickets.txt"'
check "page: the question replaces the header" differ "$OUT/page/tickets-row.png" "$OUT/page/tickets-ask.png"
check "page: Portuguese labels" differ "$OUT/page/w3b-rows-on.png" "$OUT/page/w3b-rows-pt.png"
check "title: page-title.replay passes (no ticket asked)" play title page-title "" ""
check "title: nothing given" quiet title

check "intro off: passes (the title after the intro)" play intro-off intro "" ""
check "intro off: no qol line" quiet intro-off
check "intro on: passes (the title by frame 60)" play intro-on intro "" 'qol_skip_intro=on\n'
check "intro on: logged" logged intro-on 'skip intro'

check "party off: passes (SELECT does nothing, the game asks to overwrite)" play party-off party "$SAVE" ""
check "party off: no qol line" quiet party-off
check "party on: passes (swapped, renamed, saved at once)" play party-on party "$SAVE" \
  'qol_party_pc_shortcuts=on\nqol_quick_save=on\n'
for what in 'party select: switch from slot 0' 'party select: swap with slot 1' 'party nickname, slot 0' 'quick save'; do
  check "party on: '$what' logged" logged party-on "$what"
done
check "party on: the save has Wurmple first, renamed A" python3 -I - "$ROOT/tools/save-facts.py" \
  "$OUT/party-on/replay.sav" <<'EOF_PY'
import runpy, struct, sys
layout = runpy.run_path(sys.argv[1])
_, blocks = layout["newest_slot"](sys.argv[2])
mon = blocks["SaveBlock1"][0x238:0x238 + 100]
sys.exit(0 if mon[8:10] == bytes([0xBB, 0xFF]) else 1)
EOF_PY

off_on pcmenu pcmenu "$SAVE" party_pc_shortcuts 'pc menu: MOVE POKEMON first'
check "pcmenu: the menu's order differs" differ "$OUT/pcmenu-off/pc-menu.png" "$OUT/pcmenu-on/pc-menu.png"

off_on warp warp "$SAVE" fast_warps 'fast warp: fade out'
check "warp on: two warps 80 frames sooner" test "$(at warp-on 'warps done')" -le "$(( $(at warp-off 'warps done') - 80 ))"

off_on poison poison "$OUT/poison.sav" poison_survive 'poison left slot 0 at 1 HP'
off_on berries berries "$OUT/berries.sav" quick_berries 'quick berries: tree 11'
check "berries on: all three trees" eval '[[ $(grep -c "^qol: quick berries: tree" "$OUT/berries-on/stderr.log") == 3 ]]'
off_on blender blender "$OUT/blender.sav" quick_berries 'quick berries: 3 berries thrown at once'
check "blender on: spinning 100 frames sooner" test \
  "$(( $(at blender-on 'blender spin') - $(at blender-on 'blender start') ))" -le \
  "$(( $(at blender-off 'blender spin') - $(at blender-off 'blender start') - 100 ))"
off_on matchcall matchcall "$OUT/matchcall.sav" rematch_calls_only 'match call skipped'
off_on bagpc bagpc "$OUT/bagpc.sav" full_bag_to_pc 'full bag: item 13 sent to the PC'
off_on relearn relearn "$OUT/relearn.sav" party_relearn 'party relearn: learned, HEART SCALE paid, slot 0'

ALL_ON='qol_party_pc_shortcuts=on\nqol_skip_intro=on\nqol_quick_save=on\nqol_fast_warps=on\nqol_poison_survive=on\n'
ALL_ON+='qol_quick_berries=on\nqol_rematch_calls_only=on\nqol_full_bag_to_pc=on\nqol_party_relearn=on\n'
check "all on: party.replay passes with every W3 toggle on" play party-all party "$SAVE" "$ALL_ON"
check "all on: relearn.replay passes with every W3 toggle on" play relearn-all relearn "$OUT/relearn.sav" "$ALL_ON"
ALL_OFF="${ALL_ON//=on/=off}"
for scene in party warp berries; do
  save="$SAVE"; [[ $scene == berries ]] && save="$OUT/berries.sav"
  check "off: $scene with every W3 toggle written off passes" play "$scene-all-off" "$scene" "$save" "$ALL_OFF"
  check "off: $scene, the same run log as with none" cmp -s "$OUT/$scene-off/run.log" "$OUT/$scene-all-off/run.log"
done

if ((failed)); then echo "== qol-w3b: FAILED (logs in $OUT)"; exit 1; fi
echo "== qol-w3b: all passed"
