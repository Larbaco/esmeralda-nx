#!/usr/bin/env bash
# The companion app's page, as a phone and a tablet show it (docs/COMPANION.md,
# "Tests and evidence"), from a host build: the game plays tests/companion/hold.replay from a
# fixture save with the real server on, held in the field (Route 102) and in a
# wild battle, and a headless Chrome takes the page's screenshots (tools/companion/shots.mjs) from the real
# server, in English and in Portuguese.
#   phone-LANG-field-{party,where,trainer,bag}-day.png    390x844, the Day theme, every tab
#   phone-LANG-battle-{battle,party}-day.png              390x844
#   tablet-LANG-...-day.png                               820x1180, the same
#   {phone,tablet}-en-field-party[-night|-sun].png        the themes: Auto (no suffix; the browser reports
#                                                         a light system), Night and Sun, 390 px and one tablet each
#   phone-en-battle-battle[-night|-sun].png, tablet-en-battle-battle-night.png
#   server-LANG-STATE.log   the game's companion: lines, addresses redacted
#   {phone,tablet}-en-stages-battle-day.png               the same battle after GROWL: stat stage chips
#   {s23,s23l}-LANG-field-{party-open,where,trainer,bag}-day.png, {s23,s23l}-LANG-battle-{battle,party}-day.png
#                                                         the Galaxy S23 Ultra's Chrome, portrait (384 x 744 at 2.8125, toolbar
#                                                         shown) and on its side (824 x 304, a 32 px cut-out): docs/COMPANION.md, "The layout check"
# The game's own pictures are the game's art; they are not in the page: the bundle has none and the
# icons, the window frame, the front pictures, the item icons and the trainer's picture come from the
# game's RAM at runtime (no-store). So the screenshots are taken with ?art=off (the page asks
# for none of them and draws placeholders and its own bevel), and the screenshots that show the game's art
# are taken only when COMPANION_PRIVATE_OUT names a folder, which must be outside the repository. The game's data (names, levels, hexagons,
# the Area strip, stat stages) is real in both. The save is a fixture with the PokeNav, contest conditions,
# a few Pokedex entries and a shiny lead (tests/companion/fixture.py), with QoL SUMMARY IVS on so the
# hexagon shows.
# The addresses in the logs are replaced by 192.0.2.7.
# Phone control and the Map tab (docs/COMPANION.md, "The page" and "The Hoenn map"): the screens that follow the console's question (the PIN box, the
# action, move, target, partner's, wait and sent menus, in English and Portuguese) and the Map tab are made against the mock game
# (tools/companion/mock-server.py --control: fixtures made by tests/companion/make_ctl_fixtures.py, a MADE-UP region), always with
# ?art=off, so no picture of the game is in them; the console's real region map is never rendered here:
#   {phone,tablet}-LANG-ctl-SCREEN-battle-day.png     SCREEN = pair, action, move, target, partner, wait, sent (not all in both sizes)
#   tall-en-ctl-pair-battle-day.png, phone-en-ctl-pair-field-battle-day.png    the box under a whole battle, and with no battle
#   phone-en-ctl-pair-header-party-day.png            the header's Play button, from another tab
#   {phone,tablet}-LANG-map-map-day.png, phone-en-map-where-day.png     the Map tab, and the Where tab with its Map link
# They need no game and no ROM: "tools/evidence/companion.sh --mock OUT_DIR" makes only these; the full run makes them last.
# OUT_DIR is where the whole matrix goes (a folder the caller names, outside the repository's evidence set).
#   [COMPANION_PRIVATE_OUT=DIR] tools/evidence/companion.sh BUILD_DIR OUT_DIR
#   tools/evidence/companion.sh --mock OUT_DIR
#   (needs google-chrome and node 22+, and for the game's screenshots ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
MOCK_ONLY=0
[[ "${1:-}" == --mock ]] && { MOCK_ONLY=1; shift; }
if ((MOCK_ONLY)); then OUT="${1:?usage: companion.sh --mock OUT_DIR}"; else BUILD="$(realpath "${1:?usage: companion.sh BUILD_DIR OUT_DIR}")"; OUT="${2:?usage: companion.sh BUILD_DIR OUT_DIR}"; fi
WORK="$(mktemp -d "${TMPDIR:-/tmp}/companion-evidence.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$OUT"

mock_shots() { # mock_shots FIXTURE PREFIX [paired] JOB...: one mock game with phone control pinned to FIXTURE, shots of it (?art=off)
  local fixture=$1 prefix=$2 paired=$3; shift 3
  local log="$WORK/mock-$prefix.log" mock port
  python3 -I "$ROOT/tools/companion/mock-server.py" --port 0 --control --fixture "$fixture" 2> "$log" &
  mock=$!
  until port="$(sed -n 's/.*listening on http:\/\/127\.0\.0\.1:\([0-9]*\)\/.*/\1/p' "$log")"; [[ -n "$port" ]]; do sleep 0.1; done
  local token=""; [[ $paired == paired ]] && token=1
  SHOTS_TOKEN="$token" SHOTS_QUERY="art=off" SHOTS_SCROLL="${SCROLL:-}" node "$ROOT/tools/companion/shots.mjs" "$port" "$OUT" "$prefix" "$@"
  kill "$mock" 2> /dev/null || true
  wait "$mock" 2> /dev/null || true
}

control_shots() {
  local SCROLL='#ctl:not([hidden]), #pair:not([hidden])' # the menu and the box are under the plates: the picture is of them
  export SCROLL
  mock_shots c4-action-en.json en-ctl-pair unpaired phone:battle:day tablet:battle:day tall:battle:day
  SCROLL='' mock_shots c4-action-en.json en-ctl-pair-header unpaired phone:party:day
  mock_shots c1-field-map-en.json en-ctl-pair-field unpaired phone:battle:day
  mock_shots c4-action-en.json en-ctl-action paired phone:battle:day tablet:battle:day
  mock_shots c5-move-en.json en-ctl-move paired phone:battle:day
  mock_shots c8-target-double-en.json en-ctl-target paired phone:battle:day tablet:battle:day
  mock_shots c9-partner-action-en.json en-ctl-partner paired phone:battle:day
  mock_shots c6-wait-en.json en-ctl-wait paired phone:battle:day
  mock_shots c7-sent-en.json en-ctl-sent paired phone:battle:day
  mock_shots c11-action-ptbr.json ptbr-ctl-action paired phone:battle:day
  mock_shots c12-move-ptbr.json ptbr-ctl-move paired phone:battle:day
  SCROLL='' mock_shots c1-field-map-en.json en-map paired phone:map:day tablet:map:day phone:where:day
  SCROLL='' mock_shots c13-field-map-ptbr.json ptbr-map paired phone:map:day
  unset SCROLL
}
if ((MOCK_ONLY)); then control_shots; ls "$OUT"/*-ctl-*.png "$OUT"/*-map-*.png | wc -l; exit 0; fi

PRIVATE="${COMPANION_PRIVATE_OUT:+$(realpath -m "$COMPANION_PRIVATE_OUT")}"
case "$PRIVATE/" in "$(realpath "$ROOT")"/*) echo "COMPANION_PRIVATE_OUT must be outside the repository: it holds the game's art" >&2; exit 2 ;; esac
[[ -z "$PRIVATE" ]] || mkdir -p "$PRIVATE"
"$ROOT/tests/companion/make-field-save.sh" "$BUILD" "$WORK"
python3 -I "$ROOT/tools/save-fixture.py" "$WORK/field.sav" "$WORK/nav.sav" flag:FLAG_SYS_POKENAV_GET
python3 -I "$ROOT/tests/companion/fixture.py" "$WORK/nav.sav" "$WORK/evidence.sav" cond:0:28/12/3/19/7/130 cond:1:4/25/31/9/12/40 cond:2:15/15/15/15/15/0 \
  cond:3:0/2/0/31/3/255 cond:5:21/8/22/5/30/80 dex:SPECIES_WURMPLE:seen dex:SPECIES_ZIGZAGOON:owned dex:SPECIES_MARILL:seen \
  dex:SPECIES_MAGIKARP:owned dex:SPECIES_RALTS:seen
# The replay holds once, for 3 x 60 s (a pause is at most 60 s; the art=off and the private pass both need the hold): in the field (its second pause), the battle (third) or the battle after GROWL (fourth).
hold_replay() { # hold_replay N FILE: the Nth pause-ms is 60000, the others 0
  awk -v n="$1" '/^pause-ms [0-9]+$/ { k++; print (k == n ? "pause-ms 60000\npause-ms 60000\npause-ms 60000" : "pause-ms 0"); next } { print }' \
    "$ROOT/tests/companion/evidence.replay" > "$2"
}

redact() { sed -E 's/[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+/192.0.2.7/g'; }

wait_for() { # wait_for FILE PATTERN SECONDS
  local end=$((SECONDS + $3))
  until grep -q "$2" "$1" 2> /dev/null; do
    ((SECONDS < end)) || { echo "timed out waiting for $2 in $1" >&2; return 1; }
    sleep 0.2
  done
}

play() { # play LANG STATE(field|battle|stages): starts the game held in STATE; sets run, port, game
  local lang=$1 state=$2 settings="$WORK/settings-$1.txt" hold=2 marker="HOLD 2"
  [[ $state == battle ]] && { hold=3; marker="HOLD 3"; }
  [[ $state == stages ]] && { hold=4; marker="HOLD 4"; }
  if [[ $lang == ptbr ]]; then printf 'language=pt-BR\nqol_summary_ivs=on\n' > "$settings"; else printf 'qol_summary_ivs=on\n' > "$settings"; fi
  hold_replay "$hold" "$WORK/hold-$state.replay"
  run="$WORK/run-$lang-$state"
  mkdir -p "$run"
  "$BUILD/esmeralda" --headless --mute --save "$WORK/evidence.sav" --settings "$settings" --replay "$WORK/hold-$state.replay" \
    --replay-out "$run" --companion-port 0 --companion-log "$run/snap.log" > "$run/stdout.log" 2> "$run/stderr.log" &
  game=$!
  wait_for "$run/stderr.log" "companion: listening" 60
  port="$(sed -n 's/.*companion: listening 0\.0\.0\.0:\([0-9]*\).*/\1/p' "$run/stderr.log" | head -1)"
  # --companion-log samples all the time: the game reaches the hold in a second or two, before this script's
  # first request could ask for a snapshot (the server samples only while someone asks).
  wait_for "$run/stdout.log" "$marker" 240
  sleep 1
}

stop() {
  kill "$game" 2> /dev/null || true
  wait "$game" 2> /dev/null || true
  grep '^companion:' "$run/stderr.log" | redact > "$OUT/server-$lang-$state.log"
}

shots() { # shots PREFIX JOB...: the set with ?art=off and, when COMPANION_PRIVATE_OUT is set, the same with the game's art
  local prefix=$1; shift
  SHOTS_QUERY="art=off" node "$ROOT/tools/companion/shots.mjs" "$port" "$OUT" "$prefix" "$@"
  [[ -z "$PRIVATE" ]] || SHOTS_QUERY="" node "$ROOT/tools/companion/shots.mjs" "$port" "$PRIVATE" "$prefix" "$@"
}

themes_en() { # themes_en TAB: the tab in Auto, Night and Sun, phone and tablet (Day is in the full sets)
  local tab=$1 t
  for t in "" ":night" ":sun"; do echo "phone:$tab$t tablet:$tab$t"; done
}

for lang in en ptbr; do
  state=field
  play "$lang" field
  jobs=()
  for size in phone tablet; do for tab in party where trainer bag; do jobs+=("$size:$tab:day"); done; done
  for size in s23 s23l; do for tab in party-open where trainer bag; do jobs+=("$size:$tab:day"); done; done
  jobs+=(tall:party:day)
  if [[ $lang == en ]]; then
    jobs+=($(themes_en party))   # Auto, Night and Sun: 390 px and one tablet shot each
  else
    jobs+=(phone:party:night phone:party:sun)
  fi
  shots "$lang-field" "${jobs[@]}"
  stop
  state=battle
  play "$lang" battle
  jobs=()
  for size in phone tablet; do for tab in battle party; do jobs+=("$size:$tab:day"); done; done
  jobs+=(s23:battle:day s23:party:day s23l:battle:day s23l:party:day)
  if [[ $lang == en ]]; then
    jobs+=(phone:battle phone:battle:night phone:battle:sun tablet:battle:night)
  else
    jobs+=(phone:battle:night)
  fi
  shots "$lang-battle" "${jobs[@]}"
  stop
  state=stages
  play "$lang" stages
  shots "$lang-stages" phone:battle:day tablet:battle:day
  stop
done
control_shots
ls "$OUT"/*.png | wc -l
