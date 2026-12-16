#!/usr/bin/env bash
# The Easy Chat picker's order (patch 0262, docs/TRANSLATION.md): the gate
# tests/easychat-sort/run.sh on a host build, then its pictures and the order
# in docs/evidence/easychat-sort/:
#   pt-BR/*.png, en/*.png   the picker in group mode (the groups, the MOVES 1
#                           group, scrolled) and in alphabet mode (the
#                           keyboard, the letters A, E and C, C scrolled)
#   letters.txt             how many words each letter lists in each language
#   pt-BR-lists.txt         the word IDs of every list the Portuguese picker built
#   gate.txt                the gate's output
#   tools/evidence/easychat-sort.sh [BUILD_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="$ROOT/docs/evidence/easychat-sort"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

"$ROOT/tests/easychat-sort/run.sh" "$BUILD" "$WORK/run" > "$WORK/gate.txt"
PRET="$(sed -n 's/^PRET_DIR:PATH=//p' "$BUILD/CMakeCache.txt" 2>/dev/null)"
[[ -n "$PRET" && -d "$PRET" ]] || PRET="$BUILD/pret"
rm -rf "$OUT"
mkdir -p "$OUT/en" "$OUT/pt-BR"
cp "$WORK/gate.txt" "$OUT/gate.txt"
for lang in en pt-BR; do
  cp "$WORK/run/evidence-$lang"/*.png "$OUT/$lang/"
done
python3 -I "$ROOT/tools/translation/easychat_order.py" summary "$PRET" > "$OUT/letters.txt"
python3 -I "$ROOT/tools/translation/easychat_order.py" list "$PRET" --lang pt-BR > "$OUT/pt-BR-lists.txt"
echo "evidence in $OUT"
