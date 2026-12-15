#!/usr/bin/env bash
# Rerun the game NRO's Ryujinx evidence into docs/evidence/nx-game/, handheld
# and docked (after tools/build-nx.sh; the ROM must be in the isolated root's
# SD as sdmc:/switch/esmeralda-nx/rom.gba, never in the repo).
#
# Per mode, two runs:
#   new-game  scripted keys from the options file (--press, as
#             tools/check-saves.sh check c): intro, title, NEW GAME, Birch,
#             the naming screen, the truck, Littleroot, the house, then
#             START > SAVE. 10700 frames at 1x: the G2 numbers. The save is
#             copied out and read with tools/save-facts.py.
#   continue  CONTINUE from that save, then pad keys through Ryujinx (walk
#             with the D-pad and the stick, hold ZR 20 s): the G5 numbers.
#
# usage: tools/nx-game-evidence.sh [handheld|docked]...   (default: both)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NRO="$ROOT/build/nx-game/esmeraldanx.nro"
EV="$HOME/.cache/esmeralda-nx/ryu-evidence"
OUT="$ROOT/docs/evidence/nx-game"
SD="${RYU_ROOT:-${TMPDIR:-/tmp}/esmeralda-ryu}/sdcard/switch/esmeralda-nx"
SHOTS=sdmc:/switch/esmeralda-nx/shots
modes=("$@")
[[ ${#modes[@]} -gt 0 ]] || modes=(handheld docked)
[[ -f "$SD/rom.gba" ]] || { echo "no ROM at $SD/rom.gba" >&2; exit 1; }
mkdir -p "$OUT" "$SD/shots"

new_game="--save sdmc:/switch/esmeralda-nx/emerald.sav --frames 10700 --press START@600 --press START@1150 --press A@1300"
for f in $(seq 2140 30 5950) $(seq 7400 30 9800); do new_game+=" --press A@$f"; done
new_game+=" --press RIGHT@6900:40 --press RIGHT@7050:30"
# START, DOWN x2 to SAVE (no party yet: BAG, <name>, SAVE), A, then YES.
new_game+=" --press START@10000 --press DOWN@10060 --press DOWN@10090 --press A@10120 --press A@10400"

for mode in "${modes[@]}"; do
  flag=(); [[ $mode == docked ]] && flag=(--docked)
  rm -f "$SD"/emerald.sav* "$SD"/shots/*
  shots=""
  for s in 1100:title 1250:main-menu 2100:birch 7850:littleroot 8600:house 10700:saved; do
    shots+=" --shot ${s%%:*}:$SHOTS/${s#*:}.png"
  done
  "$ROOT/tools/ryu-run.sh" "${flag[@]}" --nro "$NRO" --args "$new_game$shots" "nx-$mode-new" 300 "sleep:1" > /dev/null
  run="$EV/nx-$mode-new"
  for s in title main-menu birch littleroot house saved; do cp "$SD/shots/$s.png" "$OUT/$mode-$s.png"; done
  cp "$SD/emerald.sav" "$run/emerald.sav"
  {
    echo "# tools/nx-game-evidence.sh: $mode, new game to Littleroot and a save, 1x"
    head -3 "$run/summary.txt" | sed 's/  args: .*//'
    grep '^host cpu:' "$run/summary.txt"
    grep -E 'exit: begin|resync' "$run/guest-logs/boot.log" | grep -c resync | sed 's/^/pace resyncs: /'
    echo "save: $(python3 -I "$ROOT/tools/save-facts.py" "$run/emerald.sav")"
    "$ROOT/tools/frame-stats.py" --min-fps 59.5 --max-p99 17.5 "$run/guest-logs/frames.csv" || true
  } > "$OUT/$mode-new-game.txt"
  cp "$run/guest-logs/boot.log" "$OUT/$mode-new-game-boot.log"

  # Pad keys (tools/ryu-run.sh "Keyboard"): Down/Left arrows = D-pad,
  # d = left stick right, o = ZR.
  "$ROOT/tools/ryu-run.sh" "${flag[@]}" --nro "$NRO" \
    --args "--frames 6000 --press START@600 --press START@1150 --press A@1300" "nx-$mode-continue" 200 \
    "sleep:28 shot:continued down:Down sleep:1 up:Down down:Left sleep:1 up:Left down:d sleep:1 up:d shot:walked down:o sleep:20 up:o sleep:2 shot:after-ff" > /dev/null
  run="$EV/nx-$mode-continue"
  for s in continued walked after-ff; do cp "$run/$s.png" "$OUT/$mode-ryujinx-$s.png"; done
  {
    echo "# tools/nx-game-evidence.sh: $mode, CONTINUE, walk with the pad, ZR held 20 s"
    head -3 "$run/summary.txt" | sed 's/  args: .*//'
    grep '^host cpu:' "$run/summary.txt"
    grep -E 'ff: |exit: begin' "$run/guest-logs/boot.log"
    "$ROOT/tools/frame-stats.py" "$run/guest-logs/frames.csv" || true
  } > "$OUT/$mode-continue-ff.txt"
  cp "$run/guest-logs/boot.log" "$OUT/$mode-continue-boot.log"
  cat "$OUT/$mode-new-game.txt" "$OUT/$mode-continue-ff.txt"
done
ls -l "$OUT"
