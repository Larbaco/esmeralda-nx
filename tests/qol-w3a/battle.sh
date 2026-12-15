# QoL W3a, battle: B TO RUN (qol_b_to_run) and R: LAST BALL (qol_last_ball).
# Wild battles in Route 102's grass from the menus replay's save; the
# fixtures are made by fixture.py and battle-fixture.py.
battle_fixture() { # battle_fixture BASE.sav NAME ARGS...: $OUT/NAME.sav
  python3 -I "$HERE/battle-fixture.py" "$1" "$OUT/$2.sav" "${@:3}"
}
qol_lines() { grep -c "^qol: $2" "$OUT/$1/stderr.log" || true; }
not() { ! "$@"; }
# The action menu's window (the right half of the bottom third): the sprites
# above it bob from frame to frame, the menu does not.
same_menu() {
  python3 -I - "$1" "$2" <<'EOF_PY'
import sys
from PIL import Image
def menu(path):
    im = Image.open(path).convert("RGB")
    return list(im.crop((im.width * 11 // 20, im.height * 3 // 4, im.width, im.height)).getdata())
sys.exit(0 if menu(sys.argv[1]) == menu(sys.argv[2]) else 1)
EOF_PY
}
fixture great --item GREAT_BALL:2
battle_fixture "$SAVE" full --full-storage
battle_fixture "$SAVE" l-equals-a --button-mode l=a

check "b to run off: passes (B does nothing)" play brun-off battle-brun "$SAVE" ""
check "b to run off: no qol line" quiet brun-off
check "b to run: passes (the cursor on RUN, a second B, A runs)" play brun-on battle-brun "$SAVE" 'qol_b_to_run=on\n'
check "b to run: logged, once" test "$(qol_lines brun-on 'b to run, 0')" = 1
check "b to run: the same menu before B" same "$OUT/brun-off/menu.png" "$OUT/brun-on/menu.png"
check "b to run: the cursor on RUN differs from the original" not same_menu "$OUT/brun-off/after-b.png" "$OUT/brun-on/after-b.png"
check "b to run: off, B leaves the menu as it was" same_menu "$OUT/brun-off/menu.png" "$OUT/brun-off/after-b.png"
check "b to run: a second B changes nothing" same_menu "$OUT/brun-on/after-b.png" "$OUT/brun-on/after-b2.png"

check "last ball off: passes (R does nothing)" play ball-first-off battle-ball-first "$SAVE" ""
check "last ball off: no qol line" quiet ball-first-off
check "last ball: passes (R throws a POKE BALL)" play ball-first-on battle-ball-first "$SAVE" 'qol_last_ball=on\n'
check "last ball: logged (POKE BALL is item 4)" logged ball-first-on 'last ball, item 4'
check "last ball: the throw's text replaces the menu" differ "$OUT/ball-first-off/after-r.png" "$OUT/ball-first-on/throw.png"

check "last ball off: passes (the bag's GREAT BALL, then R does nothing)" play ball-last-off battle-ball-last "$OUT/great.sav" ""
check "last ball off: no qol line" quiet ball-last-off
check "last ball: passes (GREAT BALL from the bag, then R: GREAT BALL, then POKE BALL)" \
  play ball-last-on battle-ball-last "$OUT/great.sav" 'qol_last_ball=on\n'
check "last ball: logged GREAT BALL (item 3), then POKE BALL (item 4), nothing else" test \
  "$(grep '^qol: last ball' "$OUT/ball-last-on/stderr.log" | sed 's/ at frame.*//' | tr '\n' ';')" = \
  'qol: last ball, item 3;qol: last ball, item 4;'

check "last ball off: box full, passes (R does nothing)" play ball-full-off battle-ball-full "$OUT/full.sav" ""
check "last ball off: box full, no qol line" quiet ball-full-off
check "last ball: box full, passes (R refused, the ball kept)" play ball-full-on battle-ball-full "$OUT/full.sav" 'qol_last_ball=on\n'
check "last ball: box full, logged" logged ball-full-on 'last ball, box full 4'
check "last ball: box full, no ball thrown" not logged ball-full-on 'last ball, item'

# BUTTON MODE L=A, the bag's L/R pockets on in both runs.
check "buttons off: passes (B and R do nothing in the menu; the bag's R turns the pocket)" \
  play buttons-off battle-buttons "$OUT/l-equals-a.sav" 'qol_bag_pockets_lr=on\n'
check "buttons off: only the bag pocket's qol line" test \
  "$(grep '^qol:' "$OUT/buttons-off/stderr.log" | grep -vc 'bag pocket')" = 0
check "buttons: passes (B takes the cursor to RUN; the bag's R turns the pocket; R throws)" \
  play buttons-on battle-buttons "$OUT/l-equals-a.sav" 'qol_bag_pockets_lr=on\nqol_b_to_run=on\nqol_last_ball=on\n'
check "buttons: B to run from the POKEMON slot logged" logged buttons-on 'b to run, 2'
check "buttons: the bag's R still turns the pocket" logged buttons-on 'bag pocket R'
check "buttons: R threw a POKE BALL" logged buttons-on 'last ball, item 4'
