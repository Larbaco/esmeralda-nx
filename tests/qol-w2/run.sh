#!/usr/bin/env bash
# QoL W2 (patches 0240-0243, docs/FEATURES.md, "The QOL page"), headless:
#   page    the QOL page's three W2 rows set ON, then in Portuguese;
#           settings.txt keeps them and the log has each change
#   then, from the menus replay's save in Petalburg made into a W2 fixture
#   (w2-save.py: an ONIX knowing STRENGTH, a KADABRA, TM06, a METAL COAT and
#   a RARE CANDY), each scenario with every toggle off (the original game: no
#   "qol:" line) and with its toggle on (the replay asserts the change, the
#   log has the action):
#   tm      REUSABLE TMS (the Mart does not buy TM06; teaching keeps it),
#           FORGET HMS (ONIX forgets STRENGTH for TOXIC)
#   evo     NO-TRADE EVOS (METAL COAT used on ONIX; KADABRA evolves at the
#           RARE CANDY's level-up)
#   off     every toggle written off, and each scenario with the other
#           scenario's toggles on: the same run as with none
# usage: tests/qol-w2/run.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="${2:-$ROOT/build/qol-w2}"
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
    --replay "$ROOT/tests/qol-w2/$2.replay" --replay-out "$OUT/$1" > "$OUT/$1/stdout.log" 2> "$OUT/$1/stderr.log"
}
logged() { grep -q "^qol: $2 at frame" "$OUT/$1/stderr.log"; }
quiet() { ! grep -q '^qol:' "$OUT/$1/stderr.log"; }
differ() { ! cmp -s "$1" "$2"; }
same_run() { # same_run A B: the same run log and pictures
  cmp -s "$OUT/$1/run.log" "$OUT/$2/run.log" || return 1
  for png in "$OUT/$1"/*.png; do cmp -s "$png" "$OUT/$2/$(basename "$png")" || return 1; done
}

check "page: page.replay passes" play page page "" ""
for key in reusable_tms trade_evolutions forget_hms; do
  check "page: settings.txt says qol_$key=on" grep -qx "qol_$key=on" "$OUT/page/settings.txt"
  check "page: qol_$key=on logged" grep -q "^scene: qol_$key=on" "$OUT/page/stderr.log"
done
check "page: Portuguese labels" differ "$OUT/page/option-qol-w2-on.png" "$OUT/page/option-qol-w2-pt.png"

check "base: tests/route/menus.replay passes" "$BUILD/esmeralda" --headless \
  --replay "$ROOT/tests/route/menus.replay" --replay-out "$OUT/base" > "$OUT/base.log" 2>&1
SAVE="$OUT/w2.sav"
python3 -I "$ROOT/tests/qol-w2/w2-save.py" "$OUT/base/replay.sav" "$SAVE"

check "tm off: passes (STRENGTH kept, TACKLE forgotten, TM06 used up)" play tm-off tm "$SAVE" ""
check "tm off: no qol line" quiet tm-off
check "reusable TMs: passes (TM06 kept)" play tm-reusable tm "$SAVE" 'qol_reusable_tms=on\n'
check "reusable TMs: the Mart refused it" logged tm-reusable 'reusable TM TM06 not sold'
check "reusable TMs: teaching kept it" logged tm-reusable 'reusable TM TM06 kept'
check "reusable TMs: the bag shows no quantity" differ "$OUT/tm-off/bag-tms.png" "$OUT/tm-reusable/bag-tms.png"
check "reusable TMs: the clerk's answer differs" differ "$OUT/tm-off/sell-answer.png" "$OUT/tm-reusable/sell-answer.png"
check "forget HMs: passes (STRENGTH forgotten)" play tm-forget tm "$SAVE" 'qol_forget_hms=on\n'
check "forget HMs: logged" logged tm-forget 'forget HM STRENGTH allowed'
check "forget HMs: no \"can't be forgotten\" box" differ "$OUT/tm-off/forget-strength.png" "$OUT/tm-forget/forget-strength.png"
check "tm both on: passes" play tm-both tm "$SAVE" 'qol_reusable_tms=on\nqol_forget_hms=on\n'

check "evo off: passes (METAL COAT not usable, KADABRA at 4)" play evo-off evo "$SAVE" ""
check "evo off: no qol line" quiet evo-off
check "no-trade evos: passes (STEELIX, ALAKAZAM)" play evo-on evo "$SAVE" 'qol_trade_evolutions=on\n'
check "no-trade evos: METAL COAT logged" logged evo-on 'trade evolution ONIX -> STEELIX, item METAL_COAT'
check "no-trade evos: level-up logged" logged evo-on 'trade evolution KADABRA -> ALAKAZAM, level up'

ALL_OFF='qol_reusable_tms=off\nqol_trade_evolutions=off\nqol_forget_hms=off\n'
check "off: tm with every W2 toggle written off passes" play tm-all-off tm "$SAVE" "$ALL_OFF"
check "off: the same tm run as with none" same_run tm-off tm-all-off
check "off: evo with every W2 toggle written off passes" play evo-all-off evo "$SAVE" "$ALL_OFF"
check "off: the same evo run as with none" same_run evo-off evo-all-off
check "other: tm with NO-TRADE EVOS on passes" play tm-other tm "$SAVE" 'qol_trade_evolutions=on\n'
check "other: the same tm run as with none" same_run tm-off tm-other
check "other: evo with REUSABLE TMS and FORGET HMS on passes" play evo-other evo "$SAVE" \
  'qol_reusable_tms=on\nqol_forget_hms=on\n'
check "other: the same evo run as with none" same_run evo-off evo-other

if ((failed)); then echo "== qol-w2: FAILED (logs in $OUT)"; exit 1; fi
echo "== qol-w2: all passed"
