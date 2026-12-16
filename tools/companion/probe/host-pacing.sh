#!/usr/bin/env bash
# PROBE tooling (docs/COMPANION.md, section 3.1): does a server thread disturb the host's frame pacing?
# Windowed runs under Xvfb, 3 rounds of A (no thread, frame times only), B (thread idle),
# C (thread + 100 requests/s), D (thread + as fast as possible), each paced to 59.73 fps.
# usage: tools/companion/probe/host-pacing.sh OUT_DIR [BUILD_DIR]     (needs ESMERALDA_ROM, xvfb-run)
# Frame times come from the probe's own CSV (COMPANION_PROBE_CSV): the host has no frames.csv.
set -u
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
OUT=${1:?usage: host-pacing.sh OUT_DIR [BUILD_DIR]}
BUILD=${2:-$ROOT/build/dev}
FRAMES=${FRAMES:-1800}
HERE="$ROOT/tools/companion/probe"
mkdir -p "$OUT"
run() { # name port load-rate load-threads
  local name=$1 port=$2 rate=$3 thr=${4:-4}
  rm -f "$OUT/$name.sav"
  COMPANION_PROBE_CSV="$OUT/$name.csv" xvfb-run -a -s "-screen 0 1280x720x24" \
    "$BUILD/esmeralda" --mute --frames "$FRAMES" --companion-probe "$port" --settings "$OUT/s.txt" \
    --save "$OUT/$name.sav" > "$OUT/$name.out" 2>&1 &
  local pid=$!
  if [[ $port != 0 && $rate != none ]]; then
    sleep 8
    python3 "$HERE/loadgen.py" "http://127.0.0.1:$port/" "$rate" 15 "$thr" > "$OUT/$name.load" 2>&1
  fi
  wait "$pid"
}
for rep in 1 2 3; do
  run "A$rep" 0 none
  run "B$rep" 38481 none
  run "C$rep" 38482 100 4
  run "D$rep" 38483 0 4
done
WIN=480:1380 python3 "$HERE/frame-csv-stats.py" "$OUT"/*.csv > "$OUT/summary.txt"
cat "$OUT/summary.txt"
