# QoL W3a, party: HMS FROM THE BAG, REPEAT MEDICINE and FAST HEAL.
qol_lines() { [[ $(grep -c "^qol: $2" "$OUT/$1/stderr.log") == "$3" ]]; }
# The frames the nurse's replay logs between "nurse start" and "nurse done".
nurse_frames() { awk '/# nurse start/{a=$1} /# nurse done/{b=$1} END{print b-a}' "$OUT/$1/stdout.log"; }
under_60_percent() { (($(nurse_frames "$1") * 100 < $(nurse_frames "$2") * 60)); }

fixture surf --item HM03:1 --flag BADGE05_GET
fixture surf-nobadge --item HM03:1
fixture fly --item HM02:1 --flag BADGE06_GET
fixture fly-nobadge --item HM02:1

check "hm from bag off: Surf at the pond does nothing" play surf-off party-surf "$OUT/surf.sav" ""
check "hm from bag off: Surf, no qol line" quiet surf-off
check "hm from bag on: Surf asks and surfs" play surf-on party-surf "$OUT/surf.sav" 'qol_hm_from_bag=on\n'
check "hm from bag on: Surf logged" logged surf-on 'hm from bag, move 57'
check "hm from bag: the prompt shows only with the toggle" differ "$OUT/surf-off/surf-off.png" "$OUT/surf-on/surf-asked.png"
check "hm from bag on, no badge: no Surf prompt" play surf-nobadge-on party-surf "$OUT/surf-nobadge.sav" 'qol_hm_from_bag=on\n'
check "hm from bag on, no badge: no qol line" quiet surf-nobadge-on

check "hm from bag off: no FLY in the party menu" play fly-off party-fly "$OUT/fly.sav" ""
check "hm from bag off: FLY, no qol line" quiet fly-off
check "hm from bag on: FLY is the lead's second action, the Fly map, then Petalburg" play fly-on party-fly "$OUT/fly.sav" 'qol_hm_from_bag=on\n'
check "hm from bag on: FLY logged" logged fly-on 'hm from bag, move 19'
check "hm from bag: the action menu differs" differ "$OUT/fly-off/party-actions.png" "$OUT/fly-on/party-actions.png"
check "hm from bag on, no badge: FLY says it needs a badge" play fly-nobadge-on party-fly "$OUT/fly-nobadge.sav" 'qol_hm_from_bag=on\n'
check "hm from bag on, no badge: no qol line" quiet fly-nobadge-on

fixture potion --item POTION:3 --hp 0:5
fixture potion-last --item POTION:1 --hp 0:5
fixture candy --item RARE_CANDY:5
fixture ppup --item PP_UP:2

check "repeat medicine off: one POTION returns to the bag" play medicine-off party-medicine "$OUT/potion.sav" ""
check "repeat medicine off: no qol line" quiet medicine-off
check "repeat medicine on: the party menu stays for 2 POTIONs, a third without effect, B" play medicine-on party-medicine "$OUT/potion.sav" 'qol_repeat_medicine=on\n'
check "repeat medicine on: three stays logged" qol_lines medicine-on 'repeat medicine, item 13' 3
check "repeat medicine on: the last POTION returns to the bag" play medicine-last party-medicine "$OUT/potion-last.sav" 'qol_repeat_medicine=on\n'
check "repeat medicine on: the last POTION, no qol line" quiet medicine-last
check "repeat medicine: the screen after a POTION differs" differ "$OUT/medicine-off/medicine-bag.png" "$OUT/medicine-on/medicine-stays.png"

check "repeat medicine off: a RARE CANDY returns to the bag" play candy-off party-candy "$OUT/candy.sav" ""
check "repeat medicine off: RARE CANDY, no qol line" quiet candy-off
check "repeat medicine on: RARE CANDYs stay open, through a new move and the evolution" play candy-on party-candy "$OUT/candy.sav" 'qol_repeat_medicine=on\n'
check "repeat medicine on: four stays logged (the fourth after the evolution)" qol_lines candy-on 'repeat medicine, item 68' 4

check "repeat medicine off: a PP UP returns to the bag" play pp-off party-pp "$OUT/ppup.sav" ""
check "repeat medicine off: PP UP, no qol line" quiet pp-off
check "repeat medicine on: a PP UP leaves the party menu open for the second" play pp-on party-pp "$OUT/ppup.sav" 'qol_repeat_medicine=on\n'
check "repeat medicine on: one stay logged" qol_lines pp-on 'repeat medicine, item 69' 1

fixture hurt --hp 0:5
check "fast heal off: the nurse asks, YES heals" play nurse-off party-nurse "$OUT/hurt.sav" ""
check "fast heal off: no qol line" quiet nurse-off
check "fast heal on: the nurse heals without a question" play nurse-on party-nurse "$OUT/hurt.sav" 'qol_fast_heal=on\n'
check "fast heal on: question logged" logged nurse-on 'fast heal, 0'
check "fast heal on: hand-over line logged" logged nurse-on 'fast heal: no hand-over line'
check "fast heal on: bow logged" logged nurse-on 'fast heal: no bow'
check "fast heal on: farewell logged" logged nurse-on 'fast heal: no farewell'
check "fast heal on: under 60% of the frames of the original" under_60_percent nurse-on nurse-off
