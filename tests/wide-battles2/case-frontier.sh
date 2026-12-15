# Sourced by run.sh. The Battle Frontier's facilities, one replay each
# (frontier-*.replay), each from a fixture that continues in the facility's
# lobby, in front of its attendant, with three Pokemon (different species,
# no held items; the Lv. 50 mode keeps the fixture's stats, a test's knob):
# the Tower, the Factory (rental and swap screens), the Pike (a wild Pokemon
# room, a healing room, a trainer's doubles room), the Arena (the referee's
# judgement), the Palace, the Pyramid (the dark floor, the Pyramid's bag, a
# wild battle) and the Dome (info card, tourney tree, a match). Strong
# Pokemon end the fights quickly; the Arena's are weak attackers with huge
# defences, so that no duel ends before its three turns and the judgement.
# The screens that are not battles (the Factory's, the Dome's tree, the
# Pyramid's bag) go through the checks as the case's extra callbacks.
frontier_fixture() { # frontier_fixture NAME MAP X Y strong|weak
  local stats="500:300:300:300:300:300"
  [[ $5 == weak ]] && stats="999:1:999:999:1:999"
  fixture "frontier-$1" party:3 \
    mon:0:SPECIES_SALAMENCE:50:MOVE_DRAGON_CLAW/MOVE_EARTHQUAKE/MOVE_FLAMETHROWER/MOVE_ROCK_SLIDE \
    mon:1:SPECIES_METAGROSS:50:MOVE_METEOR_MASH/MOVE_EARTHQUAKE/MOVE_PSYCHIC/MOVE_SHADOW_BALL \
    mon:2:SPECIES_TYRANITAR:50:MOVE_CRUNCH/MOVE_EARTHQUAKE/MOVE_ROCK_SLIDE/MOVE_FIRE_BLAST \
    "stats:0:$stats" "stats:1:$stats" "stats:2:$stats" "warp:$2:$3:$4"
}
# frontier_seen CASE REGEX: the case's trace has a line for a callback that matches.
frontier_seen() { grep -Eq "^[0-9]+ ($2) " "$OUT/$1/trace.txt"; }
# frontier_logged CASE REGEX: the replay's log has it.
frontier_logged() { grep -Eq "$2" "$OUT/$1/trace/run.log"; }
# frontier_screens_black CASE: in the wide run, a captured frame of a screen that is neither a battle's nor
# the field's (the rental and swap screens, the tourney tree, the bag...) has black margins, whether or not
# the trace says the frame was wide: those screens are the GBA's 240 between black bars (a sprite beyond
# the GBA's edge must not show), and tools/check-battle-margins.py checks the bars of the narrow frames only.
frontier_screens_black() {
  python3 -I - "$ROOT/tools/check-battle-margins.py" "$OUT/$1" <<'EOF_PY'
import importlib.util, os, re, sys
spec = importlib.util.spec_from_file_location("cbm", sys.argv[1])
cbm = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cbm)
case = sys.argv[2]
trace = cbm.Trace(os.path.join(case, "trace.txt"))
field = re.compile(r"^(CB2_(Overworld|LoadMap|DoChangeMap|ReturnToField|ContinueSavedGame|GoToMainMenu|InitMainMenu|MainMenu)|MainCB2)")
bad, seen = [], 0
for name in sorted(os.listdir(os.path.join(case, "wide"))):
    frame = int(name[1:-4])
    callback = trace.at(frame)[0]
    if callback in cbm.BATTLE_CALLBACKS or field.match(callback):
        continue
    width, data = cbm.load(os.path.join(case, "wide", name))
    margin = (width - cbm.GBA_WIDTH) // 2
    sides = cbm.block(data, width, 0, margin, 0, cbm.HEIGHT) + cbm.block(data, width, margin + cbm.GBA_WIDTH, width, 0, cbm.HEIGHT)
    seen += 1
    if sides.strip(b"\0"):
        bad.append(frame)
print(f"{seen} frames of other screens, margins not black in {len(bad)}" + (f": {bad[:10]}" if bad else ""))
sys.exit(1 if bad else 0)
EOF_PY
}
# frontier_count CASE REGEX: how many lines of the replay's log have it.
frontier_count() { grep -Ec "$2" "$OUT/$1/trace/run.log" || true; }

# facility  lobby map (the attendant's tile)                X   Y   stats   step extra callbacks
FRONTIER=(
  "tower    MAP_BATTLE_FRONTIER_BATTLE_TOWER_LOBBY            6   6   strong  6"
  "factory  MAP_BATTLE_FRONTIER_BATTLE_FACTORY_LOBBY          4   8   strong  8    SelectScreen|SwapScreen|Swap_CB2"
  "pike     MAP_BATTLE_FRONTIER_BATTLE_PIKE_LOBBY             5   6   strong  8"
  "arena    MAP_BATTLE_FRONTIER_BATTLE_ARENA_LOBBY            7   8   weak    8"
  "palace   MAP_BATTLE_FRONTIER_BATTLE_PALACE_LOBBY           5   7   strong  6"
  "pyramid  MAP_BATTLE_FRONTIER_BATTLE_PYRAMID_LOBBY          7   13  strong  6    PyramidBag"
  "dome     MAP_BATTLE_FRONTIER_BATTLE_DOME_LOBBY             5   11  strong  8    CB2_TourneyTree"
)
for fr_entry in "${FRONTIER[@]}"; do
  read -r fr_facility fr_map fr_x fr_y fr_stats fr_step fr_extra <<< "$fr_entry"
  wanted "frontier-$fr_facility" || continue
  frontier_fixture "$fr_facility" "$fr_map" "$fr_x" "$fr_y" "$fr_stats"
  play "frontier-$fr_facility" "frontier-$fr_facility" "$OUT/frontier-$fr_facility.sav" "$fr_step" "$fr_extra" || continue
  check "frontier-$fr_facility: the challenge ends in a battle won" frontier_logged "frontier-$fr_facility" "battle over: WON"
  if [[ -n $fr_extra ]]; then
    check "frontier-$fr_facility: the other screens' margins are black" frontier_screens_black "frontier-$fr_facility"
  fi
done

if wanted frontier-tower; then
  check "frontier-tower: the first battle, then the attendant's menu" \
    frontier_logged frontier-tower "frontier: tower: battle 1 over"
fi
if wanted frontier-factory; then
  for cb in CB2_SelectScreen CB2_InitSwapScreen Swap_CB2 CB2_InitSummaryScreen; do
    check "frontier-factory: $cb ran" frontier_seen frontier-factory "$cb"
  done
  check "frontier-factory: the swap went through" frontier_logged frontier-factory "frontier: factory: swapped"
fi
if wanted frontier-pike; then
  check "frontier-pike: four rooms" frontier_logged frontier-pike "frontier: pike: four rooms done"
  check "frontier-pike: wild Pokemon room battles" test "$(frontier_count frontier-pike 'battle: wild')" -ge 2
  check "frontier-pike: a trainer's battle" test "$(frontier_count frontier-pike 'battle: trainer')" -ge 1
fi
if wanted frontier-pyramid; then
  check "frontier-pyramid: the Pyramid's bag screen ran" frontier_seen frontier-pyramid CB2_PyramidBag
  check "frontier-pyramid: a wild battle on the floor" frontier_logged frontier-pyramid "battle: wild"
fi
if wanted frontier-dome; then
  check "frontier-dome: the tourney tree ran" frontier_seen frontier-dome CB2_TourneyTree
  check "frontier-dome: the match" frontier_logged frontier-dome "battle: trainer"
fi
