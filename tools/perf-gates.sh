#!/usr/bin/env bash
# The host gates a performance change must pass: its pixels and behaviour
# are the same as before (docs/NX_GAME.md, "Performance").
#   ppu     tools/ppu-gates.sh: p1 and g3 evidence byte for byte, the
#           first-gym route's log equal to docs/evidence/g1's, and
#           ESMERALDA_PPU_CHECK on the G2 segment
#   menus   tests/route/run.sh --menus --twice, the log and the screenshots
#           equal to docs/evidence/menus/
#   check-route, check-menus
#           ESMERALDA_PPU_CHECK=1 on the first-gym route and the menus
#           replay: no frame whose deferred lines differ
#   saves   tools/check-saves.sh: 0 failed (its contact sheets in
#           docs/evidence/g4 are put back afterwards)
#   settings
#           tests/settings/run.sh: the OPTION menu's port page and the
#           settings file
#   qol-ui  tests/qol-ui/run.sh: the QOL page's UI toggles ON (the bag's
#           L/R pockets, the move effectiveness icons) and OFF
#   qol     tests/qol/run.sh: the field, text and battle toggles of the QOL
#           page, each off (the original game) and on
#   qol-w2  tests/qol-w2/run.sh: QoL W2 (reusable TMs, trade evolutions
#           without trading, forget HMs), each off and on
#   qol-w3b tests/qol-w3b/run.sh: QoL W3 items 9-16, each off and on
#   qol-w3a tests/qol-w3a/run.sh: QoL W3 items 1 to 8, each off and on
#   wide-battles2
#           tests/wide-battles2/run.sh: the widescreen battle cases the routes
#           never reach (move backgrounds, doubles, the level-up banner,
#           Safari, Battle Frontier, contests), from test fixtures
#   qol-fanfare
#           tests/qol-fanfare/run.sh: INSTANT TEXT and the fanfare waits,
#           off and on, at 1x and 8x
#   companion
#           tests/companion/run.sh: the LAN companion app (the server alone, the
#           snapshot builder, both together over sockets, the server OFF)
#   easychat-sort
#           tests/easychat-sort/run.sh: the Easy Chat picker's alphabetical
#           lists and groups in English (pret's order) and Portuguese (the
#           catalog's text, ignoring case and accents), against the lists
#           tools/translation/easychat_order.py computes; the save holds IDs
# usage: tools/perf-gates.sh [BUILD_DIR]     (needs ESMERALDA_ROM)
# Each gate's output is in $WORK/<gate>.log.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
WORK="$(mktemp -d)"
echo "logs in $WORK"

ppu() { "$ROOT/tools/ppu-gates.sh" "$BUILD"; }
menus() {
  "$ROOT/tests/route/run.sh" --menus --twice "$BUILD" "$WORK/menus" || return 1
  diff "$ROOT/docs/evidence/menus/run.log" "$WORK/menus/run1/run.log" || return 1
  python3 -I - "$ROOT/docs/evidence/menus" "$WORK/menus/run1" <<'EOF_PY'
import pathlib, sys
from PIL import Image
evidence, new = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
shots = sorted(evidence.glob("*.png"))
bad = [e.name for e in shots
       if list(Image.open(e).convert("RGB").getdata()) != list(Image.open(new / e.name).convert("RGB").getdata())]
print(f"menus screenshots: {len(shots)} compared, {len(bad)} differ {bad}")
sys.exit(1 if bad or not shots else 0)
EOF_PY
}
# ESMERALDA_PPU_CHECK draws every line twice; a replay draws only the frames
# a screenshot reads, so this checks those frames.
check_replay() {
  mkdir -p "$WORK/check-$1"
  ESMERALDA_PPU_CHECK=1 "$BUILD/esmeralda" --headless --replay "$ROOT/tests/route/$1.replay" \
    --replay-out "$WORK/check-$1" > "$WORK/check-$1.out" 2>&1
  local status=$?
  grep 'ESMERALDA_PPU_CHECK' "$WORK/check-$1.out"
  [[ $status -eq 0 ]] && grep -q 'ESMERALDA_PPU_CHECK: 0 frame(s)' "$WORK/check-$1.out"
}
check-route() { check_replay first-gym; }
check-menus() { check_replay menus; }
saves() {
  "$ROOT/tools/check-saves.sh" "$BUILD" > "$WORK/saves.out" 2>&1
  local status=$?
  git -C "$ROOT" checkout -q -- docs/evidence/g4
  tail -3 "$WORK/saves.out"
  [[ $status -eq 0 ]] && grep -q '^== 0 failed' "$WORK/saves.out"
}

settings() { "$ROOT/tests/settings/run.sh" "$BUILD" "$WORK/settings"; }
qol-ui() { "$ROOT/tests/qol-ui/run.sh" "$BUILD" "$WORK/qol-ui"; }
qol() { "$ROOT/tests/qol/run.sh" "$BUILD" "$WORK/qol"; }
qol-w3b() { "$ROOT/tests/qol-w3b/run.sh" "$BUILD" "$WORK/qol-w3b"; }
qol-w2() { "$ROOT/tests/qol-w2/run.sh" "$BUILD" "$WORK/qol-w2"; }
qol-w3a() { "$ROOT/tests/qol-w3a/run.sh" "$BUILD" "$WORK/qol-w3a"; }
qol-fanfare() { "$ROOT/tests/qol-fanfare/run.sh" "$BUILD" "$WORK/qol-fanfare"; }
companion() { "$ROOT/tests/companion/run.sh" "$BUILD" "$WORK/companion"; }
easychat-sort() { "$ROOT/tests/easychat-sort/run.sh" "$BUILD" "$WORK/easychat-sort"; }

wide-battles2() { "$ROOT/tests/wide-battles2/run.sh" "$BUILD" "$WORK/wide-battles2"; }

gates=(ppu menus check-route check-menus saves settings qol-ui qol qol-w2 qol-w3b qol-w3a wide-battles2 qol-fanfare easychat-sort companion)
for gate in "${gates[@]}"; do
  ( $gate > "$WORK/$gate.log" 2>&1; echo $? > "$WORK/$gate.status" ) &
done
wait
fail=0
for gate in "${gates[@]}"; do
  if [[ "$(cat "$WORK/$gate.status")" == 0 ]]; then echo "$gate: PASS"; else echo "$gate: FAIL ($WORK/$gate.log)"; fail=1; fi
done
exit $fail
