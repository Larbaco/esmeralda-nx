#!/usr/bin/env bash
# Plays tests/translation/slice.replay in a build and keeps its screenshots:
# the title to OLDALE TOWN, with a screenshot of each translated screen.
#   tests/translation/slice.sh BUILD_DIR OUT_DIR      (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "$1")"; OUT="$(realpath -m "$2")"
rm -rf "$OUT"; mkdir -p "$OUT"
printf 'language=pt-BR\n' > "$OUT/settings.txt"
"$BUILD/esmeralda" --headless --settings "$OUT/settings.txt" --replay "$ROOT/tests/translation/slice.replay" --replay-out "$OUT" | tail -3
