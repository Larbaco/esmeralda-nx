#!/usr/bin/env bash
# QoL W3 items 1 to 8 (docs/NEXT.md): tests/qol-w3a/run.sh on a host build,
# then its pictures and logs in docs/evidence/qol-w3a/:
#   <scenario>-<shot>.png  every screenshot of every scenario, off and on
#                          (the menus replay's own, the base save, are left out)
#   qol-lines.txt          every "qol" line of every scenario
#   gate.txt               the gate's output
#   tools/evidence/qol-w3a.sh [BUILD_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="$ROOT/docs/evidence/qol-w3a"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

"$ROOT/tests/qol-w3a/run.sh" "$BUILD" "$WORK/run" > "$WORK/gate.txt"
rm -rf "$OUT"
mkdir -p "$OUT"
cp "$WORK/gate.txt" "$OUT/gate.txt"
for run in "$WORK"/run/*/; do
  name="$(basename "$run")"
  [[ "$name" == base ]] && continue
  for shot in "$run"*.png; do
    [[ -e "$shot" ]] && cp "$shot" "$OUT/$name-$(basename "$shot")"
  done
  { grep -hE "^(scene: )?qol" "$run/stderr.log" 2> /dev/null || true; } | sed "s|^|$name: |"
done > "$OUT/qol-lines.txt"
tail -1 "$OUT/gate.txt"
