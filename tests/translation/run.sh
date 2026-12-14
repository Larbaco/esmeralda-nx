#!/usr/bin/env bash
# The translation tooling's checks (docs/TRANSLATION.md). Needs a configured
# English build (build/dev) for the patched pret copy.
#   tests/translation/run.sh [BUILD_DIR]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${1:-$ROOT/build/dev}"
T="$ROOT/tools/translation"
py() { python3 -I "$@"; }

echo "== keys are unique, the applier round-trips"
py "$ROOT/tests/translation/roundtrip.py"
echo "== the Portuguese glyphs are in the patched tree"
py "$T/glyphs.py" check "$BUILD/pret"
echo "== the fit profiles are the game's: pret's English passes them"
py "$T/fit.py" --pret "$BUILD/pret" --english
echo "== the catalog fits its windows (slice complete)"
py "$T/fit.py" --pret "$BUILD/pret" --slice
echo "== coverage"
py "$T/coverage.py"
