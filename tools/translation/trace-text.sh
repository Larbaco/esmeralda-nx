#!/usr/bin/env bash
# Plays a replay under gdb and logs every string the game prints (trace_text.py).
#   tools/translation/trace-text.sh BUILD_DIR REPLAY OUT_LOG [REPLAY_OUT_DIR]
# The build needs its symbols (RelWithDebInfo). Slow: gdb stops at each print.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="$(realpath "$1")"; REPLAY="$(realpath "$2")"; OUT="$(realpath -m "$3")"
RDIR="$(realpath -m "${4:-$OUT.run}")"
mkdir -p "$RDIR"
# The build's patched pret copy: PRET_DIR in its CMake cache (build/dev uses
# work/pret), else BUILD/pret.
PRET="$(sed -n 's/^PRET_DIR:PATH=//p' "$BUILD/CMakeCache.txt" 2>/dev/null)"
[[ -n "$PRET" && -d "$PRET" ]] || PRET="$BUILD/pret"
export TRACE_TEXT_OUT="$OUT" TRACE_TEXT_CHARMAP="$PRET/charmap.txt"
cd "$ROOT"
gdb -batch -nx -ex "source $ROOT/tools/translation/trace_text.py" -ex run \
  --args "$BUILD/esmeralda" --headless --replay "$REPLAY" --replay-out "$RDIR" > "$OUT.gdb" 2>&1 || true
wc -l "$OUT"
