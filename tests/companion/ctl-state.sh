#!/usr/bin/env bash
# The executor of phone control (platform/companion_control.c, docs/COMPANION.md, "Tests and evidence"), under gdb on the host build: at each of
# the three controller states its view of the battle is what pret's own globals say; at a Safari, Wally, link or recorded battle
# there is no question; and the targets it offers are the ones pret's own HandleInputChooseTarget cycles through.
# usage: tests/companion/ctl-state.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM and gdb)
set -uo pipefail
: "${ESMERALDA_ROM:?set ESMERALDA_ROM to the game ROM}"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="$(realpath -m "${2:-$ROOT/build/companion-ctl-state}")"
failed=0
if ! command -v gdb > /dev/null; then echo "SKIP ctl-state: gdb is not installed"; exit 0; fi
rm -rf "$OUT"
mkdir -p "$OUT"
check() { if "${@:2}"; then echo "PASS $1"; else echo "FAIL $1"; failed=1; fi; }
"$HERE/make-field-save.sh" "$BUILD" "$OUT/base" > "$OUT/base.log" 2>&1 || { echo "FAIL ctl-state: the base save"; exit 1; }
python3 -I "$ROOT/tools/save-fixture.py" "$OUT/base/base.sav" "$OUT/double.sav" party:0 \
  mon:0:SPECIES_COMBUSKEN:20:MOVE_EMBER/MOVE_SCRATCH/MOVE_DOUBLE_KICK/MOVE_GROWL \
  mon:1:SPECIES_MARSHTOMP:20:MOVE_WATER_GUN/MOVE_TACKLE/MOVE_MUD_SHOT/MOVE_GROWL warp:MAP_ROUTE104:25:16
printf 'companion_control=on\ncompanion_pin=482916\n' > "$OUT/settings.txt"
timeout 600 gdb -batch -x "$HERE/ctl-state.gdb" --args "$BUILD/esmeralda" --headless --mute --save "$OUT/double.sav" --settings "$OUT/settings.txt" \
  --replay "$HERE/ctl-state.replay" --replay-out "$OUT/run" --companion-port 0 > "$OUT/gdb.out" 2> "$OUT/gdb.err"
check "ctl-state: the double battle's menus, the battle types and the target cycles under gdb ran" grep -q '^C slot=' "$OUT/gdb.out"
check "ctl-state: the view of the executor is pret's own controller state, battler and cursor at every hook; no question in a Safari, Wally, link or recorded battle; the targets are the game's own cycle" \
  python3 -I "$HERE/ctl_state.py" check "$OUT/gdb.out"

# The server thread says "killed" (thirty wrong PINs); the game thread, at its next frame, turns the setting off, drops the PIN
# from settings.txt and says so on the PORT page (PORT_PIN_VOID).
python3 -I "$ROOT/tools/save-fixture.py" "$OUT/base/base.sav" "$OUT/kill.sav" flag:FLAG_SYS_POKENAV_GET
printf '# a comment\nfuture_key=7\ncompanion_pin=482916\ncompanion_control=on\n' > "$OUT/kill.txt"
timeout 300 gdb -batch -x "$HERE/ctl-kill.gdb" --args "$BUILD/esmeralda" --headless --mute --save "$OUT/kill.sav" --settings "$OUT/kill.txt" \
  --replay "$HERE/map.replay" --replay-out "$OUT/kill" --companion-port 0 > "$OUT/kill.out" 2> "$OUT/kill.err"
check "ctl-kill: control was on, the server's kill turned it off for every thread at once" bash -c \
  'grep -q "^BEFORE control=1 enabled=1" "$1" && grep -q "^AFTER-KILL-CALL enabled=0" "$1"' _ "$OUT/kill.out"
check "ctl-kill: the game thread's next frames turned the setting off and voided the PIN (the PORT page says NEW PIN NEEDED)" \
  grep -q '^AFTER pin=2 control=0 enabled=0' "$OUT/kill.out"
check "ctl-kill: settings.txt says companion_control=off, has no PIN and keeps the other lines" bash -c \
  'grep -qx companion_control=off "$1" && ! grep -q companion_pin "$1" && grep -qx "# a comment" "$1" && grep -qx future_key=7 "$1"' _ "$OUT/kill.txt"
check "ctl-kill: the log says the control was killed, and holds neither PIN" bash -c \
  'grep -q "^companion: control killed" "$1" && ! grep -q 482916 "$1"' _ "$OUT/kill.err"
exit "$failed"
