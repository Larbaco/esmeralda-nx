#!/usr/bin/env bash
# Widescreen battles 2 (docs/WIDESCREEN.md, "Battles beyond the routes"): runs
# tests/wide-battles2/run.sh and keeps in docs/evidence/wide-battles2/ the
# replays' screenshots, each the wide frame (284, --wide-debug: an undrawn
# margin cell would be magenta) beside the GBA one (--narrow):
#   anim-X-sN-60.png     each move animation 60 frames after it starts
#                        (case-anim.sh: X = A..G, N = the move's slot)
#   double-*.png         the double battle's move menu and target cursor,
#                        EFFECTIVENESS ON
#   levelup-*.png        the level-up banner sliding in, then its box
#   safari-*.png         the Safari action menu, GO NEAR, a BALL
#   frontier-*, contest-*, multi-*.png   those cases' screenshots
#   before-*.png         with BEFORE_BUILD: the move backgrounds before patch
#                        0093 (left) and after (right), wide frames
#   checks.txt           the test's output: every check and its numbers
#   scenes.txt           the boot.log scene lines of the move backgrounds
#   tools/evidence/wide-battles2.sh [BUILD_DIR] [BEFORE_BUILD]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
BEFORE="${2:+$(realpath "$2")}"
OUT="$ROOT/docs/evidence/wide-battles2"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

status=0
"$ROOT/tests/wide-battles2/run.sh" "$BUILD" "$WORK/run" > "$WORK/checks.txt" 2>&1 || status=1
rm -rf "$OUT"
mkdir -p "$OUT"
grep -v '^logs in\|^evidence sheets' "$WORK/checks.txt" | sed "s|$WORK/run|OUT|g" > "$OUT/checks.txt"
for f in "$WORK"/run/sheets/*.png; do
  case "$(basename "$f")" in
    anim-*-30.png) ;;
    *) cp "$f" "$OUT/" ;;
  esac
done
grep -h '^scene: battle: move background' "$WORK"/run/anim-*/trace.err | sed 's/ at frame.*//' | sort -u \
  > "$OUT/scenes.txt"

# Before patch 0093: the same animations' screenshots from BEFORE_BUILD (the
# leads whose runs it survives: A, C, D; B, E, F and G crash before patches
# 0067-0068), beside the build's, wide frames only.
if [[ -n "$BEFORE" ]]; then
  for c in A C D; do
    dir="$WORK/before-$c"
    mkdir -p "$dir"
    "$BEFORE/esmeralda" --headless --save "$WORK/run/anim-$c.sav" --replay "$ROOT/tests/wide-battles2/anim.replay" \
      --replay-out "$dir" > /dev/null 2>&1 || true
    for shot in "$dir"/s*-60.png; do
      [[ -e "$shot" ]] || continue
      python3 -I - "$shot" "$WORK/run/anim-$c/trace/$(basename "$shot")" "$OUT/before-$c-$(basename "$shot")" <<'EOF_PY'
import sys
from PIL import Image
a, b = Image.open(sys.argv[1]).convert("RGB"), Image.open(sys.argv[2]).convert("RGB")
s = Image.new("RGB", (a.width + 4 + b.width, a.height), (255, 255, 255))
s.paste(a, (0, 0))
s.paste(b, (a.width + 4, 0))
s.save(sys.argv[3])
EOF_PY
    done
  done
fi
ls "$OUT" | wc -l
grep -c '^PASS' "$OUT/checks.txt" | sed 's/^/PASS lines: /'
grep '^FAIL' "$OUT/checks.txt" || true
exit $status
