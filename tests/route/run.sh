#!/usr/bin/env bash
# Plays tests/route/first-gym.replay headless from a clean start.
#   tests/route/run.sh [--twice] [--evidence] [--menus] [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM)
# OUT_DIR (default build/route) gets run1/ (and run2/): the run log, the
# checkpoint screenshots and the save. --twice plays the route a second time
# and fails unless both runs logged the same lines and drew the same
# screenshots. --evidence copies run1's log and screenshots to
# docs/evidence/g1/. --menus plays tests/route/menus.replay instead (every
# screen before the first gym; default OUT_DIR build/route-menus; its
# evidence in docs/evidence/menus/ is run1's, stored as 8-bit palette PNGs).
# The wall time is on stderr; it is not in the run log.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
twice=0
evidence=0
script=first-gym
while [[ "${1:-}" == --* ]]; do
  case "$1" in
    --twice) twice=1 ;;
    --evidence) evidence=1 ;;
    --menus) script=menus ;;
    *) echo "usage: $0 [--twice] [--evidence] [--menus] [BUILD_DIR] [OUT_DIR]" >&2; exit 2 ;;
  esac
  shift
done
if ((evidence)) && [[ $script != first-gym ]]; then
  echo "run.sh: --evidence is for the first-gym route" >&2
  exit 2
fi
BUILD="${1:-$ROOT/build/dev}"
if [[ $script == first-gym ]]; then OUT="${2:-$ROOT/build/route}"; else OUT="${2:-$ROOT/build/route-$script}"; fi

# Both runs play one copy of the script, kept beside them.
mkdir -p "$OUT"
cp "$ROOT/tests/route/$script.replay" "$OUT/$script.replay"

play() {
  rm -rf "$1"
  mkdir -p "$1"
  "$BUILD/esmeralda" --headless --replay "$OUT/$script.replay" --replay-out "$1"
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
if ((evidence)); then
  dest="$ROOT/docs/evidence/g1"
  rm -rf "$dest"
  mkdir -p "$dest"
  cp "$OUT/run1/run.log" "$OUT/run1"/*.png "$dest/"
  ls -l "$dest"
fi
