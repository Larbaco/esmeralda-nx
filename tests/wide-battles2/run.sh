#!/usr/bin/env bash
# Widescreen battles, the cases the routes never reach (docs/WIDESCREEN.md, "Battles
# beyond the routes"), headless, each from a test fixture made from the menus
# replay's save by tools/save-fixture.py (nothing is shipped or committed):
# the cases are the case-*.sh files beside this one (each says what it plays).
# For each case a --trace run plays the replay; then a default run with
# --wide-debug and a --narrow run capture the battle frames (from 160 frames
# before CB2_InitBattle to the return to the field, every STEP), the frames
# within 3 of a width change, 40 frames after each move background loads,
# and the case's extra callbacks' frames; tools/check-battle-margins.py
# checks them (center = --narrow, pillarbox, wide, undrawn, border,
# switch). Each case's replay screenshots go side by side, wide | narrow,
# in OUT/sheets/ (tools/evidence/wide-battles2.sh keeps them).
# usage: tests/wide-battles2/run.sh [BUILD_DIR] [OUT_DIR] [CASE...]
#   (needs ESMERALDA_ROM; CASE limits the run to those cases)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
HERE="$ROOT/tests/wide-battles2"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="${2:-$ROOT/build/wide-battles2}"
ONLY=("${@:3}")
rm -rf "$OUT"
mkdir -p "$OUT/sheets"
failed=0

check() { # check NAME COMMAND...
  if "${@:2}"; then echo "PASS $1"; else echo "FAIL $1"; failed=1; fi
}
wanted() { [[ ${#ONLY[@]} -eq 0 ]] || [[ " ${ONLY[*]} " == *" $1 "* ]]; }

echo "base: tests/route/menus.replay"
"$BUILD/esmeralda" --headless --replay "$ROOT/tests/route/menus.replay" --replay-out "$OUT/base" \
  > "$OUT/base.log" 2>&1
SAVE="$OUT/base/replay.sav"
fixture() { python3 -I "$ROOT/tools/save-fixture.py" "$SAVE" "$OUT/$1.sav" "${@:2}"; }

# frames TRACE STEP LOG EXTRA_CALLBACKS: the frame numbers to capture.
frames() {
  python3 -I - "$@" <<'EOF_PY'
import re, sys
trace, step, log, extra = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4]
extra = re.compile(extra) if extra else None
want, start, wide, last = set(), None, None, 0
for line in open(trace):
    if line.startswith("#"):
        continue
    parts = line.split()
    frame, callback, is_wide = int(parts[0]), parts[1], parts[-1]
    last = frame
    if callback == "CB2_InitBattle" and start is None:
        start = frame - 160
    elif start is not None and (callback.startswith("CB2_ReturnToField") or callback == "CB2_EvolutionSceneUpdate"):
        want.update(range(start, frame + 8, step))
        start = None
    if wide is not None and is_wide != wide:
        want.update(range(frame - 3, frame + 4))
    wide = is_wide
    if extra and extra.search(callback):
        want.update(range(frame, frame + 120, step))
if start is not None:
    want.update(range(start, last, step))
for line in open(log, errors="replace"):
    m = re.match(r"scene: battle: move background \d+.* at frame (\d+)", line)
    if m:
        want.update(int(m.group(1)) + d for d in (20, 40, 80))
print("\n".join(str(f) for f in sorted(f for f in want if f > 0)))
EOF_PY
}

# sheets DIR_WIDE DIR_NARROW PREFIX: each replay screenshot, wide | narrow.
sheets() {
  python3 -I - "$@" "$OUT/sheets" <<'EOF_PY'
import pathlib, sys
from PIL import Image
wide, narrow, prefix, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), sys.argv[3], pathlib.Path(sys.argv[4])
for w in sorted(wide.glob("*.png")):
    n = narrow / w.name
    if not n.exists():
        continue
    a, b = Image.open(w).convert("RGB"), Image.open(n).convert("RGB")
    s = Image.new("RGB", (a.width + 4 + b.width, max(a.height, b.height)), (255, 255, 255))
    s.paste(a, (0, 0))
    s.paste(b, (a.width + 4, 0))
    s.save(out / f"{prefix}-{w.name}")
EOF_PY
}

# play CASE REPLAY SAVE STEP [EXTRA_CALLBACKS] [SETTINGS_LINES]: the case's
# three runs and the margin checks. Its trace run's log is OUT/CASE/trace.
play() {
  local name=$1 replay=$2 save=$3 step=$4 extra=${5:-} lines=${6:-} dir="$OUT/$1"
  mkdir -p "$dir"
  printf '%b' "$lines" > "$dir/settings.txt"
  local common=(--headless --save "$save" --settings "$dir/settings.txt" --replay "$HERE/$replay.replay")
  if ! "$BUILD/esmeralda" "${common[@]}" --replay-out "$dir/trace" --trace "$dir/trace.txt" \
      > "$dir/trace.out" 2> "$dir/trace.err"; then
    echo "FAIL $name: $replay.replay ($(grep -m1 FAIL "$dir/trace.out" || tail -1 "$dir/trace.out"))"
    failed=1
    return 1
  fi
  echo "PASS $name: $replay.replay ($(tail -1 "$dir/trace/run.log"))"
  mapfile -t want < <(frames "$dir/trace.txt" "$step" "$dir/trace.err" "$extra")
  local first kind
  for ((first = 0; first < ${#want[@]}; first += 8000)); do
    for kind in wide narrow; do
      local shots=() f opt=--wide-debug
      [[ $kind == narrow ]] && opt=--narrow
      mkdir -p "$dir/$kind"
      for f in "${want[@]:first:8000}"; do shots+=(--shot "$f:$dir/$kind/$(printf 'f%06d' "$f").png"); done
      "$BUILD/esmeralda" "${common[@]}" --replay-out "$dir/r-$kind-$first" "$opt" "${shots[@]}" \
        > "$dir/$kind-$first.out" 2>&1 &
    done
    wait
  done
  check "$name: margins (${#want[@]} frames)" \
    python3 -I "$ROOT/tools/check-battle-margins.py" --wide "$dir/wide" --narrow "$dir/narrow" --trace "$dir/trace.txt"
  sheets "$dir/r-wide-0" "$dir/r-narrow-0" "$name"
}
logged() { grep -q "$2" "$OUT/$1/trace.err"; }
logged_count() { grep -c "$2" "$OUT/$1/trace.err" || true; }

# The cases, each a file: its fixture, its play and its own checks.
for case_file in "$HERE"/case-*.sh; do
  # shellcheck source=/dev/null
  source "$case_file"
done

echo "evidence sheets: $(ls "$OUT/sheets" | wc -l) in $OUT/sheets"
exit $failed
