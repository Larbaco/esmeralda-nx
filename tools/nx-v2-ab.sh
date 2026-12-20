#!/usr/bin/env bash
# The frame-cost A/B of the companion's v2 (docs/COMPANION.md 11.11): G2 in Ryujinx, interleaved rounds (tools/nx-g2-ab.sh), with
#   v11off   the baseline NRO (v1.1), COMPANION off
#   v11on    the baseline NRO, COMPANION on, a client reading /api/state ten times a second and one event stream (load-client.py)
#   v2off    the new NRO, COMPANION on, PHONE CONTROL off, the same client (the v1.1 route table)
#   v2ctl    the new NRO, PHONE CONTROL on, a phone paired and idle: the client pairs once, then reads as v2off's
#   v2play   as v2ctl, and the phone sends ten commands a second that cannot act (a question number that is never the open one): the
#            server parses each, the game thread judges it and answers, nothing is pressed (the segment's game stays the host trace's)
# then, on a save with the PokeNav (a copy of G2's with FLAG_SYS_POKENAV_GET), so that the snapshot carries the map:
#   v2navoff the new NRO, COMPANION on, control off, the reading client
#   v2map    the same, and the client asks /api/region once (what the Map tab does when it opens)
# usage: tools/nx-v2-ab.sh BASELINE_NRO NEW_NRO [OUT_DIR] [ROUNDS]
#   Environment as tools/nx-g2-ab.sh: RYU_ROOT, G2_SAVE, AB_LOCK (a lock file each run holds; default /tmp/esmeralda-ryujinx.lock).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BASE="$(realpath "$1")"
NEW="$(realpath "$2")"
OUT="${3:-$HOME/.cache/esmeralda-nx/ryu-evidence/ab-v2}"
ROUNDS="${4:-2}"
SD="${RYU_ROOT:-${TMPDIR:-/tmp}/esmeralda-ryu}/sdcard/switch/esmeralda-nx"
GUEST=sdmc:/switch/esmeralda-nx
export AB_LOCK="${AB_LOCK:-/tmp/esmeralda-ryujinx.lock}"
PIN=482916
mkdir -p "$SD" "$OUT"
printf 'companion=on\n' > "$SD/ab-on.txt"
printf 'companion=on\ncompanion_control=on\ncompanion_pin=%s\n' "$PIN" > "$SD/ab-ctl.txt"
LOAD="python3 -I $ROOT/tools/companion/load-client.py --first-port 18765 --tries 1"
OPTS="--companion-port 18765"
export AB_CLIENT="$LOAD"
export AB_CLIENT_FOR="v11on v2off v2navoff"
export AB_CLIENT_v2ctl="$LOAD --pin $PIN"
export AB_CLIENT_v2play="$LOAD --pin $PIN --commands 10"
export AB_CLIENT_v2map="$LOAD --region"

"$ROOT/tools/nx-g2-ab.sh" --rounds "$ROUNDS" --out "$OUT/g2" \
  "v11off=$BASE" "v11on=$BASE|$OPTS --settings $GUEST/ab-on.txt" \
  "v2off=$NEW|$OPTS --settings $GUEST/ab-on.txt" "v2ctl=$NEW|$OPTS --settings $GUEST/ab-ctl.txt" "v2play=$NEW|$OPTS --settings $GUEST/ab-ctl.txt"

NAV="$OUT/g2-nav.sav"
rm -f "$NAV"
python3 -I "$ROOT/tools/save-fixture.py" "${G2_SAVE:-$HOME/.cache/esmeralda-nx/saves/pokedaisy-backup-Emerald.sav}" "$NAV" flag:FLAG_SYS_POKENAV_GET
G2_SAVE="$NAV" "$ROOT/tools/nx-g2-ab.sh" --rounds "$ROUNDS" --out "$OUT/g2-nav" \
  "v2navoff=$NEW|$OPTS --settings $GUEST/ab-on.txt" "v2map=$NEW|$OPTS --settings $GUEST/ab-on.txt"
