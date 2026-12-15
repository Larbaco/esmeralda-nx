#!/usr/bin/env bash
# QoL W2 (docs/NEXT.md): tests/qol-w2/run.sh on a host build, then its
# pictures and logs in docs/evidence/qol-w2/:
#   page-*        the QOL page's W2 rows off, on, and in Portuguese
#   tm-*          the Mart's answer to SELL TM06, the TM pocket, the summary
#                 after A on STRENGTH, and the bag after teaching TOXIC: off,
#                 REUSABLE TMs, FORGET HMs
#   evo-*         METAL COAT used (off: DAD's advice; on: the party, NO USE on
#                 KADABRA), STEELIX, and ALAKAZAM after the RARE CANDY
#   qol-lines.txt every "qol" line of the runs, by run
#   gate.txt      the gate's output
# With --nx NRO, the NRO under Ryujinx also plays tm.replay (both TM toggles
# on) and evo.replay (NO-TRADE EVOS on) from the same fixture; their run logs
# and pictures must equal the host's, and nx-boot-qol.txt gets boot.log's
# qol lines.
#   tools/evidence/qol-w2.sh [--nx NRO] [BUILD_DIR]   (needs ESMERALDA_ROM;
#   --nx also RYU_BIN, RYU_ROOT, RYU_SEED as tools/ryu-run.sh)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
NRO=""
if [[ "${1:-}" == --nx ]]; then
  NRO="$(realpath "$2")"
  shift 2
fi
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="$ROOT/docs/evidence/qol-w2"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

"$ROOT/tests/qol-w2/run.sh" "$BUILD" "$WORK/run" > "$WORK/gate.txt"
rm -rf "$OUT"
mkdir -p "$OUT"
cp "$WORK/gate.txt" "$OUT/gate.txt"
R="$WORK/run"
cp "$R/page/option-qol-w2-off.png" "$OUT/page-off.png"
cp "$R/page/option-qol-w2-on.png" "$OUT/page-on.png"
cp "$R/page/option-qol-w2-pt.png" "$OUT/page-pt.png"
for run in off reusable forget; do
  for shot in sell-answer bag-tms forget-strength bag-after; do cp "$R/tm-$run/$shot.png" "$OUT/tm-$run-$shot.png"; done
done
cp "$R/evo-off/metal-coat.png" "$OUT/evo-off-metal-coat.png"
for shot in metal-coat steelix rare-candy alakazam; do cp "$R/evo-on/$shot.png" "$OUT/evo-on-$shot.png"; done
for run in "$R"/*/; do
  { grep -hE "^(scene: )?qol" "$run/stderr.log" 2> /dev/null || true; } | sed "s|^|$(basename "$run"): |"
done > "$OUT/qol-lines.txt"
tail -1 "$OUT/gate.txt"
[[ -n "$NRO" ]] || exit 0

SD="${RYU_ROOT:-${TMPDIR:-/tmp}/esmeralda-ryu}/sdcard/switch/esmeralda-nx"
[[ -f "$SD/rom.gba" ]] || { echo "qol-w2.sh: no ROM at $SD/rom.gba" >&2; exit 1; }
status=0
{
  echo "# The NRO under Ryujinx (tools/ryu-run.sh) from tests/qol-w2/w2-save.py's fixture:"
  echo "# boot.log's qol lines. Each run's log and pictures equal the host's."
} > "$OUT/nx-boot-qol.txt"
for pair in "tm tm-both qol_reusable_tms=on\nqol_forget_hms=on\n" "evo evo-on qol_trade_evolutions=on\n"; do
  read -r script ref settings <<< "$pair"
  cp "$ROOT/tests/qol-w2/$script.replay" "$SD/qol-w2-$script.replay"
  cp "$R/w2.sav" "$SD/qol-w2.sav"
  printf '%b' "$settings" > "$SD/qol-w2-settings.txt"
  flock /tmp/esmeralda-ryujinx.lock "$ROOT/tools/ryu-run.sh" --nro "$NRO" --out "$WORK/nx-$script" \
    --args "--headless --save sdmc:/switch/esmeralda-nx/qol-w2.sav --settings sdmc:/switch/esmeralda-nx/qol-w2-settings.txt --replay sdmc:/switch/esmeralda-nx/qol-w2-$script.replay" \
    "qol-w2-$script" 900 "" > "$WORK/nx-$script.out" 2>&1 || true
  guest="$WORK/nx-$script/guest-logs"
  if cmp -s "$R/$ref/run.log" "$guest/replay/run.log"; then
    echo "qol-w2.sh: $script: the NRO's run log equals the host's ($(wc -l < "$guest/replay/run.log") lines)"
  else
    echo "qol-w2.sh: $script: the NRO's run log differs from the host's" >&2
    status=1
  fi
  for png in "$R/$ref"/*.png; do
    cmp -s "$png" "$guest/replay/$(basename "$png")" || { echo "qol-w2.sh: $script: $(basename "$png") differs" >&2; status=1; }
  done
  echo "# tests/qol-w2/$script.replay, settings: $(printf '%b' "$settings" | tr '\n' ' ')" >> "$OUT/nx-boot-qol.txt"
  grep -hE "qol: " "$guest/boot.log" | sed 's/^.*qol: /qol: /' >> "$OUT/nx-boot-qol.txt" || status=1
done
exit "$status"
