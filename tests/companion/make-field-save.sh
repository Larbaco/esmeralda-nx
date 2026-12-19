#!/usr/bin/env bash
# The companion app's field fixture: OUT/field.sav, a save with six Pokemon (an
# Egg, a poisoned one, a fainted one, a Japanese-language one, a Hidden Power
# knower, a shiny one), a bag with a TM and an HM, and money; built at test time from the
# menus replay's save by tools/save-fixture.py and tests/companion/fixture.py.
# No save is committed. Also leaves OUT/base.sav.
# usage: tests/companion/make-field-save.sh BUILD_DIR OUT_DIR   (needs ESMERALDA_ROM)
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
BUILD="$(realpath "$1")"
OUT="$2"
mkdir -p "$OUT"
"$BUILD/esmeralda" --headless --mute --replay "$ROOT/tests/route/menus.replay" --replay-out "$OUT/base" > "$OUT/base.out" 2>&1
cp "$OUT/base/replay.sav" "$OUT/base.sav"
python3 -I "$ROOT/tools/save-fixture.py" "$OUT/base.sav" "$OUT/party.sav" party:0 \
  mon:0:SPECIES_MUDKIP:12:MOVE_TACKLE/MOVE_GROWL/MOVE_WATER_GUN/MOVE_MUD_SLAP:ITEM_ORAN_BERRY \
  mon:1:SPECIES_RALTS:8:MOVE_GROWL/MOVE_CONFUSION \
  mon:2:SPECIES_ABRA:10:MOVE_HIDDEN_POWER/MOVE_TELEPORT \
  mon:3:SPECIES_UNOWN:5:MOVE_HIDDEN_POWER \
  mon:4:SPECIES_TOGEPI:1:MOVE_GROWL \
  mon:5:SPECIES_ZIGZAGOON:5:MOVE_TACKLE/MOVE_GROWL \
  item:ITEM_POTION:5 item:ITEM_ANTIDOTE:2 item:ITEM_CHERI_BERRY:3 item:ITEM_ACRO_BIKE:1 money:3200
python3 -I "$HERE/fixture.py" "$OUT/party.sav" "$OUT/field.sav" bag:ITEM_TM28:1 bag:ITEM_HM01:1 egg:4 status:5:8 hp:5:7 \
  nick:0:Kira ppup:0:3/0/0/0 ivs:2:31/30/31/30/30/30 evs:0:4/0/8/0/252/0 jpn:1 ability:2:0 shiny:0
