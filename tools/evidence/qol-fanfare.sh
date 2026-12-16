#!/usr/bin/env bash
# INSTANT TEXT and the fanfares (docs/NEXT.md): tests/qol-fanfare/run.sh on a
# host build, then its pictures and logs in docs/evidence/qol-fanfare/:
#   item-found.png          the POKe BALL's "found one", the fanfare playing
#   item-put-away-off.png   8 frames after A without the toggle: still "found one"
#   item-put-away-on.png    8 frames after A with it: "put away", the fanfare playing
#   berry-picked.png        the berry tree's "picked" text
#   candy-stats-on.png      a RARE CANDY's stats window during the level-up fanfare
#   frames.txt              the frames from each message to the player's next
#                           step, off and on, at 1x and 8x
#   qol-lines.txt           every "qol: fanfare" line of the runs
#   gate.txt                the gate's output
#   nx-boot-qol.txt         the NRO's boot.log lines under Ryujinx (kept; made by hand)
#   tools/evidence/qol-fanfare.sh [BUILD_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="$ROOT/docs/evidence/qol-fanfare"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

"$ROOT/tests/qol-fanfare/run.sh" "$BUILD" "$WORK/run" > "$WORK/gate.txt"
mkdir -p "$OUT"
find "$OUT" -mindepth 1 ! -name nx-boot-qol.txt -delete
R="$WORK/run"
cp "$WORK/gate.txt" "$OUT/gate.txt"
cp "$R/item-1x-on/found.png" "$OUT/item-found.png"
cp "$R/item-1x-off/put-away.png" "$OUT/item-put-away-off.png"
cp "$R/item-1x-on/put-away.png" "$OUT/item-put-away-on.png"
cp "$R/berry-1x-on/picked.png" "$OUT/berry-picked.png"
cp "$R/candy-1x-on/stats.png" "$OUT/candy-stats-on.png"
span() { awk -v a="# $2" -v b="# $3" '$0 ~ a"$" { s = $1 } $0 ~ b"$" { print $1 - s; exit }' "$R/$1/run.log"; }
{
  echo "scenario: frames from the message to the player's next step (off on), and to the music back (on)"
  for speed in 1x 8x; do
    echo "berry $speed: picked to free $(span berry-$speed-off picked free) $(span berry-$speed-on picked free), to the music $(span berry-$speed-on picked 'music back')"
    echo "item $speed: found to free $(span item-$speed-off found free) $(span item-$speed-on found free), to the music $(span item-$speed-on found 'music back')"
    echo "candy $speed: level to stats $(span candy-$speed-off grew stats) $(span candy-$speed-on grew stats), to the music $(span candy-$speed-on grew 'music back')"
  done
  echo "route: first-gym.replay with INSTANT TEXT on, $(awk '/PASS$/ { print $1; exit }' "$R/route-on/run.log") frames"
} > "$OUT/frames.txt"
for run in "$R"/*/; do
  { grep -h "^qol: fanfare" "$run/stderr.log" 2> /dev/null || true; } | sed "s|^|$(basename "$run"): |"
done > "$OUT/qol-lines.txt"
cat "$OUT/frames.txt"
tail -1 "$OUT/gate.txt"
