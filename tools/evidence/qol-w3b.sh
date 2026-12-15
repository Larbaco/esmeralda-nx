#!/usr/bin/env bash
# QoL W3, items 9-16 (docs/NEXT.md): tests/qol-w3b/run.sh on a host build,
# then its pictures and logs in docs/evidence/qol-w3b/:
#   page-*        the QOL page: the rows on, in Portuguese; EVENT TICKETS
#                 asking (NO, then YES), and faded from the title screen
#   party-*       SELECT swapped Wurmple first, the NICKNAME entry, renamed
#   pc-menu-*     the PC's menu, off and with MOVE POKEMON first
#   relearn-*     RELEARN in the party menu, the Move Relearner, back
#   berry-*       a tree picked with one message
#   blender-*     the blender's berries 50 frames in, off and on
#   bagpc-*       the hidden POTION's message, off and with FULL BAG TO PC
#   match-call.png CALVIN's chat call, off (none comes with REMATCH CALLS)
#   frames.txt    the frames each timed scenario took, off and on
#   qol-lines.txt every "qol" line of the runs
#   gate.txt      the gate's output
#   nx-boot-qol.txt  the NRO's boot.log lines under Ryujinx (kept; made by hand)
#   tools/evidence/qol-w3b.sh [BUILD_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="$ROOT/docs/evidence/qol-w3b"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

"$ROOT/tests/qol-w3b/run.sh" "$BUILD" "$WORK/run" > "$WORK/gate.txt"
mkdir -p "$OUT"
find "$OUT" -mindepth 1 ! -name nx-boot-qol.txt -delete
R="$WORK/run"
cp "$WORK/gate.txt" "$OUT/gate.txt"
cp "$R/page/w3b-rows-on.png" "$OUT/page-on.png"
cp "$R/page/w3b-rows-pt.png" "$OUT/page-pt.png"
cp "$R/page/tickets-row.png" "$OUT/page-tickets.png"
cp "$R/page/tickets-ask.png" "$OUT/page-tickets-ask.png"
cp "$R/page/tickets-yes.png" "$OUT/page-tickets-yes.png"
cp "$R/page/tickets-ask-pt.png" "$OUT/page-tickets-ask-pt.png"
cp "$R/title/tickets-faded.png" "$OUT/page-tickets-title.png"
cp "$R/party-on/party-select.png" "$OUT/party-select.png"
cp "$R/party-on/party-actions.png" "$OUT/party-nickname-entry.png"
cp "$R/party-on/party-renamed.png" "$OUT/party-renamed.png"
cp "$R/pcmenu-off/pc-menu.png" "$OUT/pc-menu-off.png"
cp "$R/pcmenu-on/pc-menu.png" "$OUT/pc-menu-on.png"
cp "$R/relearn-on/relearn-actions.png" "$OUT/relearn-entry.png"
cp "$R/relearn-on/relearn-list.png" "$OUT/relearn-list.png"
cp "$R/relearn-on/relearn-back.png" "$OUT/relearn-back.png"
cp "$R/berries-on/berry-picked.png" "$OUT/berry-picked.png"
cp "$R/blender-off/blender-throw.png" "$OUT/blender-off.png"
cp "$R/blender-on/blender-throw.png" "$OUT/blender-on.png"
cp "$R/bagpc-off/bagpc-message.png" "$OUT/bagpc-off.png"
cp "$R/bagpc-on/bagpc-message.png" "$OUT/bagpc-on.png"
cp "$R/matchcall-off/match-call.png" "$OUT/match-call.png"
at() { awk -v text="# $2" '$0 ~ text"$" { print $1; exit }' "$R/$1/run.log"; }
title() { awk '/line 4: wait-until cb2=title_screen.c:MainCB2/ { print $1; exit }' "$R/$1/run.log"; }
{
  echo "scenario off on (frames)"
  echo "intro: power-on to the title screen $(title intro-off) $(title intro-on)"
  echo "warps: a door in and a mat out $(( $(at warp-off 'warps done') - $(at warp-off 'warp 1') )) $(( $(at warp-on 'warps done') - $(at warp-on 'warp 1') ))"
  echo "blender: start to spin $(( $(at blender-off 'blender spin') - $(at blender-off 'blender start') )) $(( $(at blender-on 'blender spin') - $(at blender-on 'blender start') ))"
} > "$OUT/frames.txt"
for run in "$R"/*/; do
  { grep -hE "^(scene: )?qol" "$run/stderr.log" 2> /dev/null || true; } | sed "s|^|$(basename "$run"): |"
done > "$OUT/qol-lines.txt"
cat "$OUT/frames.txt"
tail -1 "$OUT/gate.txt"
