#!/usr/bin/env bash
# G3 (docs/GOAL.md): regenerates docs/evidence/g3/*.png and checks the
# widescreen frames with tools/check-margins.py.
#   tools/evidence/g3.sh [BUILD_DIR]     (needs ESMERALDA_ROM)
#
# One route (tools/evidence/g3_route.py): a new game to Littleroot, the
# house, the rival's house, Route 101 (Birch, the first battle, a wild
# battle in the grass), Oldale, the start menu, Oldale's west edge. Four
# runs of it: one to find where the width changes (--trace), then the
# default widescreen run (--wide-debug), the reference run (--wide-check)
# and the GBA's frames (--narrow), each capturing every second frame of
# every walk and every frame around each width change.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${1:-$ROOT/build/dev}"
OUT="$ROOT/docs/evidence/g3"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
ROUTE="$ROOT/tools/evidence/g3_route.py"
END="$(python3 "$ROUTE" --end)"
mapfile -t presses < <(python3 "$ROUTE")

run() { # run NAME [options...]
  local name=$1; shift
  rm -f "$WORK/$name.sav" "$WORK/$name.sav.rtc"
  "$BUILD/esmeralda" --headless --save "$WORK/$name.sav" --frames "$END" "${presses[@]}" "$@" 2> >(grep -v LZ77UnComp >&2)
}

run trace --trace "$WORK/trace.txt"
frames() {
  python3 "$ROUTE" --walks | while read -r first last; do seq "$first" 2 "$last"; done
  awk '!/^#/ { if (NR > 2 && $NF != wide) for (f = $1 - 3; f <= $1 + 3; f++) print f; wide = $NF }' "$WORK/trace.txt"
  python3 "$ROUTE" --checkpoints | cut -d' ' -f1
}
mapfile -t want < <(frames | sort -n | uniq)
for kind in wide check narrow; do
  mkdir -p "$WORK/$kind"
  shots=()
  for f in "${want[@]}"; do shots+=(--shot "$f:$WORK/$kind/$(printf 'f%05d' "$f").png"); done
  case $kind in
    wide) run "$kind" --wide-debug "${shots[@]}" & ;;
    check) run "$kind" --wide-debug --wide-check "${shots[@]}" & ;;
    narrow) run "$kind" --narrow "${shots[@]}" & ;;
  esac
done
wait
echo "${#want[@]} frames"
python3 "$ROOT/tools/check-margins.py" --wide "$WORK/wide" --check "$WORK/check" --narrow "$WORK/narrow" \
  --trace "$WORK/trace.txt"

mkdir -p "$OUT"
rm -f "$OUT"/*.png
python3 "$ROUTE" --checkpoints | while read -r frame name; do
  cp "$WORK/wide/$(printf 'f%05d' "$frame").png" "$OUT/$(printf 'f%05d' "$frame")-$name.png"
done
cp "$WORK/trace.txt" "$OUT/trace.txt"
ls "$OUT" | wc -l
