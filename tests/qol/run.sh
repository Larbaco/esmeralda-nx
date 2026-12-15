#!/usr/bin/env bash
# QoL W1, field/text/battle (patches 0180-0184, docs/NEXT.md), headless:
#   page    the OPTION menu's QOL page: R turns 1 -> 2 -> 3 -> 1, L back,
#           every row set, the list scrolled, Portuguese; settings.txt keeps
#           each toggle and the log has each change
#   then, from the menus replay's save in Petalburg (and a Repel fixture made
#   from it), each scenario with every toggle off (the original game: no
#   "qol:" line) and with its toggle on (the replay asserts the change, the
#   log has the action):
#   text    INSTANT TEXT, HOLD A/B TEXT (the nurse's welcome)
#   field   B TOGGLES RUN, RUN INDOORS (tiles covered in fixed frames)
#   repel   REPEL PROMPT (YES uses a REPEL)
#   pc      PC: B DROPS (B on an empty box slot places the held Pokemon)
#   battle  EXP. SHARE ALL (Wurmple, never sent in, levels up), BAR SPEED
#   bars    BAR SPEED: the healthbox's HP after a hit, the same at each speed
#   off     every toggle written as off in settings.txt: the same run as none
# usage: tests/qol/run.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="${2:-$ROOT/build/qol}"
rm -rf "$OUT"
mkdir -p "$OUT"
failed=0

check() { # check NAME COMMAND...
  if "${@:2}"; then echo "PASS $1"; else echo "FAIL $1"; failed=1; fi
}
play() { # play NAME SCRIPT SAVE SETTINGS: the replay passes (SAVE "" for a clean start)
  mkdir -p "$OUT/$1"
  printf '%b' "$4" > "$OUT/$1/settings.txt"
  "$BUILD/esmeralda" --headless ${3:+--save "$3"} --settings "$OUT/$1/settings.txt" \
    --replay "$ROOT/tests/qol/$2.replay" --replay-out "$OUT/$1" > "$OUT/$1/stdout.log" 2> "$OUT/$1/stderr.log"
}
logged() { grep -q "^scene: qol: $2" "$OUT/$1/stderr.log"; }
quiet() { ! grep -q '^scene: qol:' "$OUT/$1/stderr.log"; }
# The message box's first text line (frame rows 120-136) of two pictures.
same_line1() {
  python3 -I - "$1" "$2" <<'EOF_PY'
import sys
from PIL import Image
def line(path):
    im = Image.open(path).convert("RGB")
    return list(im.crop((0, 120, im.width, 137)).getdata())
sys.exit(0 if line(sys.argv[1]) == line(sys.argv[2]) else 1)
EOF_PY
}
differ() { ! cmp -s "$1" "$2"; }

check "page: page.replay passes" play page page "" ""
for key in instant_text hold_text run_indoors b_toggles_run repel_prompt pc_b_drop exp_share_all; do
  check "page: settings.txt says qol_$key=on" grep -qx "qol_$key=on" "$OUT/page/settings.txt"
  check "page: qol_$key=on logged" grep -q "^scene: qol_$key=on" "$OUT/page/stderr.log"
done
check "page: settings.txt says qol_bar_speed=instant" grep -qx 'qol_bar_speed=instant' "$OUT/page/settings.txt"
check "page: R from page 3 is page 1" cmp -s "$OUT/page/option-game.png" "$OUT/page/option-game-again.png"
check "page: L from page 1 is page 3" cmp -s "$OUT/page/option-qol.png" "$OUT/page/option-qol-again.png"
check "page: the list scrolls" differ "$OUT/page/option-qol-on.png" "$OUT/page/option-qol-scrolled.png"
check "page: Portuguese labels" differ "$OUT/page/option-qol-top.png" "$OUT/page/option-qol-pt.png"

check "base: tests/route/menus.replay passes" "$BUILD/esmeralda" --headless \
  --replay "$ROOT/tests/route/menus.replay" --replay-out "$OUT/base" > "$OUT/base.log" 2>&1
SAVE="$OUT/base/replay.sav"
python3 -I "$ROOT/tests/qol/repel-save.py" "$SAVE" "$OUT/repel.sav"

check "text off: passes" play text-off text "$SAVE" ""
check "text off: no qol line" quiet text-off
check "text off: the first line still printing at 20 frames" differ "$OUT/text-off/nurse-20.png" "$OUT/text-off/nurse-240.png"
check "instant text: passes" play text-instant text "$SAVE" 'qol_instant_text=on\n'
check "instant text: the first line whole at 20 frames" same_line1 "$OUT/text-instant/nurse-20.png" "$OUT/text-off/nurse-240.png"
check "instant text: logged" logged text-instant 'instant text, window 0'
check "hold A/B: passes (YES/NO reached holding A)" play text-hold text "$SAVE" 'qol_hold_text=on\n'
check "hold A/B: logged" logged text-hold 'hold A/B advanced text'

check "field off: passes (2 tiles walking)" play field-off field "$SAVE" ""
check "field off: no qol line" quiet field-off
check "B toggles run: passes (4 tiles, then 2)" play field-b field "$SAVE" 'qol_b_toggles_run=on\n'
check "B toggles run: on logged" logged field-b 'B run on'
check "B toggles run: off logged" logged field-b 'B run off'
check "run indoors: passes (4 tiles in the Pokemon Center)" play field-indoors field "$SAVE" 'qol_run_indoors=on\n'
check "run indoors: logged" logged field-indoors 'run indoors, map'

check "repel off: passes (no REPEL used)" play repel-off repel "$OUT/repel.sav" ""
check "repel off: no qol line" quiet repel-off
check "repel prompt: passes (YES used a REPEL)" play repel-on repel "$OUT/repel.sav" 'qol_repel_prompt=on\n'
check "repel prompt: asked" logged repel-on 'repel prompt, item 86'
check "repel prompt: used" logged repel-on 'repel prompt: used, 100 steps'
check "repel prompt: the prompt differs from the game's message" differ \
  "$OUT/repel-off/repel-wore-off.png" "$OUT/repel-on/repel-wore-off.png"

check "pc off: passes (holding message, PLACE)" play pc-off pc "$SAVE" ""
check "pc off: no qol line" quiet pc-off
check "pc B drops: passes" play pc-on pc "$SAVE" 'qol_pc_b_drop=on\n'
check "pc B drops: logged" logged pc-on 'pc drop, slot 0'

check "battle off: passes (Wurmple stays at 3)" play battle-off battle "$SAVE" ""
check "battle off: no qol line" quiet battle-off
check "exp share all: passes (Wurmple reaches 4)" play battle-share battle "$SAVE" 'qol_exp_share_all=on\n'
check "exp share all: logged" logged battle-share 'exp share 1 mons'
check "bar speed fast: passes" play battle-fast battle "$SAVE" 'qol_bar_speed=fast\n'
check "bar speed fast: HP bars logged" logged battle-fast 'HP bar fast'
check "bar speed instant: passes" play battle-instant battle "$SAVE" 'qol_bar_speed=instant\n'
check "bar speed instant: EXP bars logged" logged battle-instant 'EXP bar instant'
# A bar's last value, then -1 (done) the next frame, as the original's last two.
check "bar speed instant: every bar in 2 frames" test -z \
  "$(grep '^scene: qol: .* bar instant' "$OUT/battle-instant/stderr.log" | grep -v ', 2 frames at')"

# The player's healthbox, HP bar and number (frame x 196-249, y 88-107).
same_hp() {
  python3 -I - "$1" "$2" <<'EOF_PY'
import sys
from PIL import Image
crop = lambda p: list(Image.open(p).convert("RGB").crop((196, 88, 250, 108)).getdata())
sys.exit(0 if crop(sys.argv[1]) == crop(sys.argv[2]) else 1)
EOF_PY
}
check "bars normal: passes (Mudkip hit, 31/33)" play bars-normal bars "$SAVE" ""
for speed in fast instant; do
  check "bars $speed: passes (Mudkip hit, 31/33)" play "bars-$speed" bars "$SAVE" "qol_bar_speed=$speed\n"
  check "bars $speed: the healthbox shows the same HP as at normal speed" same_hp \
    "$OUT/bars-normal/hit.png" "$OUT/bars-$speed/hit.png"
done

ALL_OFF='qol_instant_text=off\nqol_bar_speed=normal\nqol_hold_text=off\nqol_run_indoors=off\n'
ALL_OFF+='qol_b_toggles_run=off\nqol_repel_prompt=off\nqol_pc_b_drop=off\nqol_exp_share_all=off\n'
check "off: battle with every toggle written off passes" play battle-all-off battle "$SAVE" "$ALL_OFF"
check "off: the same run log as with none" cmp -s "$OUT/battle-off/run.log" "$OUT/battle-all-off/run.log"
check "off: text with every toggle written off passes" play text-all-off text "$SAVE" "$ALL_OFF"
check "off: the same run log and pictures as with none" eval \
  'cmp -s "$OUT/text-off/run.log" "$OUT/text-all-off/run.log" && cmp -s "$OUT/text-off/nurse-20.png" "$OUT/text-all-off/nurse-20.png"'

if ((failed)); then echo "== qol: FAILED (logs in $OUT)"; exit 1; fi
echo "== qol: all passed"
