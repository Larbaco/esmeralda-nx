#!/usr/bin/env bash
# QoL W1, field/text/battle (docs/NEXT.md): tests/qol/run.sh on a host build,
# then its pictures and logs in docs/evidence/qol-w1-field/:
#   page-*        the QOL page (defaults, every row on, scrolled, Portuguese)
#   text-*        the nurse's first page 20 frames in, off and INSTANT TEXT
#   repel-*       a Repel wearing off, off and with REPEL PROMPT (the prompt,
#                 then YES)
#   pc-*          B with a Pokemon held on an empty box slot, off and with
#                 PC: B DROPS
#   bars-*        the healthbox after a hit at each BAR SPEED
#   qol-lines.txt every "qol" scene line of the runs with a toggle on
#   gate.txt      the gate's output
#   tools/evidence/qol-w1-field.sh [BUILD_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="$ROOT/docs/evidence/qol-w1-field"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

"$ROOT/tests/qol/run.sh" "$BUILD" "$WORK/run" > "$WORK/gate.txt"
rm -rf "$OUT"
mkdir -p "$OUT"
cp "$WORK/gate.txt" "$OUT/gate.txt"
cp "$WORK/run/page/option-qol.png" "$OUT/page-defaults.png"
cp "$WORK/run/page/option-qol-on.png" "$OUT/page-on.png"
cp "$WORK/run/page/option-qol-scrolled.png" "$OUT/page-scrolled.png"
cp "$WORK/run/page/option-qol-pt.png" "$OUT/page-pt.png"
cp "$WORK/run/text-off/nurse-20.png" "$OUT/text-off.png"
cp "$WORK/run/text-instant/nurse-20.png" "$OUT/text-instant.png"
cp "$WORK/run/repel-off/repel-wore-off.png" "$OUT/repel-off.png"
cp "$WORK/run/repel-on/repel-wore-off.png" "$OUT/repel-prompt.png"
cp "$WORK/run/repel-on/repel-used.png" "$OUT/repel-used.png"
cp "$WORK/run/pc-off/pc-after-b.png" "$OUT/pc-off.png"
cp "$WORK/run/pc-on/pc-after-b.png" "$OUT/pc-drop.png"
for speed in normal fast instant; do cp "$WORK/run/bars-$speed/hit.png" "$OUT/bars-$speed.png"; done
for run in "$WORK"/run/*/; do
  { grep -hE "^(scene: )?qol" "$run/stderr.log" 2> /dev/null || true; } | sed "s|^|$(basename "$run"): |"
done > "$OUT/qol-lines.txt"
tail -1 "$OUT/gate.txt"
