# QoL W3a, field: SURE BITE (fishing) and R SWAPS BIKE.
fixture fish-old --item OLD_ROD:1 --register OLD_ROD
fixture fish-super --item SUPER_ROD:1 --register SUPER_ROD

check "sure bite off: early A fails (no battle)" play fish-early-off field-fish-early "$OUT/fish-old.sav" ""
check "sure bite off: no qol line" quiet fish-early-off
check "sure bite on: early A, then A, is a battle" play fish-early-on field-fish-early "$OUT/fish-old.sav" 'qol_sure_bite=on\n'
check "sure bite on: logged" logged fish-early-on 'sure bite, rod 0'
check "sure bite: the bite and the miss look different" differ "$OUT/fish-early-off/fish-after-early-a.png" "$OUT/fish-early-on/fish-after-early-a.png"

check "sure bite off: a late reel fails (no battle)" play fish-late-off field-fish-late "$OUT/fish-old.sav" ""
check "sure bite off: late, no qol line" quiet fish-late-off
check "sure bite on: a late reel is a battle" play fish-late-on field-fish-late "$OUT/fish-old.sav" 'qol_sure_bite=on\n'
check "sure bite on: late, logged" logged fish-late-on 'sure bite, rod 0'
check "sure bite on, Super Rod: a late reel is a battle" play fish-super-on field-fish-late "$OUT/fish-super.sav" 'qol_sure_bite=on\n'
check "sure bite on, Super Rod: logged" logged fish-super-on 'sure bite, rod 2'

qol_count() { [[ $(grep -c "^qol: $2" "$OUT/$1/stderr.log") == "$3" ]]; }
fixture bike-mach --item MACH_BIKE:1 --register MACH_BIKE

check "bike swap off: R changes nothing" play bike-off field-bike "$OUT/bike-mach.sav" ""
check "bike swap off: no qol line" quiet bike-off
check "bike swap on: R swaps standing, moving, not in a wheelie, not on foot" play bike-on field-bike "$OUT/bike-mach.sav" 'qol_bike_swap=on\n'
check "bike swap on: three swaps, to Acro, Mach, Acro" qol_count bike-on 'bike swap to ' 3
check "bike swap on: the first to the Acro Bike" logged bike-on 'bike swap to 272'
check "bike swap on: back to the Mach Bike" logged bike-on 'bike swap to 259'
check "bike swap: only the Acro Bike pops a wheelie" differ "$OUT/bike-off/bike-wheelie.png" "$OUT/bike-on/bike-wheelie.png"
check "bike swap: OFF's R leaves the picture as before" same "$OUT/bike-off/bike-mach.png" "$OUT/bike-off/bike-after-r.png"
