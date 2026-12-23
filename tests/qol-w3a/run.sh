#!/usr/bin/env bash
# QoL W3, part one (patches 0250-0259; docs/FEATURES.md, "The QOL page"), headless. From the menus replay's
# save in Petalburg, fixtures made by fixture.py, each scenario with every
# toggle off (the original game: no "qol:" line) and with its toggle on (the
# replay asserts the change, the log has the action). The scenarios are the
# sections beside this script (field.sh, party.sh, summary.sh, battle.sh).
# usage: tests/qol-w3a/run.sh [BUILD_DIR] [OUT_DIR] [SECTION...]   (needs ESMERALDA_ROM)
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="${2:-$ROOT/build/qol-w3a}"
shift $(($# > 2 ? 2 : $#))
SECTIONS=("$@")
((${#SECTIONS[@]})) || SECTIONS=(page field party summary battle)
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
logged() { grep -q "^qol: $2" "$OUT/$1/stderr.log"; }
quiet() { ! grep -q '^qol:' "$OUT/$1/stderr.log"; }
differ() { ! cmp -s "$1" "$2"; }
same() { cmp -s "$1" "$2"; }
fixture() { # fixture NAME ARGS...: $OUT/NAME.sav from the base save
  python3 -I "$HERE/fixture.py" "$SAVE" "$OUT/$1.sav" "${@:2}"
}

check "base: tests/route/menus.replay passes" "$BUILD/esmeralda" --headless \
  --replay "$ROOT/tests/route/menus.replay" --replay-out "$OUT/base" > "$OUT/base.log" 2>&1
SAVE="$OUT/base/replay.sav"

for section in "${SECTIONS[@]}"; do
  [[ -f "$HERE/$section.sh" ]] || { echo "FAIL no section $section"; failed=1; continue; }
  # shellcheck source=/dev/null
  source "$HERE/$section.sh"
done

if ((failed)); then echo "== qol-w3a: FAILED (logs in $OUT)"; exit 1; fi
echo "== qol-w3a: all passed"
