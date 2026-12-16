# The QOL page's eight W3a rows: set ON, kept in settings.txt, logged, drawn
# in English and Portuguese.
check "page: page.replay passes" play page page "" ""
for key in hm_from_bag sure_bite summary_ivs bike_swap repeat_medicine fast_heal b_to_run last_ball; do
  check "page: settings.txt says qol_$key=on" grep -qx "qol_$key=on" "$OUT/page/settings.txt"
  check "page: qol_$key=on logged" grep -q "^scene: qol_$key=on" "$OUT/page/stderr.log"
done
check "page: the list scrolled to the W3a rows" differ "$OUT/page/option-qol.png" "$OUT/page/option-qol-w3a.png"
check "page: Portuguese labels" differ "$OUT/page/option-qol-w3a.png" "$OUT/page/option-qol-w3a-pt.png"
