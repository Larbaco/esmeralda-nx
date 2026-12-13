#!/usr/bin/env bash
# G4 (docs/GOAL.md): saves move between esmeralda-nx and mGBA both ways, and a
# crash during a save keeps a whole save. Reruns every check and rewrites the
# contact sheets in docs/evidence/g4/. Exits 1 if any check fails.
#
#   tools/check-saves.sh [BUILD_DIR]       (default build/dev)
#   tools/check-saves.sh --nro             the Switch NRO under Ryujinx
#
# --nro runs every native side in build/nx-game/esmeralda-nx.nro under
# Ryujinx (tools/nx-esmeralda.sh, the ROM in the isolated root's SD) and
# writes docs/evidence/g4-nx/. It skips d and e, which kill and move the
# Linux process.
#
# Inputs (defaults in ~/.cache/esmeralda-nx, never committed):
#   ESMERALDA_ROM  the owner's ROM            (emerald.gba)
#   MGBA_RUN       scripted mGBA 0.10.5       (tools/mgba-run.sh)
#   SAVES_DIR      the owner's real saves     (saves/: romdir-Emerald-U.sav
#                  "Teros" in Littleroot, pokedaisy-backup-Emerald.sav "Baco"
#                  on Route 101; PROVENANCE.md there)
#
# Both sides run the cartridge clock from a fixed epoch with emulated time
# (--rtc-fixed here, --rtc-epoch there), 2026-01-01Z unless a check says
# otherwise. mGBA shows its epoch in local time, so it runs with TZ=UTC. Native
# frame numbers are earlier than mGBA's for the same screen (no lag frames,
# docs/DECISIONS.md D4).
#
# Checks:
#  a. Each real save continues natively: the CONTINUE box (name, time,
#     badges) is pixel-identical to mGBA's, and the overworld shows the same
#     map with the player on the same spot (only wandering NPCs differ).
#  b. Continue and save at once, natively and in mGBA, from the same real
#     save: the same bytes change (save-facts.py --changes). A real save
#     continued natively, walked 3 steps right, left to run past a play-time
#     minute and saved from the start menu, continues in mGBA at the new spot
#     with the later time.
#  c. A new game played natively to the player's house in Littleroot and
#     saved continues in mGBA.
#  d. Killing the process mid-flush (ESMERALDA_SAVE_FAULT) never loses the
#     save: before the old file is removed the old save survives, after it
#     the new one is recovered from the .tmp; a short .tmp is dropped.
#  e. The save path: $ESMERALDA_SAVE, else emerald.sav beside the executable.
#  f. The cartridge clock: with both clocks at 2027-01-01Z, a year after the
#     real saves were made, continuing runs the time-based events (berry
#     trees, daily events) natively as in mGBA: the same bytes change, and the
#     game clock they record agrees with mGBA's within 90 s (mGBA reaches the
#     save ~3200 lag frames, 54 s, later).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
NRO=0
if [[ "${1:-}" == --nro ]]; then
  NRO=1
  shift
fi
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
CACHE="$HOME/.cache/esmeralda-nx"
export ESMERALDA_ROM="${ESMERALDA_ROM:-$CACHE/emerald.gba}"
MGBA_RUN="${MGBA_RUN:-$CACHE/tools/mgba-run.sh}"
SAVES_DIR="${SAVES_DIR:-$CACHE/saves}"
OUT="$ROOT/docs/evidence/g4"
((NRO)) && OUT="$ROOT/docs/evidence/g4-nx"
FACTS="$ROOT/tools/save-facts.py"
EPOCH=1767225600
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$OUT"
unset ESMERALDA_SAVE ESMERALDA_SAVE_FAULT
export TZ=UTC

failures=0
pass() { echo "PASS $*"; }
fail() { echo "FAIL $*"; failures=$((failures + 1)); }
check() { # check NAME CONDITION-COMMAND...
  local name="$1"; shift
  if "$@"; then pass "$name"; else fail "$name"; fi
}

# --narrow: the comparisons are pixel for pixel against mGBA's 240x160.
ESMERALDA=("$BUILD/esmeralda")
((NRO)) && ESMERALDA=("$ROOT/tools/nx-esmeralda.sh")
native() { "${ESMERALDA[@]}" --headless --narrow --rtc-fixed "${RTC:-$EPOCH}" "$@" >/dev/null; }
facts() { python3 -I "$FACTS" "$1"; }
same_changes() { python3 -I "$FACTS" --changes "$@" >/dev/null; }
fact() { python3 -I "$FACTS" "$1" --json | python3 -Ic "import json,sys; print(json.load(sys.stdin)['$2'])"; }

# Native keys: START skips the intro, START on the title, A on CONTINUE; the
# overworld is up by frame 1400.
CONTINUE=(--press START@600 --press START@1150 --press A@1300)
# The start menu with a party: POKEMON BAG <name> SAVE; YES; YES to overwrite.
save_keys() { # save_keys FRAME DOWNS
  local f=$1 i
  echo --press "START@$f"
  for ((i = 1; i <= $2; i++)); do echo --press "DOWN@$((f + 30 + 30 * i))"; done
  echo --press "A@$((f + 60 + 30 * $2))"
}
# mGBA: START on the title at 4300, A on CONTINUE at 4520 (with the lag frames).
cat >"$WORK/mgba-continue.txt" <<'EOF'
4300 tap START
4520 tap A
EOF
mgba_continue() { # mgba_continue SAVE PREFIX: PREFIX-cont.png, PREFIX-ow.png
  "$MGBA_RUN" --rom "$ESMERALDA_ROM" --sav "$1" --frames 4900 --input "$WORK/mgba-continue.txt" \
    --shot "4500:$2-cont.png" --shot "4900:$2-ow.png" >/dev/null
}

# PNG helpers. diff_px A B [X0 Y0 X1 Y1]: how many pixels differ (in the box).
diff_px() {
  python3 -I - "$@" <<'EOF'
import sys
from PIL import Image, ImageChops
a, b = (Image.open(p).convert("RGB") for p in sys.argv[1:3])
if len(sys.argv) > 3:
    box = tuple(map(int, sys.argv[3:7]))
    a, b = a.crop(box), b.crop(box)
print(sum(1 for v in ImageChops.difference(a, b).convert("L").getdata() if v))
EOF
}
sheet() { # sheet OUT.png LABEL:IMAGE...  one row, labels under each frame
  python3 -I - "$@" <<'EOF'
import sys
from PIL import Image, ImageDraw, ImageFont
out, cells = sys.argv[1], [c.rsplit(":", 1) for c in sys.argv[2:]]
w = Image.new("RGB", (len(cells) * 244 - 4, 176), "white")
d = ImageDraw.Draw(w)
try:
    font = ImageFont.truetype("DejaVuSans.ttf", 11)
except OSError:
    font = ImageFont.load_default()
for i, (label, path) in enumerate(cells):
    w.paste(Image.open(path).convert("RGB"), (i * 244, 0))
    d.text((i * 244 + 2, 161), label, fill="black", font=font)
w.save(out, optimize=True)
EOF
}
# The CONTINUE box: the selected window, which the brightness-decrease
# rounding (tools/oracle/README.md) does not touch. The player: the 16x32
# sprite at the centre of the screen.
CONTINUE_BOX=(0 0 240 64)
PLAYER_BOX=(112 56 128 88)
OW_MAX_DIFF=2400 # 6% of the screen: NPCs that wandered elsewhere

# check_idle_save SAVE TAG EPOCH: continue SAVE and save at once, natively
# and in mGBA, with the clock at EPOCH; the same bytes must change. Leaves
# $WORK/TAG-idle.sav (native) and $WORK/TAG-idle-mgba.sav.
cat >"$WORK/mgba-save.txt" <<'EOF'
4300 tap START
4520 tap A
4900 tap START
4960 tap DOWN
4990 tap DOWN
5020 tap DOWN
5050 tap A
5150 tap A
5250 tap A
EOF
check_idle_save() {
  local src=$1 n="$WORK/$2-idle.sav" m="$WORK/$2-idle-mgba.sav"
  cp "$src" "$n"
  chmod u+w "$n"
  # shellcheck disable=SC2046
  RTC=$3 native --save "$n" --frames 2300 "${CONTINUE[@]}" $(save_keys 1700 3) --press A@1950 --press A@2050
  "$MGBA_RUN" --rom "$ESMERALDA_ROM" --sav "$src" --rtc-epoch "$3" --frames 5600 --input "$WORK/mgba-save.txt" \
    --save-out "$m" >/dev/null
  echo "  before: $(facts "$src")"
  echo "  native: $(facts "$n")"
  echo "  mGBA:   $(facts "$m")"
  { python3 -I "$FACTS" --changes "$src" "$n" "$m" || true; } | sed 's/^/    /'
  check "$2: continue and save changes the same bytes natively (A) as in mGBA (B)" same_changes "$src" "$n" "$m"
}

same_overworld() { # same_overworld A B: the player's spot and the map agree
  local all player
  all=$(diff_px "$1" "$2")
  player=$(diff_px "$1" "$2" "${PLAYER_BOX[@]}")
  echo "    overworld: $all px differ, $player in the player's box"
  [[ $player -eq 0 && $all -le $OW_MAX_DIFF ]]
}

echo "== a. real saves continue natively as in mGBA"
for pair in teros:romdir-Emerald-U.sav baco:pokedaisy-backup-Emerald.sav; do
  name=${pair%%:*}
  src="$SAVES_DIR/${pair#*:}"
  cp "$src" "$WORK/$name.sav"
  chmod u+w "$WORK/$name.sav"
  echo "  $name: $(facts "$src")"
  native --save "$WORK/$name.sav" --frames 1650 "${CONTINUE[@]}" \
    --shot "1250:$WORK/$name-n-cont.png" --shot "1650:$WORK/$name-n-ow.png"
  mgba_continue "$src" "$WORK/$name-m"
  box=$(diff_px "$WORK/$name-n-cont.png" "$WORK/$name-m-cont.png" "${CONTINUE_BOX[@]}")
  check "a $name: CONTINUE box identical to mGBA ($box px differ)" test "$box" -eq 0
  check "a $name: same map and spot as mGBA" same_overworld "$WORK/$name-n-ow.png" "$WORK/$name-m-ow.png"
  check "a $name: continuing leaves the file as it was" cmp -s "$src" "$WORK/$name.sav"
  sheet "$OUT/a-$name.png" "native continue:$WORK/$name-n-cont.png" "mGBA continue:$WORK/$name-m-cont.png" \
    "native overworld:$WORK/$name-n-ow.png" "mGBA overworld:$WORK/$name-m-ow.png"
done

echo "== b. a native save continues in mGBA"
src="$SAVES_DIR/romdir-Emerald-U.sav"
check_idle_save "$src" b "$EPOCH"
sav="$WORK/b.sav"
cp "$src" "$sav"
chmod u+w "$sav"
# 3 tiles right, wait past a play-time minute, then save and overwrite.
# shellcheck disable=SC2046
native --save "$sav" --frames 5000 "${CONTINUE[@]}" --press RIGHT@1500:48 \
  $(save_keys 4400 3) --press A@4650 --press A@4750 --shot "4900:$WORK/b-n-saved.png"
echo "  before: $(facts "$src")"
echo "  after:  $(facts "$sav")"
check "b: counter $(fact "$src" counter) -> $(fact "$sav" counter)" \
  test "$(fact "$sav" counter)" -eq $(($(fact "$src" counter) + 1))
check "b: position $(fact "$src" pos) -> $(fact "$sav" pos), 3 tiles right" \
  test "$(fact "$sav" pos)" = "[10, 17]"
check "b: play time $(fact "$src" time) -> $(fact "$sav" time), past a minute" \
  test "$(fact "$sav" time | cut -d: -f1-2)" '>' "$(fact "$src" time | cut -d: -f1-2)"
mgba_continue "$sav" "$WORK/b-m"
mgba_continue "$src" "$WORK/b-m-old"
native --save "$sav" --frames 1650 "${CONTINUE[@]}" --shot "1650:$WORK/b-n-ow.png"
check "b: mGBA continues the native save on the new spot" same_overworld "$WORK/b-m-ow.png" "$WORK/b-n-ow.png"
moved=$(diff_px "$WORK/b-m-ow.png" "$WORK/b-m-old-ow.png")
check "b: mGBA's overworld moved from the old save's ($moved px differ)" test "$moved" -gt 10000
box=$(diff_px "$WORK/b-m-cont.png" "$WORK/b-m-old-cont.png" "${CONTINUE_BOX[@]}")
check "b: mGBA's CONTINUE time changed ($box px differ)" test "$box" -gt 0
sheet "$OUT/b-native-save-in-mgba.png" "native saved:$WORK/b-n-saved.png" \
  "mGBA continue (was 0:05):$WORK/b-m-cont.png" "mGBA overworld:$WORK/b-m-ow.png" \
  "mGBA, save before:$WORK/b-m-old-ow.png"

echo "== c. a new game saved natively continues in mGBA"
sav="$WORK/c.sav"
newgame=(--press START@600 --press START@1150 --press A@1300 --press RIGHT@6900:40 --press RIGHT@7050:30)
# A every 30 frames through Birch, the naming screen (AAAAAAA) and the
# truck, and through Mom's lines in the house; then BAG <name> SAVE, YES.
for f in $(seq 2140 30 5950) $(seq 7400 30 9800); do newgame+=(--press "A@$f"); done
# shellcheck disable=SC2046
native --save "$sav" --frames 10700 "${newgame[@]}" $(save_keys 10000 2) --press A@10400 \
  --shot "7850:$WORK/c-n-littleroot.png" --shot "10700:$WORK/c-n-saved.png"
echo "  native save: $(facts "$sav")"
check "c: the native new game saved in Littleroot" \
  test "$(fact "$sav" map)" = "1.0 LittlerootTown_BrendansHouse_1F"
check "c: the player's name" test "$(fact "$sav" name)" = AAAAAAA
mgba_continue "$sav" "$WORK/c-m"
native --save "$sav" --frames 1650 "${CONTINUE[@]}" --shot "1250:$WORK/c-n-cont.png" \
  --shot "1650:$WORK/c-n-ow.png"
box=$(diff_px "$WORK/c-n-cont.png" "$WORK/c-m-cont.png" "${CONTINUE_BOX[@]}")
check "c: mGBA's CONTINUE box identical to native ($box px differ)" test "$box" -eq 0
check "c: mGBA continues in the house, where native does" same_overworld "$WORK/c-m-ow.png" "$WORK/c-n-ow.png"
sheet "$OUT/c-new-game-in-mgba.png" "native Littleroot:$WORK/c-n-littleroot.png" \
  "native saved:$WORK/c-n-saved.png" "mGBA continue:$WORK/c-m-cont.png" "mGBA overworld:$WORK/c-m-ow.png"

if ((NRO)); then
  echo "== d, e: skipped (--nro)"
else
echo "== d. killed mid-save, a whole save survives"
# The b save sequence, killed inside its flush.
for fault in temp-written old-removed; do
  sav="$WORK/d-$fault.sav"
  cp "$src" "$sav"
  chmod u+w "$sav"
  status=0
  # shellcheck disable=SC2046
  ESMERALDA_SAVE_FAULT=$fault "$BUILD/esmeralda" --headless --rtc-fixed "$EPOCH" --save "$sav" --frames 2500 \
    "${CONTINUE[@]}" --press RIGHT@1500:48 $(save_keys 1700 3) --press A@1950 --press A@2050 \
    >/dev/null 2>&1 || status=$?
  left=$(cd "$WORK" && ls "d-$fault".sav* | tr '\n' ' ')
  check "d $fault: killed by SIGKILL (exit $status), left: $left" test "$status" -eq 137
  native --save "$sav" --frames 10
  echo "    after restart: $(facts "$sav")"
  if [[ $fault == temp-written ]]; then
    check "d $fault: the previous save survives, byte for byte" cmp -s "$src" "$sav"
  else
    check "d $fault: the new save is recovered from the .tmp" test "$(fact "$sav" pos)" = "[10, 17]"
  fi
  check "d $fault: no .tmp after the restart" test ! -e "$sav.tmp"
done
sav="$WORK/d-short.sav"
head -c 5000 "$src" >"$sav.tmp"
native --save "$sav" --frames 10
check "d: a short .tmp from an interrupted first save is dropped" test ! -e "$sav.tmp" -a ! -e "$sav"

echo "== e. the save path"
cp "$src" "$WORK/env.sav"
ESMERALDA_SAVE="$WORK/env.sav" native --frames 1250 "${CONTINUE[@]}" --shot "1250:$WORK/e-env.png"
box=$(diff_px "$WORK/e-env.png" "$WORK/teros-n-cont.png" "${CONTINUE_BOX[@]}")
check "e: ESMERALDA_SAVE names the save ($box px differ from --save)" test "$box" -eq 0
mkdir "$WORK/beside"
cp "$BUILD/esmeralda" "$WORK/beside/"
cp "$src" "$WORK/beside/emerald.sav"
(cd "$ROOT" && "$WORK/beside/esmeralda" --headless --narrow --rtc-fixed "$EPOCH" --frames 1250 "${CONTINUE[@]}" \
  --shot "1250:$WORK/e-beside.png" >/dev/null)
box=$(diff_px "$WORK/e-beside.png" "$WORK/teros-n-cont.png" "${CONTINUE_BOX[@]}")
check "e: emerald.sav beside the executable is the default ($box px differ)" test "$box" -eq 0

fi

echo "== f. the cartridge clock drives the time-based events as in mGBA"
seconds() { # seconds 20d10:25:43
  local d=${1%%d*} h m s
  IFS=: read -r h m s <<<"${1#*d}"
  echo $((d * 86400 + 10#$h * 3600 + 10#$m * 60 + 10#$s))
}
for pair in teros:romdir-Emerald-U.sav baco:pokedaisy-backup-Emerald.sav; do
  name=${pair%%:*}
  src="$SAVES_DIR/${pair#*:}"
  check_idle_save "$src" "f $name" 1798761600
  old=$(fact "$src" clock)
  n=$(fact "$WORK/f $name-idle.sav" clock)
  m=$(fact "$WORK/f $name-idle-mgba.sav" clock)
  check "f $name: time-based events ran natively (clock $old -> $n)" test "$n" != "$old"
  gap=$(($(seconds "$m") - $(seconds "$n")))
  check "f $name: native clock $n, mGBA $m: $gap s apart" test "$gap" -ge 0 -a "$gap" -le 90
done

echo "== $failures failed"
[[ $failures -eq 0 ]]
