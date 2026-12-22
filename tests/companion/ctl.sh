#!/usr/bin/env bash
# Phone control on the host build (docs/COMPANION.md, "The input path", "The judgement of a command", "Tests and evidence"): a wild battle and a double battle won from HTTP
# commands, every refusal, the logs, and the proof that the game cannot tell the phone's taps from button presses (the key log of
# the HTTP run, replayed as plain buttons, gives the same game). tests/companion/ctl.py does the work; this script makes its base
# save. The key stream of the single battle is left in OUT/run/single-keys.replay for tests/companion/run-nx.sh.
# usage: tests/companion/ctl.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM)
set -uo pipefail
: "${ESMERALDA_ROM:?set ESMERALDA_ROM to the game ROM}"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="$(realpath -m "${2:-$ROOT/build/companion-ctl}")"
rm -rf "$OUT"
mkdir -p "$OUT"
"$HERE/make-field-save.sh" "$BUILD" "$OUT/base" > "$OUT/base.log" 2>&1 || { echo "FAIL ctl: the base save (see $OUT/base.log)"; exit 1; }
python3 -I "$HERE/ctl.py" "$BUILD" "$OUT/base/base.sav" "$OUT/run" all
