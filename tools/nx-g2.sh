#!/usr/bin/env bash
# G2 in Ryujinx: the game NRO plays a 2-minute overworld and battle segment
# at 1x from the owner's Route 101 save, and frame-stats judges its frames.
#
# The segment (tests/g2/presses.txt, scripted keys by frame): CONTINUE, walk
# the Route 101 grass into a wild battle, fight it with A, walk again, a
# second battle, walk left and right (the camera scrolls the wide margins),
# a third battle, back on the field. Frames 1400-8899 are measured: 7500
# frames, 125.6 s, three battle transitions and three battles.
#
# The run also writes --trace (buffered to the end of the run on the Switch)
# and compares it with tests/g2/host-trace.txt, the host build's trace of the
# same keys, so a run that played a different game fails.
#
# usage: tools/nx-g2.sh [--docked] [--nro FILE] [--out DIR] [--args "OPTIONS"] <label>
#   --args    more options for args.txt (the host's, e.g. --pace-spin-us N)
#   RYU_ROOT  the isolated Ryujinx root (default ${TMPDIR:-/tmp}/esmeralda-ryu);
#             its SD must hold sdmc:/switch/esmeralda-nx/rom.gba
#   G2_SAVE   the Route 101 save (default the owner's
#             ~/.cache/esmeralda-nx/saves/pokedaisy-backup-Emerald.sav)
# Exit status: frame-stats' verdict (0 PASS, 1 FAIL), 2 when the trace differs.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SAVE="${G2_SAVE:-$HOME/.cache/esmeralda-nx/saves/pokedaisy-backup-Emerald.sav}"
SD="${RYU_ROOT:-${TMPDIR:-/tmp}/esmeralda-ryu}/sdcard/switch/esmeralda-nx"
GUEST=sdmc:/switch/esmeralda-nx
FIRST=1400
UNTIL=8900
FRAMES=9000
RTC=1798761600 # 2027-01-01 00:00 UTC

run_args=()
out=""
extra=""
while [[ $# -gt 0 && "$1" == --* ]]; do
  case "$1" in
    --docked) run_args+=(--docked); shift ;;
    --nro) run_args+=(--nro "$2"); shift 2 ;;
    --out) out="$2"; shift 2 ;;
    --args) extra="$2"; shift 2 ;;
    *) echo "unknown option $1" >&2; exit 2 ;;
  esac
done
[[ $# -eq 1 ]] || { sed -n '2,22p' "$0" >&2; exit 2; }
label=$1
out="${out:-$HOME/.cache/esmeralda-nx/ryu-evidence/$label}"
[[ " ${run_args[*]} " == *" --nro "* ]] || run_args+=(--nro "$ROOT/build/nx-game/esmeraldanx.nro")
[[ -f "$SD/rom.gba" ]] || { echo "no ROM at $SD/rom.gba" >&2; exit 1; }

rm -f "$SD"/emerald.sav* "$SD/g2-trace.txt"
cp "$SAVE" "$SD/emerald.sav"
chmod u+w "$SD/emerald.sav"
args="--rtc-fixed $RTC --frames $FRAMES $(cat "$ROOT/tests/g2/presses.txt") --trace $GUEST/g2-trace.txt $extra"
"$ROOT/tools/ryu-run.sh" "${run_args[@]}" --out "$out" --args "$args" "$label" 300 "sleep:1" > /dev/null
cp "$SD/g2-trace.txt" "$out/g2-trace.txt" 2>/dev/null || true

# The Switch build names no callbacks (no dladdr): compare the other columns.
# A line whose other columns did not change is dropped.
strip() { awk '!/^#/ { f = $1; $1 = $2 = ""; if ($0 != last) print f $0; last = $0 }' "$1"; }
trace_ok=1
if ! diff <(strip "$ROOT/tests/g2/host-trace.txt") <(strip "$out/g2-trace.txt") > "$out/trace.diff"; then
  trace_ok=0
fi
{
  head -3 "$out/summary.txt" | sed 's/  args: .*//'
  grep '^host cpu:' "$out/summary.txt" || true
  grep -c 'resync' "$out/guest-logs/boot.log" | sed 's/^/pace resyncs (whole run): /' || true
  if [[ $trace_ok -eq 1 ]]; then echo "trace: same as tests/g2/host-trace.txt"; else echo "trace: DIFFERS (trace.diff)"; fi
  awk -F, -v a=$FIRST -v b=$UNTIL 'NR == 1 || ($1 >= a - 0 && $1 < b)' "$out/guest-logs/frames.csv" > "$out/segment.csv"
  "$ROOT/tools/frame-stats.py" --warmup 0 --min-fps 59.5 --max-p99 17.5 "$out/segment.csv"
} > "$out/g2.txt" 2>&1 && verdict=0 || verdict=1
cat "$out/g2.txt"
[[ $trace_ok -eq 1 ]] || exit 2
exit $verdict
