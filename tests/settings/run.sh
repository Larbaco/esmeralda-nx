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

if ((failed)); then echo "== settings: FAILED (logs in $OUT)"; exit 1; fi
echo "== settings: all passed"
