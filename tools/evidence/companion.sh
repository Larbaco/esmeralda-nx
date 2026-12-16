#!/usr/bin/env bash
# The companion app's page, as a phone and a tablet show it (docs/COMPANION.md,
# section 6), from a host build: the game plays tests/companion/hold.replay from a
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
# The game's own pictures are the game's art; they are not in the page: the
# bundle has none and the icons come from the game's RAM at runtime (no-store).
# The addresses in the logs are replaced by 192.0.2.7.
#   tools/evidence/companion.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM, google-chrome and node 22+)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="${2:-$ROOT/docs/evidence/companion}"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/companion-evidence.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$OUT"

"$ROOT/tests/companion/make-field-save.sh" "$BUILD" "$WORK"
# The replay holds once for 60 s, in the field (its second pause) or in the battle (its third).
hold_replay() { # hold_replay N FILE: the Nth pause-ms is 60000, the others 0
  awk -v n="$1" '/^pause-ms [0-9]+$/ { k++; print (k == n ? "pause-ms 60000" : "pause-ms 0"); next } { print }' \
    "$ROOT/tests/companion/hold.replay" > "$2"
}

redact() { sed -E 's/[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+/192.0.2.7/g'; }

wait_for() { # wait_for FILE PATTERN SECONDS
  local end=$((SECONDS + $3))
  until grep -q "$2" "$1" 2> /dev/null; do
    ((SECONDS < end)) || { echo "timed out waiting for $2 in $1" >&2; return 1; }
    sleep 0.2
  done
}

play() { # play LANG STATE(field|battle): starts the game held in STATE; sets run, port, game
  local lang=$1 state=$2 settings="$WORK/settings-$1.txt" hold=2 marker="HOLD 2"
  [[ $state == battle ]] && { hold=3; marker="HOLD 3"; }
  if [[ $lang == ptbr ]]; then echo "language=pt-BR" > "$settings"; else : > "$settings"; fi
  hold_replay "$hold" "$WORK/hold-$state.replay"
  run="$WORK/run-$lang-$state"
  mkdir -p "$run"
  "$BUILD/esmeralda" --headless --mute --save "$WORK/field.sav" --settings "$settings" --replay "$WORK/hold-$state.replay" \
    --replay-out "$run" --companion-port 0 --companion-log "$run/snap.log" > "$run/stdout.log" 2> "$run/stderr.log" &
  game=$!
  wait_for "$run/stderr.log" "companion: listening" 60
  port="$(sed -n 's/.*companion: listening 0\.0\.0\.0:\([0-9]*\).*/\1/p' "$run/stderr.log" | head -1)"
  # --companion-log samples all the time: the game reaches the hold in a second or two, before this script's
  # first request could ask for a snapshot (the server samples only while someone asks).
  wait_for "$run/stdout.log" "$marker" 150
  sleep 1
}

stop() {
  kill "$game" 2> /dev/null || true
  wait "$game" 2> /dev/null || true
  grep '^companion:' "$run/stderr.log" | redact > "$OUT/server-$lang-$state.log"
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
  if [[ $lang == en ]]; then
    jobs+=($(themes_en party))   # Auto, Night and Sun: 390 px and one tablet shot each
  else
    jobs+=(phone:party:night phone:party:sun)
  fi
  node "$ROOT/tools/companion/shots.mjs" "$port" "$OUT" "$lang-field" "${jobs[@]}"
  stop
  state=battle
  play "$lang" battle
  jobs=()
  for size in phone tablet; do for tab in battle party; do jobs+=("$size:$tab:day"); done; done
  if [[ $lang == en ]]; then
    jobs+=(phone:battle phone:battle:night phone:battle:sun tablet:battle:night)
  else
    jobs+=(phone:battle:night)
  fi
  node "$ROOT/tools/companion/shots.mjs" "$port" "$OUT" "$lang-battle" "${jobs[@]}"
  stop
done
ls "$OUT"/*.png | wc -l
