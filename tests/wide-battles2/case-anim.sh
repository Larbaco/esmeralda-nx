# Sourced by run.sh. Move animations with their own background
# (anim.replay): seven leads, each with up to four moves, cover every move
# background a battle loads (BG_GHOST, BG_PSYCHIC, BG_THUNDER, BG_SKY,
# BG_AURORA, BG_HIGHSPEED_*, BG_BUG_*, BG_COSMIC, BG_DARK, BG_DRILL, BG_ICE,
# BG_IMPACT_*, BG_IN_AIR, BG_SOLAR_BEAM_*, BG_GUILLOTINE_*, BG_FISSURE), plus
# SURF's wave and HYPER BEAM.
# The lead: tiny attack stats, a huge HP, Defense and Speed (stats are the
# fixture's: a test's knob), so it outruns and outlasts the foe and its
# moves barely scratch it. Level 2, or 100 for the one-hit KOs.
anim_fixture() { # anim_fixture CASE LEVEL MOVES
  fixture "$1" party:1 "mon:0:SPECIES_ALAKAZAM:$2:$3" stats:0:999:1:999:999:1:999 warp:MAP_ROUTE104:2:8
}
declare -A ANIM=(
  [A]="2 MOVE_PSYCHIC/MOVE_NIGHT_SHADE/MOVE_SURF/MOVE_THUNDER"
  [B]="2 MOVE_HYPER_BEAM/MOVE_SKY_ATTACK/MOVE_EXTREME_SPEED/MOVE_AURORA_BEAM"
  [C]="2 MOVE_SILVER_WIND/MOVE_COSMIC_POWER/MOVE_CRUNCH/MOVE_MEGAHORN"
  [D]="2 MOVE_ICY_WIND/MOVE_HYPER_FANG/MOVE_SEISMIC_TOSS/MOVE_SOLAR_BEAM"
  [E]="2 MOVE_SHADOW_BALL/MOVE_FAINT_ATTACK/MOVE_BLIZZARD/MOVE_EARTHQUAKE"
  [F]="100 MOVE_GUILLOTINE"
  [G]="100 MOVE_FISSURE"
)
for c in A B C D E F G; do
  wanted "anim-$c" || continue
  read -r level moves <<< "${ANIM[$c]}"
  anim_fixture "anim-$c" "$level" "$moves"
  play "anim-$c" anim "$OUT/anim-$c.sav" 2 || continue
done
if wanted anim-A; then
  for bg in 2 3 11; do # BG_GHOST (NIGHT SHADE), BG_PSYCHIC, BG_THUNDER
    check "anim-A: move background $bg logged" logged anim-A "scene: battle: move background $bg, "
  done
  check "anim-A: PSYCHIC repeats its 30 columns' pattern" logged anim-A "background 3, BG3 margins repeat it every 224 dots"
fi
if wanted anim-D; then
  check "anim-D: HYPER FANG's rays mirrored" logged anim-D "background 4, BG3 margins mirror the screen's edges"
fi
if wanted anim-G; then
  check "anim-G: FISSURE reads its 512-dot map" logged anim-G "background 21, BG3 margins read its 512-dot map"
fi

