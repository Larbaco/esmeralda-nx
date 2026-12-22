#!/usr/bin/env bash
# INSTANT TEXT and the fanfare waits (docs/FEATURES.md "INSTANT TEXT and the
# fanfares"), headless. Each scenario is played with the toggle off (the
# original game: the player waits the fanfare out, no "qol:" line) and on
# (the message is answered while the fanfare plays, the music resumes after
# it), at 1x and at 8x (ZR seven times before the title):
#   berry   a berry tree, then a second one during the first fanfare
#   item    a POKe BALL on Route 104: "found one", then "put away"
#   candy   a RARE CANDY's level-up stats (the party menu's own fanfare wait)
#   route   tests/route/first-gym.replay with the toggle on: every fanfare
#           wait on the way to the Stone Badge, the music playing at the end
# The fixtures are made from the menus replay's save by tests/qol-w3b/fixture.py
# and tests/qol-w3a/fixture.py.
# usage: tests/qol-fanfare/run.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="${2:-$ROOT/build/qol-fanfare}"
HERE="$ROOT/tests/qol-fanfare"
rm -rf "$OUT"
mkdir -p "$OUT"
failed=0

check() { # check NAME COMMAND...
  if "${@:2}"; then echo "PASS $1"; else echo "FAIL $1"; failed=1; fi
}
play() { # play NAME SCRIPT SAVE SETTINGS
  mkdir -p "$OUT/$1"
  printf '%b' "$4" > "$OUT/$1/settings.txt"
  "$BUILD/esmeralda" --headless ${3:+--save "$3"} --settings "$OUT/$1/settings.txt" \
    --replay "$2" --replay-out "$OUT/$1" > "$OUT/$1/stdout.log" 2> "$OUT/$1/stderr.log"
}
logged() { grep -q "^qol: fanfare wait skipped ($2)" "$OUT/$1/stderr.log"; }
quiet() { ! grep -q '^qol: fanfare' "$OUT/$1/stderr.log"; }
# The frames between two "# TEXT" lines of a run log.
span() { awk -v a="# $2" -v b="# $3" '$0 ~ a"$" { s = $1 } $0 ~ b"$" { print $1 - s; exit }' "$OUT/$1/run.log"; }
differ() { ! cmp -s "$1" "$2"; }

check "base: tests/route/menus.replay passes" "$BUILD/esmeralda" --headless \
  --replay "$ROOT/tests/route/menus.replay" --replay-out "$OUT/base" > "$OUT/base.log" 2>&1
SAVE="$OUT/base/replay.sav"
SCENES="var:VAR_PETALBURG_CITY_STATE:1 var:VAR_SCOTT_PETALBURG_ENCOUNTER:1"
python3 -I "$ROOT/tests/qol-w3b/fixture.py" "$SAVE" "$OUT/berry.sav" $SCENES \
  tree:BERRY_TREE_ROUTE_104_ORAN_2:5:ITEM_ORAN_BERRY:3 tree:BERRY_TREE_ROUTE_104_SOIL_3:5:ITEM_CHERI_BERRY:2
python3 -I "$ROOT/tests/qol-w3b/fixture.py" "$SAVE" "$OUT/item.sav" $SCENES \
  clearflag:FLAG_ITEM_ROUTE_104_POKE_BALL warp:MAP_ROUTE104:30:53
python3 -I "$ROOT/tests/qol-w3a/fixture.py" "$SAVE" "$OUT/candy.sav" --item RARE_CANDY:1

declare -A SONG=([berry]=MUS_OBTAIN_BERRY [item]=MUS_OBTAIN_ITEM [candy]=MUS_LEVEL_UP)
for scene in berry item candy; do
  { echo "press ZR 7"; cat "$HERE/$scene.replay"; } > "$OUT/$scene-8x.replay"
  for speed in 1x 8x; do
    script="$HERE/$scene.replay"; [[ $speed == 8x ]] && script="$OUT/$scene-8x.replay"
    check "$scene $speed off: passes (the fanfare waited out)" play "$scene-$speed-off" "$script" "$OUT/$scene.sav" ""
    check "$scene $speed off: no qol line" quiet "$scene-$speed-off"
    check "$scene $speed on: passes (answered during the fanfare, the music back after it)" \
      play "$scene-$speed-on" "$script" "$OUT/$scene.sav" 'qol_instant_text=on\n'
    check "$scene $speed on: ${SONG[$scene]} logged" logged "$scene-$speed-on" "${SONG[$scene]}"
  done
done
check "berry on: both trees' fanfares logged" eval '[[ $(grep -c "^qol: fanfare wait skipped (MUS_OBTAIN_BERRY)" "$OUT/berry-1x-on/stderr.log") == 2 ]]'
check "berry on: free 30 frames after the message at most" test "$(span berry-1x-on picked free)" -le 30
check "berry off: free after the fanfare (120 frames)" test "$(span berry-1x-off picked free)" -ge 120
check "item on: free 30 frames after the message at most" test "$(span item-1x-on found free)" -le 30
check "item off: free after the fanfare (160 frames)" test "$(span item-1x-off found free)" -ge 120
check "item: A shows \"put away\" only with the toggle" differ "$OUT/item-1x-off/put-away.png" "$OUT/item-1x-on/put-away.png"
check "candy on: the stats 30 frames after the level at most" test "$(span candy-1x-on grew stats)" -le 30
check "candy off: the stats after the fanfare (80 frames)" test "$(span candy-1x-off grew stats)" -ge 80

{ cat "$ROOT/tests/route/first-gym.replay"; printf 'wait 600\nexpect !bgm_paused & !se2_playing & !task:sound.c:Task_Fanfare\n'; } \
  > "$OUT/route.replay"
check "route on: first-gym.replay passes with INSTANT TEXT, the music playing at the end" \
  play route-on "$OUT/route.replay" "" 'qol_instant_text=on\n'
for song in MUS_LEVEL_UP MUS_OBTAIN_ITEM MUS_OBTAIN_TMHM MUS_OBTAIN_BADGE; do
  check "route on: $song logged" logged route-on "$song"
done

if ((failed)); then echo "== qol-fanfare: FAILED (logs in $OUT)"; exit 1; fi
echo "== qol-fanfare: all passed"
