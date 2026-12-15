#!/usr/bin/env bash
# The game NRO under Ryujinx with the Linux build's command line, so a host
# script can run the same check on the Switch build:
#
#   tools/nx-esmeralda.sh [esmeralda options...]
#
# --save PATH: PATH is copied to sdmc:/switch/esmeralda-nx/emerald.sav before
# the run (or any save there is removed when PATH does not exist), the guest
# runs with --save on that file, and it is copied back to PATH after. --shot FRAME:PATH
# writes to the emulated SD and is copied to PATH. Every other option goes to
# the guest unchanged through args.txt (tools/ryu-run.sh, root $RYU_ROOT,
# with the ROM there as rom.gba). An $ESMERALDA_SAVE in the environment is
# not passed on; the guest's save is always the SD's emerald.sav.
#
# Exits 0 when the guest logs "exit: done", 1 on a crash or a timeout
# ($NX_TIMEOUT seconds, default 900). The run's files are kept in
# $NX_OUT (default: a temporary directory, removed afterwards).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NRO="${NX_NRO:-$ROOT/build/nx-game/esmeraldanx.nro}"
SD="${RYU_ROOT:-${TMPDIR:-/tmp}/esmeralda-ryu}/sdcard/switch/esmeralda-nx"
GUEST=sdmc:/switch/esmeralda-nx
[[ -f "$NRO" ]] || { echo "nx-esmeralda.sh: no NRO at $NRO; run tools/build-nx.sh" >&2; exit 1; }
[[ -f "$SD/rom.gba" ]] || { echo "nx-esmeralda.sh: no ROM at $SD/rom.gba" >&2; exit 1; }

save=""
shots=()  # "N HOSTPATH"
args=(--save "$GUEST/emerald.sav")
while [[ $# -gt 0 ]]; do
  case "$1" in
    --save) save="$2"; shift 2 ;;
    --shot)
      frame="${2%%:*}"
      n=${#shots[@]}
      shots+=("$n ${2#*:}")
      args+=(--shot "$frame:$GUEST/shots/s$n.png")
      shift 2 ;;
    *) args+=("$1"); shift ;;
  esac
done
for a in "${args[@]}"; do
  [[ "$a" != *[[:space:]]* ]] || { echo "nx-esmeralda.sh: option with a space: '$a'" >&2; exit 1; }
done
# nx_game.c reads at most 600 tokens from args.txt.
((${#args[@]} < 600)) || { echo "nx-esmeralda.sh: ${#args[@]} options, args.txt takes 599" >&2; exit 1; }

rm -f "$SD"/emerald.sav "$SD"/emerald.sav.* "$SD"/shots/*
mkdir -p "$SD/shots"
[[ -n "$save" && -f "$save" ]] && cp "$save" "$SD/emerald.sav"

out="${NX_OUT:-}"
if [[ -z "$out" ]]; then
  out="$(mktemp -d)"
  trap 'rm -rf "$out"' EXIT
fi
"$ROOT/tools/ryu-run.sh" --nro "$NRO" --out "$out" --args "${args[*]}" nx-esmeralda "${NX_TIMEOUT:-900}" "" >/dev/null

boot="$out/guest-logs/boot.log"
if ! grep -q 'exit: done' "$boot" 2>/dev/null || grep -q 'CRASH:' "$boot"; then
  echo "nx-esmeralda.sh: the guest did not exit cleanly; see $out" >&2
  [[ -z "${NX_OUT:-}" ]] && trap - EXIT
  exit 1
fi
if [[ -n "$save" && -f "$SD/emerald.sav" ]]; then
  cp "$SD/emerald.sav" "$save"
fi
for s in "${shots[@]}"; do
  n=${s%% *}
  cp "$SD/shots/s$n.png" "${s#* }"
done
