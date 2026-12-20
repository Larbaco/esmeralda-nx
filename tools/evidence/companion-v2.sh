#!/usr/bin/env bash
# The companion's v2 evidence (docs/COMPANION.md 11.15), from a host build, regenerable: the transcripts of what the tests proved,
# in docs/evidence/companion-v2/ (text only, nothing of the game's art):
#   ctl.txt         tests/companion/ctl.sh: a wild battle and a double battle won from HTTP, every refusal, the key stream replayed as
#                   plain buttons (the same game), the logs' checks, what the executor costs a frame
#   ctl-state.txt   tests/companion/ctl-state.sh: the executor against pret's own controller variables, the battle types, the target
#                   cycle, the kill's game-thread half
#   region.txt      GET /api/region against gbagfx and pret's tables, byte for byte
#   map.txt         where.marks against the save's flags and GetMapsecType, the icon's cell at 30 places against the sections' rectangles
#   net.txt         tests/companion/net.sh's PASS lines for phone control (the auth limits, the POST routes, the fuzz)
# The player's private pictures (the map with the game's art) are made by tools/companion/render-region.py and never committed.
#   tools/evidence/companion-v2.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM and gdb)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="${2:-$ROOT/docs/evidence/companion-v2}"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/companion-v2-evidence.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$OUT"
redact() { sed -E "s#$WORK#WORK#g; s#$ROOT#REPO#g; s#[0-9]+\\.[0-9]+\\.[0-9]+\\.[0-9]+#192.0.2.7#g"; }

"$ROOT/tests/companion/ctl.sh" "$BUILD" "$WORK/ctl" 2>&1 | redact > "$OUT/ctl.txt" || true
"$ROOT/tests/companion/ctl-state.sh" "$BUILD" "$WORK/ctl-state" 2>&1 | redact > "$OUT/ctl-state.txt" || true

mkdir -p "$WORK/region" "$WORK/map"
"$ROOT/tests/companion/make-field-save.sh" "$BUILD" "$WORK/base" > /dev/null
python3 -I "$ROOT/tests/companion/region.py" gdb "$WORK/region" > "$WORK/region/region.gdb"
printf '' > "$WORK/region/settings.txt"
timeout 120 gdb -batch -x "$WORK/region/region.gdb" --args "$BUILD/esmeralda" --headless --mute --frames 30 --settings "$WORK/region/settings.txt" \
  --companion-log "$WORK/region/region.log" > "$WORK/region/region.out" 2>&1 || true
python3 -I "$ROOT/tests/companion/region.py" check "$WORK/region" "$BUILD/pret" 2>&1 | redact > "$OUT/region.txt" || true

python3 -I "$ROOT/tools/save-fixture.py" "$WORK/base/base.sav" "$WORK/map/map.sav" flag:FLAG_SYS_POKENAV_GET flag:FLAG_VISITED_LITTLEROOT_TOWN \
  flag:FLAG_VISITED_OLDALE_TOWN flag:FLAG_VISITED_PETALBURG_CITY flag:FLAG_VISITED_RUSTBORO_CITY flag:FLAG_VISITED_SLATEPORT_CITY \
  flag:FLAG_VISITED_DEWFORD_TOWN warp:MAP_ROUTE104:25:16
printf '' > "$WORK/map/settings.txt"
"$BUILD/esmeralda" --headless --mute --save "$WORK/map/map.sav" --settings "$WORK/map/settings.txt" --replay "$ROOT/tests/companion/map.replay" \
  --replay-out "$WORK/map/out" --companion-log "$WORK/map/snap.log" > "$WORK/map/stdout.log" 2>&1
{
  python3 -I "$ROOT/tests/companion/expect_region.py" marks "$WORK/map/snap.log" "$WORK/map/map.sav" "$BUILD/pret"
  python3 -I "$ROOT/tests/companion/expect_region.py" positions "$BUILD" "$WORK/map/positions" "$WORK/base/base.sav" "$BUILD/pret"
} 2>&1 | redact > "$OUT/map.txt" || true
"$ROOT/tests/companion/net.sh" "$WORK/net" > "$WORK/net.log" 2>&1 || true
{ grep -E 'auth_test|fuzz-parse|ctl-|check\(s\) failed|^FAIL' "$WORK/net.log"; echo "checks: $(grep -c '^PASS' "$WORK/net.log") passed, $(grep -c '^FAIL' "$WORK/net.log") failed"; } | redact > "$OUT/net.txt"
echo "wrote $OUT: $(ls "$OUT" | tr '\n' ' ')"
