#!/usr/bin/env bash
# The companion app in the NRO under Ryujinx (docs/COMPANION.md, section 6): the
# guest plays tests/companion/hold.replay with the setting on, and clients on Linux
# (tests/companion/e2e-nx.py) check what it serves, against the host build's same
# state. Needs the host e2e's output first.
#   tests/companion/run-nx.sh [NRO] [OUT_DIR] [HOST_BUILD_DIR]
# Runs under `flock /tmp/esmeralda-ryujinx.lock` (only one Ryujinx at a time on the machine).
# Environment: RYU_BIN, RYU_ROOT, RYU_SEED as tools/ryu-run.sh; ESMERALDA_ROM for the host half.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
if [[ "${COMPANION_NX_LOCKED:-}" != 1 ]]; then
  COMPANION_NX_LOCKED=1 exec flock /tmp/esmeralda-ryujinx.lock "$0" "$@"
fi
NRO="$(realpath "${1:-$ROOT/build/nx-game/esmeraldanx.nro}")"
OUT="$(realpath -m "${2:-$ROOT/build/companion-nx}")"
BUILD="$(realpath "${3:-$ROOT/build/dev}")"
mkdir -p "$OUT"
# The host's side of the comparison: the same replay with the server on.
mkdir -p "$OUT/host"
"$ROOT/tests/companion/make-field-save.sh" "$BUILD" "$OUT/host/fixtures" > /dev/null
python3 -I "$ROOT/tests/companion/e2e.py" "$BUILD" "$OUT/host/fixtures/field.sav" "$OUT/host/e2e" > "$OUT/host/e2e.log" 2>&1 || {
  echo "run-nx.sh: the host e2e failed (see $OUT/host/e2e.log)" >&2
  exit 1
}
python3 -I "$ROOT/tests/companion/e2e-nx.py" "$NRO" "$OUT/host/fixtures/field.sav" "$OUT/host/e2e" "$OUT/nx"
# A real browser (headless Chrome, a phone's size and user agent) against the NRO: the page must come up styled and live
# (tests/companion/browser-nx.py; the first console test of v1 showed the text with no style, docs/COMPANION.md 3.4).
if command -v node > /dev/null && command -v google-chrome > /dev/null; then
  python3 -I "$ROOT/tests/companion/browser-nx.py" "$NRO" "$OUT/host/fixtures/field.sav" "$OUT/browser"
else
  echo "SKIP a real browser against the NRO: node and google-chrome are needed"
fi
