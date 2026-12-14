#!/usr/bin/env bash
# Plays tests/translation/wave2.replay (the first-gym route with extra screenshots of the story text)
# in a build and keeps its screenshots.
#   tests/translation/wave2.sh BUILD_DIR OUT_DIR      (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "$1")"; OUT="$(realpath -m "$2")"
rm -rf "$OUT"; mkdir -p "$OUT"
printf 'language=pt-BR\n' > "$OUT/settings.txt"
"$BUILD/esmeralda" --headless --settings "$OUT/settings.txt" --replay "$ROOT/tests/translation/wave2.replay" --replay-out "$OUT" | tail -3
