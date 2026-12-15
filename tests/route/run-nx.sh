#!/usr/bin/env bash
# Plays tests/route/first-gym.replay in the Switch NRO under Ryujinx and
# checks it against the Linux x86-64 run: the run log must be the same line
# for line as docs/evidence/g1/run.log, and the screenshots byte for byte as
# REF_DIR's, a host run of the same tree (default build/route/run1, from
# tests/route/run.sh).
#   tests/route/run-nx.sh [--evidence] [NRO] [OUT_DIR] [REF_DIR]
# The script is copied to the emulated SD beside the NRO and args.txt runs it
# headless (tools/ryu-run.sh, root $RYU_ROOT; the ROM must be there as
# rom.gba). OUT_DIR (default build/route-nx) gets ryu-run.sh's output and the
# guest's log folder in guest-logs/, with the replay's run log and
# screenshots in guest-logs/replay/. --evidence copies those to
# docs/evidence/g1-nx/. The guest's wall time is in guest-logs/stderr.log.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
evidence=0
if [[ "${1:-}" == --evidence ]]; then
  evidence=1
  shift
fi
NRO="${1:-$ROOT/build/nx-game/esmeraldanx.nro}"
OUT="${2:-$ROOT/build/route-nx}"
REF="${3:-$ROOT/build/route/run1}"
SD="${RYU_ROOT:-${TMPDIR:-/tmp}/esmeralda-ryu}/sdcard/switch/esmeralda-nx"
[[ -f "$SD/rom.gba" ]] || { echo "run-nx.sh: no ROM at $SD/rom.gba" >&2; exit 1; }

cp "$ROOT/tests/route/first-gym.replay" "$SD/first-gym.replay"
"$ROOT/tools/ryu-run.sh" --nro "$NRO" --out "$OUT" \
  --args "--headless --replay sdmc:/switch/esmeralda-nx/first-gym.replay" g1-nx 5400 ""

replay="$OUT/guest-logs/replay"
[[ -f "$replay/run.log" ]] || { echo "run-nx.sh: the guest wrote no run log" >&2; exit 1; }
cat "$OUT/guest-logs/stderr.log" >&2 || true
status=0
if diff "$ROOT/docs/evidence/g1/run.log" "$replay/run.log"; then
  echo "run-nx.sh: the NRO's run log is the same as the x86-64 one ($(wc -l < "$replay/run.log") lines)"
else
  echo "run-nx.sh: the NRO's run log differs from docs/evidence/g1/run.log" >&2
  status=1
fi
for png in "$REF"/*.png; do
  if ! cmp -s "$png" "$replay/$(basename "$png")"; then
    echo "run-nx.sh: $(basename "$png") differs from $png" >&2
    status=1
  fi
done
((status == 0)) && echo "run-nx.sh: the $(ls "$REF"/*.png | wc -l) screenshots are the same as $REF's"
if ((evidence)); then
  dest="$ROOT/docs/evidence/g1-nx"
  rm -rf "$dest"
  mkdir -p "$dest"
  cp "$replay/run.log" "$replay"/*.png "$dest/"
  grep '^replay:' "$OUT/guest-logs/stderr.log" > "$dest/wall-time.txt" || true
  ls -l "$dest"
fi
exit "$status"
