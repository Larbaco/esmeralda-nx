#!/usr/bin/env bash
# PROBE tooling (docs/COMPANION.md, section 3.2): frames.csv of the NRO in Ryujinx, two rounds of
# A (no probe), B (probe idle), C (probe + 100 requests/s), D (probe + as fast as possible),
# each run under the Ryujinx lock, then tools/frame-stats.py on frames 700 and later.
# usage: tools/companion/probe/ryu-series.sh OUT_DIR
set -u
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
HERE="$ROOT/tools/companion/probe"
export OUT_BASE=${1:?usage: ryu-series.sh OUT_DIR}
BASE="--save sdmc:/switch/esmeralda-nx/companion-probe.sav --frames 4200 --press START@600 --press START@1150 --press A@1300"
for f in $(seq 2140 30 4100); do BASE+=" --press A@$f"; done
one() { OUT="$OUT_BASE/$1" flock /tmp/esmeralda-ryujinx.lock "$HERE/ryu-probe.sh" "$@"; }
for round in 1 2; do
  one "A$round" 170 "$BASE" 38480
  one "B$round" 170 "$BASE --companion-probe 38480" 38480
  one "C$round" 170 "$BASE --companion-probe 38480" 38480 45 100 40
  one "D$round" 170 "$BASE --companion-probe 38480" 38480 45 0 40
done
for d in "$OUT_BASE"/[ABCD]*/; do
  echo "== $(basename "$d") $(grep -h '^host cpu' "$d/summary.txt")"
  python3 "$ROOT/tools/frame-stats.py" --warmup 700 "$d/guest-logs/frames.csv" | grep -E "^1x|dt ms|late ms|over 17.5"
done > "$OUT_BASE/summary.txt"
cat "$OUT_BASE/summary.txt"
