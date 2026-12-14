#!/usr/bin/env bash
# The translation tooling's checks (docs/TRANSLATION.md).
#   tests/translation/run.sh [EN_BUILD_DIR [PTBR_BUILD_DIR]]
# EN_BUILD_DIR (default build/dev) is a configured English build: its patched
# pret copy carries the glyphs and widths the fit checker reads. With
# PTBR_BUILD_DIR (cmake -DESMERALDA_LANG=pt-BR) the slice is also played in it
# (needs ESMERALDA_ROM), with the first-gym route, the menus route and wave2.replay, and with gdb
# the English build's text trace is checked against the catalog: no string the slice prints is left
# untranslated.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
T="$ROOT/tools/translation"
# The build's patched pret copy: PRET_DIR in its CMake cache (build/dev uses
# work/pret), else BUILD/pret.
PRET="$(sed -n 's/^PRET_DIR:PATH=//p' "$BUILD/CMakeCache.txt" 2>/dev/null)"
[[ -n "$PRET" && -d "$PRET" ]] || PRET="$BUILD/pret"
py() { python3 -I "$@"; }

echo "== keys are unique, the applier round-trips"
py "$ROOT/tests/translation/roundtrip.py"
echo "== the Portuguese glyphs are in the patched tree"
py "$T/glyphs.py" check "$PRET"
echo "== the fit profiles are the game's: pret's English passes them (the slice's windows)"
py "$T/fit.py" --pret "$PRET" --english --slice
echo "== the catalog fits its windows, and the slice is complete"
py "$T/fit.py" --pret "$PRET" --slice
echo "== coverage"
py "$T/coverage.py"
if [[ -n "${2:-}" ]]; then
  PT="$(realpath "$2")"
  echo "== the slice plays in the PT-BR build"
  OUT="$(mktemp -d)"
  "$ROOT/tests/translation/slice.sh" "$PT" "$OUT"
  grep -q ' PASS$' "$OUT/run.log"
  # The routes wait on game state only, but the text takes other frames in Portuguese, so the RNG
  # takes another path: they must still reach the Stone Badge and every menu (the menus route's
  # wild battle depends on that path: docs/TRANSLATION.md, section 11).
  echo "== the first-gym route and the menus play in the PT-BR build"
  "$ROOT/tests/route/run.sh" "$PT" "$OUT/gym" >/dev/null
  grep -q ' PASS$' "$OUT/gym/run1/run.log"
  grep -q 'expect flag:FLAG_BADGE01_GET  ok' "$OUT/gym/run1/run.log"
  "$ROOT/tests/route/run.sh" --menus "$PT" "$OUT/menus" >/dev/null
  grep -q ' PASS$' "$OUT/menus/run1/run.log"
  "$ROOT/tests/translation/wave2.sh" "$PT" "$OUT/wave2" >/dev/null
  grep -q ' PASS$' "$OUT/wave2/run.log"
  if command -v gdb >/dev/null; then
    echo "== no English left in what the slice prints"
    "$T/trace-text.sh" "$BUILD" "$ROOT/tests/translation/slice.replay" "$OUT/trace-en.tsv" "$OUT/trace-en-run" >/dev/null
    py "$T/trace-report.py" "$OUT/trace-en.tsv" | tee "$OUT/report.txt" | head -3
    ! grep -q '^  TODO' "$OUT/report.txt"
    echo "== no English left in what the first-gym route and the menus print"
    for route in first-gym menus; do
      "$T/trace-text.sh" "$BUILD" "$ROOT/tests/route/$route.replay" "$OUT/trace-$route.tsv" "$OUT/trace-$route-run" >/dev/null
      py "$T/trace-report.py" "$OUT/trace-$route.tsv" | tee "$OUT/report-$route.txt" | head -1
      ! grep -q '^  TODO' "$OUT/report-$route.txt"
    done
  fi
fi
echo "translation checks: ok"
