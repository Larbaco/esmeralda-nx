#!/usr/bin/env bash
# G7 (docs/GOAL.md): battles fill the 284-wide frame. Checks the battle
# frames of both replays with tools/check-battle-margins.py and regenerates
# docs/evidence/g7/ (tools/evidence/g7_checkpoints.txt: frames of the menus
# replay, the wide frame beside the narrow one).
#   tools/evidence/g7.sh [BUILD_DIR]     (needs ESMERALDA_ROM)
#
# For each replay (tests/route/menus.replay, every 2nd battle frame;
# tests/route/first-gym.replay, every 6th): a --trace run finds the battles
# (from 160 frames before CB2_InitBattle, the field's transition, to the
# return to the field) and the width changes, then the default run with
# --wide-debug and a --narrow run capture those frames and every frame
# within 3 of a width change.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${1:-$ROOT/build/dev}"
OUT="$ROOT/docs/evidence/g7"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# frames TRACE STEP [CHECKPOINTS]: the frame numbers to capture.
frames() {
  python3 -I - "$@" <<'EOF_PY'
import sys
lines = [l.split() for l in open(sys.argv[1]) if not l.startswith("#")]
step = int(sys.argv[2])
want, start, wide = set(), None, None
if len(sys.argv) > 3:
    want.update(int(l.split()[0]) for l in open(sys.argv[3]) if l.strip() and not l.startswith("#"))
for parts in lines:
    frame, callback, is_wide = int(parts[0]), parts[1], parts[-1]
    if callback == "CB2_InitBattle" and start is None:
        start = frame - 160
    elif start is not None and (callback.startswith("CB2_ReturnToField") or callback == "CB2_EvolutionSceneUpdate"):
        want.update(range(start, frame + 8, step))
        start = None
    if wide is not None and is_wide != wide:
        want.update(range(frame - 3, frame + 4))
    wide = is_wide
print("\n".join(str(f) for f in sorted(f for f in want if f > 0)))
EOF_PY
}

check() { # check NAME STEP [CHECKPOINTS]
  local name=$1 step=$2 dir="$WORK/$1"
  mkdir -p "$dir/trace" "$dir/wide" "$dir/narrow"
  "$BUILD/esmeralda" --headless --replay "$ROOT/tests/route/$name.replay" --replay-out "$dir/trace" \
    --trace "$dir/trace.txt" > "$dir/trace.out" 2>&1
  mapfile -t want < <(frames "$dir/trace.txt" "$step" "${@:3}")
  # A run takes at most 8192 --shot (platform/main.c MAX_SHOTS): a run per
  # chunk of 8000, all at once.
  local first kind
  for ((first = 0; first < ${#want[@]}; first += 8000)); do
    for kind in wide narrow; do
      local shots=() f
      for f in "${want[@]:first:8000}"; do shots+=(--shot "$f:$dir/$kind/$(printf 'f%06d' "$f").png"); done
      local opt=--wide-debug
      [[ $kind == narrow ]] && opt=--narrow
      "$BUILD/esmeralda" --headless --replay "$ROOT/tests/route/$name.replay" --replay-out "$dir/r-$kind-$first" \
        "$opt" "${shots[@]}" > "$dir/$kind-$first.out" 2>&1 &
    done
  done
  wait
  echo "== $name: ${#want[@]} frames"
  python3 "$ROOT/tools/check-battle-margins.py" --wide "$dir/wide" --narrow "$dir/narrow" --trace "$dir/trace.txt"
}

status=0
check menus 2 "$ROOT/tools/evidence/g7_checkpoints.txt" || status=1
# The checkpoints: menus replay frames, wide beside narrow.
mkdir -p "$OUT"
rm -f "$OUT"/*.png
while read -r frame name; do
  [[ -z "$frame" || "$frame" == \#* ]] && continue
  f="$(printf 'f%06d' "$frame")"
  python3 -I - "$WORK/menus/wide/$f.png" "$WORK/menus/narrow/$f.png" "$OUT/$f-$name.png" <<'EOF_PY'
import sys
from PIL import Image
wide, narrow = Image.open(sys.argv[1]).convert("RGB"), Image.open(sys.argv[2]).convert("RGB")
sheet = Image.new("RGB", (wide.width + 4 + narrow.width, wide.height), (255, 255, 255))
sheet.paste(wide, (0, 0))
sheet.paste(narrow, (wide.width + 4, 0))
sheet.save(sys.argv[3])
EOF_PY
done < "$ROOT/tools/evidence/g7_checkpoints.txt"
check first-gym 6 || status=1
ls "$OUT" | wc -l
exit $status
