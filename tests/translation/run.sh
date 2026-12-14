#!/usr/bin/env bash
# The translation tooling's checks (docs/TRANSLATION.md).
#   tests/translation/run.sh [EN_BUILD_DIR [PTBR_BUILD_DIR]]
# EN_BUILD_DIR (default build/dev) is a configured English build: its patched
# pret copy carries the glyphs and widths the fit checker reads. With
# PTBR_BUILD_DIR (cmake -DESMERALDA_LANG=pt-BR) the slice is also played in it
# (needs ESMERALDA_ROM), and with gdb the English build's text trace is checked
# against the catalog: no string the slice prints is left untranslated.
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
  if command -v gdb >/dev/null; then
    echo "== no English left in what the slice prints"
    "$T/trace-text.sh" "$BUILD" "$ROOT/tests/translation/slice.replay" "$OUT/trace-en.tsv" "$OUT/trace-en-run" >/dev/null
    py "$T/trace-report.py" "$OUT/trace-en.tsv" | tee "$OUT/report.txt" | head -3
    ! grep -q '^  TODO' "$OUT/report.txt"
  fi
fi
echo "translation checks: ok"
