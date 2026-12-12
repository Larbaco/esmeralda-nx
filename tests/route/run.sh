#!/usr/bin/env bash
# Plays tests/route/first-gym.replay headless from a clean start.
#   tests/route/run.sh [--twice] [BUILD_DIR] [OUT_DIR]     (needs ESMERALDA_ROM)
# OUT_DIR (default build/route) gets run1/ (and run2/): the run log, the
# checkpoint screenshots and the save. --twice plays the route a second time
# and fails unless both runs logged the same lines and drew the same
# screenshots. The wall time is on stderr; it is not part of the run log.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
twice=0
if [[ "${1:-}" == --twice ]]; then twice=1; shift; fi
BUILD="${1:-$ROOT/build/dev}"
OUT="${2:-$ROOT/build/route}"
SCRIPT="$ROOT/tests/route/first-gym.replay"

# Both runs play one copy of the script, kept beside them.
mkdir -p "$OUT"
cp "$SCRIPT" "$OUT/first-gym.replay"

play() {
  rm -rf "$1"
  mkdir -p "$1"
  "$BUILD/esmeralda" --headless --replay "$OUT/first-gym.replay" --replay-out "$1"
}

play "$OUT/run1"
if ((twice)); then
  play "$OUT/run2"
  sums() { (cd "$1" && sha256sum run.log ./*.png); }
  if ! diff <(sums "$OUT/run1") <(sums "$OUT/run2"); then
    echo "run.sh: the two runs differ" >&2
    exit 1
  fi
  echo "run.sh: both runs logged the same lines and drew the same screenshots"
fi
