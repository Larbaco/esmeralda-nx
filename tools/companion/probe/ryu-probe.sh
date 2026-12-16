#!/usr/bin/env bash
# PROBE tooling (docs/COMPANION.md, section 3.2): runs the NRO in Ryujinx and curls the guest's listener
# from Linux once a second; optionally a request-rate window. Hold the lock yourself:
#   flock /tmp/esmeralda-ryujinx.lock tools/companion/probe/ryu-probe.sh LABEL SECS "GAME ARGS" PORT [LOAD_FROM_S LOAD_RATE LOAD_SECS]
# Environment: RYU_BIN, RYU_ROOT, RYU_SEED as tools/ryu-run.sh; OUT (default build/companion-ryu/LABEL);
# CURL_HOST (default 127.0.0.1); NRO (default build/nx-game/esmeraldanx.nro). The ROM is in the Ryujinx SD as rom.gba.
set -u
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
HERE="$ROOT/tools/companion/probe"
label=$1; secs=$2; args=$3; port=$4
load_from=${5:-0}; load_rate=${6:-0}; load_secs=${7:-0}
OUT=${OUT:-$ROOT/build/companion-ryu/$label}
host=${CURL_HOST:-127.0.0.1}
mkdir -p "$OUT"
: > "$OUT/curl.log"
"$ROOT/tools/ryu-run.sh" --nro "${NRO:-$ROOT/build/nx-game/esmeraldanx.nro}" --out "$OUT" --args "$args" "$label" "$secs" "sleep:1" > "$OUT/ryu-run.out" 2>&1 &
pid=$!
t0=$(date +%s)
did_load=0
while kill -0 $pid 2>/dev/null; do
  now=$(( $(date +%s) - t0 ))
  body=$(curl -s -m 2 -w ' http=%{http_code}' "http://$host:$port/" 2>&1)
  echo "t=$now curl_rc=$? $body" | tr '\n' ' ' >> "$OUT/curl.log"; echo >> "$OUT/curl.log"
  if [[ $load_secs -gt 0 && $did_load -eq 0 && $now -ge $load_from ]]; then
    did_load=1
    python3 "$HERE/loadgen.py" "http://$host:$port/" "$load_rate" "$load_secs" 4 > "$OUT/load.txt" 2>&1
  fi
  sleep 1
done
wait $pid
