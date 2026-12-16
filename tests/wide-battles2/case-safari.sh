# Sourced by run.sh. A Safari Zone battle (safari.replay): the entrance's
# attendant, the Safari Zone South's grass, the Safari action menu, GO NEAR,
# a SAFARI BALL and RUN; its own battle controller and text box layout.
if wanted safari; then
  fixture safari party:1 mon:0:SPECIES_COMBUSKEN:20:MOVE_EMBER/MOVE_SCRATCH item:ITEM_POKEBLOCK_CASE:1 \
    money:3000 warp:MAP_ROUTE121_SAFARI_ZONE_ENTRANCE:10:4
  if play safari safari "$OUT/safari.sav" 2; then
    check "safari: the battle ran its course" grep -q "battle over: " "$OUT/safari/trace.out"
  fi
fi
