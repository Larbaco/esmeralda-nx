#!/usr/bin/env bash
# The port's settings file (platform/settings.h) and the OPTION menu's port
# page (patch 0101), headless from clean starts:
#   1. change.replay toggles LANGUAGE both ways on the port page and SCREEN in the
#      field both ways; settings.txt then holds screen=gba, keeps a line it
#      does not know, and the field frames are 240 and 284 wide (the wide one
#      with no undrawn margin cell, --wide-debug);
#   2. a restart loads Portuguese at 240 (language.replay);
#   3. --narrow on a file that says wide is in effect and leaves the file alone;
#   4. no file, a binary file, a file of bad values: the defaults
#      (defaults.replay), and no file is written;
#   5. an interrupted write: a whole settings.txt.tmp without settings.txt is
#      recovered, a short one dropped.
#   6-8. field shortcuts, quit, speed, remapping, reset, and the sound at
#      2x, 3x and 2x equal to the 1x sound (its tempo kept, patch 0180).
# usage: tests/settings/run.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${1:-$ROOT/build/dev}"
OUT="${2:-$ROOT/build/settings}"
rm -rf "$OUT"
mkdir -p "$OUT"
FILE="$OUT/settings.txt"
failed=0

check() { # check NAME COMMAND...
  if "${@:2}"; then echo "PASS $1"; else echo "FAIL $1"; failed=1; fi
}
play() { # play NAME SCRIPT [OPTIONS...]: the replay passes
  mkdir -p "$OUT/$1"
  "$BUILD/esmeralda" --headless --replay "$ROOT/tests/settings/$2.replay" --replay-out "$OUT/$1" "${@:3}" \
    > "$OUT/$1/stdout.log" 2> "$OUT/$1/stderr.log"
}
# The wide column of --trace at frame N of a run (the trace has a line when
# something changes).
traced_wide() {
  awk -v n="$2" '$1 !~ /^#/ && $1 <= n { wide = $NF } END { print wide }' "$1"
}
width() { python3 -I -c 'import sys; from PIL import Image; print(Image.open(sys.argv[1]).width)' "$1"; }
# No margin cell the field never drew: --wide-debug shows those magenta.
no_undrawn() {
  python3 -I - "$1" <<'EOF_PY'
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGB")
w, h = im.size
bad = [(x, y) for y in range(h) for x in list(range(22)) + list(range(w - 22, w)) if im.getpixel((x, y)) == (248, 0, 248)]
sys.exit(1 if w != 284 or bad else 0)
EOF_PY
}

# The GBA's 240 columns of two frames, either width, are the same.
same_center() {
  python3 -I - "$1" "$2" <<'EOF_PY'
import sys
from PIL import Image
def center(path):
    im = Image.open(path).convert("RGB")
    x = (im.width - 240) // 2
    return list(im.crop((x, 0, x + 240, 160)).getdata())
sys.exit(0 if center(sys.argv[1]) == center(sys.argv[2]) else 1)
EOF_PY
}

# The start menu's window, GBA columns 17-29 (from one tile left of its frame),
# is the same in two frames but for the cursor's column (GBA x 152-159): it
# opens at the width it keeps when the cursor moves. With "frame", only the
# frame's columns and the tile left of it (GBA x 136-151 and 232-239): the
# same window with other labels.
same_start_window() {
  python3 -I - "$@" <<'EOF_PY'
import sys
from PIL import Image
frame = sys.argv[3:] == ["frame"]
def window(path):
    im = Image.open(path).convert("RGB")
    x = (im.width - 240) // 2
    cols = [gx for gx in range(136, 240) if not 152 <= gx < (232 if frame else 160)]
    return [im.getpixel((x + gx, y)) for y in range(160) for gx in cols]
sys.exit(0 if window(sys.argv[1]) == window(sys.argv[2]) else 1)
EOF_PY
}

printf '# a comment\nfuture_key=7\n' > "$FILE"
check "1 change.replay passes" play change change --settings "$FILE" --wide-debug --trace "$OUT/change.trace"
check "1 settings.txt says screen=gba" grep -qx 'screen=gba' "$FILE"
check "1 settings.txt says filter=sharp (no filter on this host)" grep -qx 'filter=sharp' "$FILE"
check "1 settings.txt says language=pt-BR" grep -qx 'language=pt-BR' "$FILE"
check "1 settings.txt keeps the line it does not know" grep -qx 'future_key=7' "$FILE"
check "1 settings.txt keeps the comment" grep -qx '# a comment' "$FILE"
check "1 the field at GBA width is 240 wide" test "$(width "$OUT/change/field-gba.png")" = 240
check "1 the field back at WIDE is 284 wide, every margin cell drawn" no_undrawn "$OUT/change/field-wide.png"
shot_frame() { awk -v s="screenshot $1" 'index($0, s) { print $1 }' "$OUT/change/run.log"; }
check "1 the field back at WIDE draws the wide view" test "$(traced_wide "$OUT/change.trace" "$(shot_frame field-wide)")" = 1
check "1 the field at GBA does not" test "$(traced_wide "$OUT/change.trace" "$(shot_frame field-gba-again)")" = 0
check "1 the field at GBA again is 240 wide" test "$(width "$OUT/change/field-gba-again.png")" = 240
check "1 the game's page is the same after the port page" same_center "$OUT/change/option-game.png" \
  "$OUT/change/option-game-again.png"
cp "$FILE" "$OUT/after-change.txt"

check "2 a restart loads screen=gba" play loaded language --settings "$FILE"
check "2 its frames are 240 wide" test "$(width "$OUT/loaded/option-game.png")" = 240
check "2 switching to Portuguese redraws the game options" test \
  "$(sha256sum < "$OUT/change/option-game-pt.png")" != "$(sha256sum < "$OUT/change/option-game-again.png")"
check "2 the page after restart matches switching live" same_center "$OUT/loaded/option-game.png" \
  "$OUT/change/option-game-pt.png"

printf 'screen=wide\n' > "$FILE"
check "3 --narrow on screen=wide: 240" play narrow loaded --settings "$FILE" --narrow
check "3 the file still says screen=wide" test "$(cat "$FILE")" = 'screen=wide'

rm -f "$FILE"
check "4 no file: the defaults" play missing defaults --settings "$FILE"
check "4 no file is written" test ! -e "$FILE"
head -c 4096 /dev/urandom > "$FILE"
check "4 a binary file: the defaults" play binary defaults --settings "$FILE"
printf 'language=unknown\nscreen=banana\nfilter\n=gba\nscreen\n' > "$FILE"
check "4 bad values: the defaults" play bad-values defaults --settings "$FILE"
check "4 its frames are 284 wide" test "$(width "$OUT/bad-values/title.png")" = 284

rm -f "$FILE"
printf 'screen=gba\n' > "$FILE.tmp"
check "5 a whole settings.txt.tmp is recovered" play recovered loaded --settings "$FILE"
check "5 into settings.txt" test "$(cat "$FILE" 2> /dev/null)" = 'screen=gba' -a ! -e "$FILE.tmp"
rm -f "$FILE"
printf 'screen=gb' > "$FILE.tmp"
check "5 a short settings.txt.tmp is dropped" play dropped defaults --settings "$FILE"
check "5 and removed" test ! -e "$FILE.tmp"

# Controls are physical presses. A swapped pair must work after reopening
# the settings file, including actions that never reach GBA KEYINPUT.
check "6 defaults and field shortcuts, quit prompt" play field field
check "6 map locked before PokéNav" grep -q 'scene: X map unavailable' "$OUT/field/stderr.log"
check "6 NO and B cancel" test "$(grep -c 'scene: quit canceled' "$OUT/field/stderr.log")" = 2
check "6 YES exits" grep -q 'scene: quit yes' "$OUT/field/stderr.log"
check "6 START opens with QUIT GAME" grep -q 'scene: start menu: 6 entries, 10 tiles wide' "$OUT/field/stderr.log"
check "6 START keeps its width when the cursor moves" same_start_window "$OUT/field/start-first.png" \
  "$OUT/field/start-moved.png"
printf 'language=pt-BR\n' > "$OUT/pt.txt"
check "6 Portuguese field controls" play field-pt field --settings "$OUT/pt.txt"
check "6 translated confirmation" test "$(sha256sum < "$OUT/field/quit.png")" != "$(sha256sum < "$OUT/field-pt/quit.png")"
check "6 Portuguese YES exits" grep -q 'scene: quit yes' "$OUT/field-pt/stderr.log"
check "6 Portuguese START keeps its width when the cursor moves" same_start_window \
  "$OUT/field-pt/start-first.png" "$OUT/field-pt/start-moved.png"
check "6 START is as wide in both languages" same_start_window "$OUT/field/start-first.png" \
  "$OUT/field-pt/start-first.png" frame

check "7 change step and swap X/Y" play controls controls --settings "$FILE"
check "7 step stored" grep -qx speed_step=3 "$FILE"
check "7 X stored" grep -qx bind_x=y "$FILE"
check "7 Y stored" grep -qx bind_y=x "$FILE"
check "7 held trigger steps once, clamp at 1 and 8" test \
  "$(awk '/^scene: Z[LR] speed/ {sub(/,$/, "", $4); print $4}' "$OUT/controls/stderr.log" | paste -sd,)" = 4x,7x,8x,8x,5x,2x,1x,1x,4x
# The fixture is a copy of this test's save with the vanilla PokéNav flag.
python3 -I "$ROOT/tests/settings/map-save.py" "$OUT/field/replay.sav" "$OUT/nav.sav"
check "7 restart with swapped controls" "$BUILD/esmeralda" --headless --save "$OUT/nav.sav" \
  --settings "$FILE" --rtc-fixed 1767268800 --press START@600 --press START@1150 --press A@1300 \
  --press Y@1550 --press B@1700 --press X@1880 --press B@2040 --frames 2150 --trace "$OUT/nav.trace" \
  2> "$OUT/nav.log"
check "7 Y opens the map with PokéNav" grep -q ' MCB2_FieldUpdateRegionMap ' "$OUT/nav.trace"
check "7 X opens the bag" grep -q ' CB2_BagMenuRun ' "$OUT/nav.trace"
check "7 both return to the field" test "$(grep -c ' ReturnFromShortcut ' "$OUT/nav.trace")" = 2
check "7 reset buttons" play reset reset --settings "$FILE"
check "7 restart at 1x, step still 3" grep -q 'ZR speed 4x' "$OUT/reset/stderr.log"
check "7 all defaults saved" awk -F= '/^bind_/ {if (substr($1,6)!=$2) bad++; n++} END {exit bad || n!=14}' "$FILE"
check "7 reset survives restart" play restored field --settings "$FILE"
check "7 restored X is map again" grep -q 'scene: X map unavailable' "$OUT/restored/stderr.log"

# Swap a port action with an original GBA button, then try an invalid
# file that would leave the player without START.
printf 'bind_start=zr\nbind_zr=start\n' > "$OUT/trigger.txt"
check "7 START acts as ZR and ZR as START" "$BUILD/esmeralda" --headless --save "$OUT/trigger.sav" \
  --settings "$OUT/trigger.txt" --press START@400:30 --press ZR@600 --press ZR@1150 --frames 1250 \
  --trace "$OUT/trigger.trace" 2> "$OUT/trigger.log"
check "7 button swap reaches main menu" grep -q ' CB2_MainMenu ' "$OUT/trigger.trace"
check "7 START stepped once" test "$(grep -c 'ZR speed 2x' "$OUT/trigger.log")" = 1
printf 'bind_start=zr\n' > "$OUT/trigger.txt"
check "7 invalid swap falls back to defaults" play invalid-swap defaults --settings "$OUT/trigger.txt"
check "7 invalid swap logged" grep -q 'invalid bindings' "$OUT/invalid-swap/stderr.log"

check "7 every two-button swap" python3 -I "$ROOT/tests/settings/button-pairs.py" "$BUILD"

# The sound keeps its tempo at every speed (patch 0180): at speed N the
# sound engine and the mix run in one frame of N, so the recording is the 1x
# run's sound, sample for sample, one frame of sound per engine frame.
check "8 record sound at 1x" "$BUILD/esmeralda" --headless --frames 900 --save "$OUT/audio-1x.sav" \
  --press START@600 --audio-dump "$OUT/sound-1x.wav" 2> "$OUT/sound-1x.log"
check "8 record sound at 2x, 3x and 2x" "$BUILD/esmeralda" --headless --frames 980 --save "$OUT/audio.sav" \
  --press START@600 --press ZR@700:16 --press ZR@800 --press ZL@900 --audio-dump "$OUT/sound.wav" \
  2> "$OUT/sound.log"
check "8 tempo locked at each speed" test \
  "$(awk '/^audio: tempo locked/ {print $6 "@" $9}' "$OUT/sound.log" | paste -sd,)" = 2x@700,3x@800,2x@900
check "8 the sound at 2x, 3x and 2x is the 1x sound, one frame a frame of the engine" \
  python3 -I - "$OUT/sound.wav" "$OUT/sound-1x.wav" <<'EOF_AUDIO'
import sys, wave
def samples(path):
    with wave.open(path) as f:
        return f.getframerate(), f.readframes(f.getnframes())
rate, fast = samples(sys.argv[1])
_, normal = samples(sys.argv[2])
engine_frames = 700 + 100 // 2 + -(-100 // 3) + 80 // 2  # frames 701-980 at 2x, 3x, 2x
assert len(fast) // 4 == engine_frames * 280896 * rate // 16777216, len(fast) // 4
assert fast == normal[:len(fast)]
assert any(fast[701 * 4 * 1097:])
EOF_AUDIO

if ((failed)); then echo "== settings: FAILED (logs in $OUT)"; exit 1; fi
echo "== settings: all passed"
