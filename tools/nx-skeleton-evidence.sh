#!/usr/bin/env bash
# Rerun the skeleton's Ryujinx evidence into docs/evidence/nx-skeleton/:
# 60 s at 1x handheld and docked, a fast-forward + underrun + quit run, and
# one screenshot per mode. Screenshots get their own short runs: Ryujinx's
# F8 capture stalls the guest (a 274 ms frame docked), which would land in
# the measured frames.
#
# usage: tools/nx-skeleton-evidence.sh   (after tools/build-nx-skeleton.sh)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EV="$HOME/.cache/esmeralda-nx/ryu-evidence"
OUT="$ROOT/docs/evidence/nx-skeleton"
mkdir -p "$OUT"

load=$(cut -d' ' -f1 /proc/loadavg)
echo "host load average at start: $load ($(nproc) cpus)"

run() { # label stats-file ryu-run args...
  local label=$1 stats=$2
  shift 2
  "$ROOT/tools/ryu-run.sh" "$@" > /dev/null
  cp "$EV/$label/guest-logs/boot.log" "$OUT/$label-boot.log"
  {
    echo "# tools/ryu-run.sh $*"
    echo "# host load average before the run: $load"
    head -3 "$EV/$label/summary.txt"
    grep '^host cpu:' "$EV/$label/summary.txt"
    "$ROOT/tools/frame-stats.py" --min-fps 59.5 --max-p99 17.5 "$EV/$label/guest-logs/frames.csv" || true
  } > "$OUT/$stats"
  cat "$OUT/$stats"
  load=$(cut -d' ' -f1 /proc/loadavg)
}

run ev-handheld handheld-60s.txt --flags "frames=3800" ev-handheld 150 "sleep:1"
run ev-docked docked-60s.txt --docked --flags "frames=3800" ev-docked 150 "sleep:1"
# 1x ~10 s, ZR held 20 s (FF), 1x again, ZL held 2 s (audio starved), then
# A+Up held for a screenshot of the key boxes, Plus+Minus to quit.
run ev-ff ff.txt ev-ff 150 \
  "sleep:10 down:o sleep:20 up:o sleep:5 down:q sleep:2 up:q sleep:5 down:z down:Up sleep:1 up:z up:Up sleep:2 down:equal down:minus sleep:2 up:equal up:minus"

"$ROOT/tools/ryu-run.sh" --flags "frames=900" ev-shot-handheld 90 "sleep:5 down:o sleep:1 shot:handheld up:o" > /dev/null
"$ROOT/tools/ryu-run.sh" --docked --flags "frames=900 filter=nearest" ev-shot-docked 90 "sleep:5 shot:docked-nearest" > /dev/null
cp "$EV/ev-shot-handheld/handheld.png" "$OUT/handheld-sharp-ff.png"
cp "$EV/ev-shot-docked/docked-nearest.png" "$OUT/docked-nearest.png"
ls -l "$OUT"
