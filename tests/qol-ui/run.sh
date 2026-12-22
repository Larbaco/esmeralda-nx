#!/usr/bin/env bash
# QoL wave 1, the UI toggles on the OPTION menu's QOL page (docs/FEATURES.md,
# "The QOL page"), headless from clean starts:
#   1. option.replay: R twice reaches QOL, both rows turn ON and are written to
#      settings.txt; L goes back through PORT OPTION to the game's page.
#   2. bag.replay: with L/R BAG POCKET ON, R and L turn the pocket (L from
#      ITEMS wraps to KEY ITEMS); OFF, they do nothing; with BUTTON MODE L=A
#      only R turns it and L stays A.
#   3. bag-remap.replay: the pocket keys follow the remapping (X bound to R).
#   4. EFFECTIVENESS ON, on tests/route/first-gym.replay in English wide,
#      English GBA width and Portuguese: the route's log is unchanged, boot.log
#      has a qol line for each icon (all five kinds), and the move menu against
#      a TAILLOW (no effect), a LOTAD (not very effective) and Roxanne's
#      GEODUDE (super effective) shows the icons (frames found from the log).
# usage: tests/qol-ui/run.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="${2:-$ROOT/build/qol-ui}"
rm -rf "$OUT"
mkdir -p "$OUT"
failed=0

check() { # check NAME COMMAND...
  if "${@:2}"; then echo "PASS $1"; else echo "FAIL $1"; failed=1; fi
}
play() { # play NAME SCRIPT [OPTIONS...]: the replay passes
  mkdir -p "$OUT/$1"
  "$BUILD/esmeralda" --headless --replay "$ROOT/tests/qol-ui/$2.replay" --replay-out "$OUT/$1" "${@:3}" \
    > "$OUT/$1/stdout.log" 2> "$OUT/$1/stderr.log"
}
same() { cmp -s "$1" "$2"; }
qol_lines() { grep -c "^qol: $2" "$OUT/$1/stderr.log" || true; }

check "1 option.replay passes" play option option --settings "$OUT/option.txt"
check "1 settings.txt says qol_bag_pockets_lr=on" grep -qx 'qol_bag_pockets_lr=on' "$OUT/option.txt"
check "1 settings.txt says qol_move_effectiveness=on" grep -qx 'qol_move_effectiveness=on' "$OUT/option.txt"
check "1 both toggles logged" test "$(grep -c '^scene: qol_.*=on at frame' "$OUT/option/stderr.log")" = 2
check "1 L wraps from the game's page to QOL" same "$OUT/option/qol-page-on.png" "$OUT/option/qol-page-again.png"
check "1 R wraps from QOL to the game's page" same "$OUT/option/game-page.png" "$OUT/option/game-page-again.png"
printf 'language=pt-BR\n' > "$OUT/option-pt.txt"
check "1 option.replay passes in Portuguese" play option-pt option --settings "$OUT/option-pt.txt"

printf 'qol_bag_pockets_lr=on\n' > "$OUT/bag-on.txt"
check "2 bag.replay passes, ON" play bag-on bag --settings "$OUT/bag-on.txt"
check "2 ON: R, L, L, R logged, then R with L=A" test \
  "$(sed -n 's/^qol: bag pocket \(.\) from pocket \([0-9]\) at.*/\1\2/p' "$OUT/bag-on/stderr.log" | paste -sd,)" = R0,L1,L0,R4,R0
check "2 bag.replay passes, OFF" play bag-off bag
check "2 OFF: no pocket turned by L or R" test "$(qol_lines bag-off 'bag pocket')" = 0
printf 'qol_bag_pockets_lr=on\nbind_x=r\nbind_r=x\n' > "$OUT/bag-remap.txt"
check "3 bag-remap.replay passes" play bag-remap bag-remap --settings "$OUT/bag-remap.txt"
check "3 X bound to R turned the pocket once" test "$(qol_lines bag-remap 'bag pocket R')" = 1

# The route with EFFECTIVENESS ON. Pass 1 logs every icon; pass 2 takes the
# frames after the first icon against each case's types.
route() { # route NAME SETTINGS [OPTIONS...]
  mkdir -p "$OUT/$1"
  "$BUILD/esmeralda" --headless --settings "$OUT/$2" --replay "$ROOT/tests/route/first-gym.replay" \
    --replay-out "$OUT/$1" "${@:3}" > "$OUT/$1/stdout.log" 2> "$OUT/$1/stderr.log"
}
CASES=("taillow NORMAL,FLYING" "lotad WATER,GRASS" "geodude ROCK,GROUND")
shots() { # shots NAME: --shot arguments for frames 4-8 after each case's first icon
  local name=$1 c frame k
  for c in "${CASES[@]}"; do
    frame=$(grep -m1 "types=${c#* } " "$OUT/$name/stderr.log" | sed 's/.* at frame //')
    [[ -n "$frame" ]] || continue
    for k in 4 5 6 7 8; do printf -- '--shot %s:%s/%s/%s-%s.png ' "$((frame + k))" "$OUT" "$name-shots" "${c%% *}" "$k"; done
  done
}
printf 'qol_move_effectiveness=on\n' > "$OUT/icons-en.txt"
printf 'qol_move_effectiveness=on\nscreen=gba\n' > "$OUT/icons-gba.txt"
printf 'qol_move_effectiveness=on\nlanguage=pt-BR\n' > "$OUT/icons-pt.txt"
VARIANTS=(en gba pt)
for v in "${VARIANTS[@]}"; do (route "route-$v" "icons-$v.txt"; echo $? > "$OUT/route-$v.status") & done
wait
for v in "${VARIANTS[@]}"; do
  check "4 $v: the route passes with EFFECTIVENESS ON" test "$(cat "$OUT/route-$v.status")" = 0
done
check "4 en: the route's log is the G1 evidence's" diff -q "$ROOT/docs/evidence/g1/run.log" "$OUT/route-en/run.log"
check "4 gba: the route's log is the G1 evidence's" diff -q "$ROOT/docs/evidence/g1/run.log" "$OUT/route-gba/run.log"
for v in "${VARIANTS[@]}"; do
  for kind in 'super' 'not very' 'neutral' 'no effect' 'status'; do
    check "4 $v: '$kind' icons logged" test "$(qol_lines "route-$v" "effectiveness .* -> $kind at")" -gt 0
  done
done
for line in 'move=WATER_GUN vs types=ROCK,GROUND -> super' 'move=MUD_SLAP vs types=NORMAL,FLYING -> no effect' \
  'move=WATER_GUN vs types=WATER,GRASS -> not very' 'move=TACKLE vs types=NORMAL,NORMAL -> neutral' \
  'move=GROWL vs types=BUG,BUG -> status'; do
  check "4 en: logged '$line'" grep -q "^qol: effectiveness $line at" "$OUT/route-en/stderr.log"
done
for v in "${VARIANTS[@]}"; do
  mkdir -p "$OUT/route-$v-shots"
  # shellcheck disable=SC2046
  (route "route-$v-pass2" "icons-$v.txt" $(shots "route-$v") > /dev/null; echo $? > "$OUT/route-$v-pass2.status") &
done
wait
# The first of a case's frames that shows the move menu with its icons: the
# burst of GROWL (yellow) and the case's own color (green ▲, red ▼).
pick_shots() {
  python3 -I - "$OUT" "${VARIANTS[@]}" <<'EOF_PY'
import pathlib, shutil, sys
from PIL import Image
out = pathlib.Path(sys.argv[1])
want = {"taillow": None, "lotad": "red", "geodude": "green"}
bad = []
for v in sys.argv[2:]:
    for case, color in want.items():
        found = None
        for k in (4, 5, 6, 7, 8):
            path = out / f"route-{v}-shots" / f"{case}-{k}.png"
            if not path.exists():
                continue
            im = Image.open(path).convert("RGB")
            x0 = (im.width - 240) // 2
            box = [im.getpixel((x0 + x, y)) for y in range(117, 155) for x in range(8, 155)]
            yellow = any(r > 230 and g > 180 and b < 60 for r, g, b in box)
            green = any(g > 140 and r < 60 and b < 40 for r, g, b in box)
            red = any(r > 230 and g < 40 and b < 40 for r, g, b in box)
            if yellow and (color is None or (green if color == "green" else red)):
                found = path
                break
        if found is None:
            bad.append(f"{v}/{case}")
        else:
            shutil.copy(found, out / f"moves-{v}-{case}.png")
print(f"move menus with icons: {3 * (len(sys.argv) - 2) - len(bad)} found, missing {bad}")
sys.exit(1 if bad else 0)
EOF_PY
}
check "4 the move menu shows the icons in every case and variant" pick_shots

# OFF at the same frames: the original game's move menu. ON differs from it
# only inside the move names' windows.
mkdir -p "$OUT/route-off-shots"
# shellcheck disable=SC2046
: > "$OUT/off.txt"
route route-off-pass2 off.txt $(shots route-en | sed 's/route-en-shots/route-off-shots/g') || true
only_icons() {
  python3 -I - "$OUT" <<'EOF_PY'
import pathlib, sys
from PIL import Image
out = pathlib.Path(sys.argv[1])
pairs, outside = 0, []
for on in sorted((out / "route-en-shots").glob("*.png")):
    off = out / "route-off-shots" / on.name
    a, b = Image.open(on).convert("RGB"), Image.open(off).convert("RGB")
    x0 = (a.width - 240) // 2
    pairs += 1
    for y in range(a.height):
        for x in range(a.width):
            if a.getpixel((x, y)) != b.getpixel((x, y)):
                gx = x - x0
                if not (16 <= gx < 80 or 88 <= gx < 152) or not 120 <= y < 152:
                    outside.append((on.name, gx, y))
print(f"ON/OFF frame pairs: {pairs}, pixels changed outside the move names' windows: {len(outside)} {outside[:5]}")
sys.exit(1 if outside or not pairs else 0)
EOF_PY
}
check "5 OFF at the same frames: ON changes only the move names' windows" only_icons
check "5 OFF logs no icon" test "$(qol_lines route-off-pass2 effectiveness)" = 0

if ((failed)); then echo "== qol-ui: FAILED (logs in $OUT)"; exit 1; fi
echo "== qol-ui: all passed"
