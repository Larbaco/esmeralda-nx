#!/usr/bin/env bash
# Regenerates docs/evidence/p1/*.png: one headless run, the same scripted
# keys as the evidence was made with.
#   tools/evidence/p1.sh [BUILD_DIR]     (needs ESMERALDA_ROM)
#
# Frames (native numbering; mGBA shows the same picture later, see
# tools/oracle/match_frames.py):
#   120   copyright screen
#   1100  title screen, after START at 600 skips the intro
#   1250  main menu, after START at 1150
#   2100  Birch's new-game speech, after A at 1300 on NEW GAME
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${1:-$ROOT/build/dev}"
OUT="$ROOT/docs/evidence/p1"
SAVE="$(mktemp -d)/evidence.sav"
mkdir -p "$OUT"
"$BUILD/esmeralda" --headless --save "$SAVE" --frames 2100 \
  --press START@600 --press START@1150 --press A@1300 \
  --shot "120:$OUT/f0120-copyright.png" \
  --shot "1100:$OUT/f1100-title.png" \
  --shot "1250:$OUT/f1250-main-menu.png" \
  --shot "2100:$OUT/f2100-birch-speech.png"
rm -rf "$(dirname "$SAVE")"
ls -l "$OUT"
