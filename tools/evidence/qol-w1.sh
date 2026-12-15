#!/usr/bin/env bash
# QoL wave 1, the UI part (docs/NEXT.md): runs tests/qol-ui/run.sh and keeps its
# pictures and the boot.log lines that show each toggle's decisions in
# docs/evidence/qol-w1/:
#   qol-page*.png        the QOL page OFF, ON, and ON in Portuguese
#   bag-*.png            the bag after R (POKe BALLS) and after L from ITEMS
#                        (KEY ITEMS), L/R BAG POCKET ON
#   moves-V-CASE.png     the move menu with EFFECTIVENESS ON, V = en (wide),
#                        gba (240 wide) or pt (Portuguese, wide), CASE =
#                        taillow (no effect), lotad (not very), geodude (super)
#   moves-off-CASE.png   the same frames with the toggle OFF: the original game
#   runs.txt             the checks and the log lines
#   tools/evidence/qol-w1.sh [BUILD_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="$ROOT/docs/evidence/qol-w1"
WORK="$(mktemp -d)"
CHECKS="$(mktemp)"
trap 'rm -rf "$WORK" "$CHECKS"' EXIT

"$ROOT/tests/qol-ui/run.sh" "$BUILD" "$WORK" > "$CHECKS"
rm -rf "$OUT"
mkdir -p "$OUT"
cp "$WORK/option/qol-page.png" "$OUT/qol-page.png"
cp "$WORK/option/qol-page-on.png" "$OUT/qol-page-on.png"
cp "$WORK/option-pt/qol-page-on.png" "$OUT/qol-page-on-pt.png"
cp "$WORK/bag-on/bag-r.png" "$OUT/bag-r.png"
cp "$WORK/bag-on/bag-l-wrap.png" "$OUT/bag-l-wrap.png"
for case in taillow lotad geodude; do
  for v in en gba pt; do cp "$WORK/moves-$v-$case.png" "$OUT/moves-$v-$case.png"; done
  for shot in "$WORK/route-en-shots/$case"-*.png; do
    if cmp -s "$shot" "$WORK/moves-en-$case.png"; then cp "$WORK/route-off-shots/${shot##*/}" "$OUT/moves-off-$case.png"; fi
  done
done
{
  echo "# tools/evidence/qol-w1.sh on $(git -C "$ROOT" rev-parse --short=10 HEAD) ($(date -u +%F))"
  echo
  sed 's/^/    /' "$CHECKS"
  echo
  echo "## Toggles (option.replay)"
  grep -h '^scene: qol' "$WORK/option/stderr.log" | sed 's/^/    /'
  echo
  echo "## L/R in the bag (bag.replay ON, then bag-remap.replay with X bound to R)"
  grep -h '^qol: bag' "$WORK/bag-on/stderr.log" "$WORK/bag-remap/stderr.log" | sed 's/^/    /'
  for v in en gba pt; do
    echo
    echo "## Icons on the first-gym route, $v: each decision, with how many times it was drawn"
    sed -n 's/^qol: \(effectiveness .*\) at frame .*/\1/p' "$WORK/route-$v/stderr.log" | sort | uniq -c | sort -rn \
      | sed 's/^/    /'
  done
} > "$OUT/runs.txt"
ls "$OUT"
