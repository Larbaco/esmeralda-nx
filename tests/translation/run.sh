#!/usr/bin/env bash
# The translation tooling's checks (docs/TRANSLATION.md).
#   tests/translation/run.sh [BUILD_DIR [OLD_PTBR_REFERENCE_DIR]]
# With ESMERALDA_ROM, also drive the same executable in both languages.
# An optional pre-overlay PT-BR build is an oracle for unchanged catalogs.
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
py "$ROOT/tests/translation/frontier_lists.py" "$PRET"
py "$ROOT/tests/translation/contests.py" "$PRET"
echo "== coverage"
py "$T/coverage.py"
if [[ -n "${ESMERALDA_ROM:-}" || -n "${2:-}" ]]; then
  OUT="$(mktemp -d)"
  echo "== runtime Portuguese replays in $OUT"
  printf 'language=pt-BR\n' > "$OUT/settings.txt"
  for replay in translation/slice route/first-gym route/menus translation/wave2; do
    name="${replay#*/}"
    script="$ROOT/tests/$replay.replay"
    dest="$OUT/$name"
    mkdir -p "$dest"
    "$BUILD/esmeralda" --headless --settings "$OUT/settings.txt" --replay "$script" --replay-out "$dest" \
      > "$dest/stdout.log" 2> "$dest/stderr.log"
    grep ' PASS$' "$dest/run.log"
    if [[ -n "${2:-}" ]]; then
      ref="$OUT/reference-$name"
      mkdir -p "$ref"
      "$2/esmeralda" --headless --replay "$script" --replay-out "$ref" > "$ref/stdout.log" 2> "$ref/stderr.log"
      diff "$ref/run.log" "$dest/run.log"
      for shot in "$ref"/*.png; do cmp "$shot" "$dest/${shot##*/}"; done
    fi
    if [[ "$name" != wave2 ]] && command -v gdb >/dev/null; then
      echo "== $name English text sources covered by the catalog"
      "$T/trace-text.sh" "$BUILD" "$script" "$OUT/$name.tsv" "$OUT/trace-$name" >/dev/null
      grep -q ' PASS$' "$OUT/trace-$name/run.log"
      test -s "$OUT/$name.tsv"
      py "$T/trace-report.py" "$OUT/$name.tsv" > "$OUT/report-$name.txt"
      head -1 "$OUT/report-$name.txt"
      if grep '^  TODO' "$OUT/report-$name.txt"; then exit 1; fi
    fi
  done
  grep -q 'expect flag:FLAG_BADGE01_GET  ok' "$OUT/first-gym/run.log"
fi
echo "translation checks: ok"
