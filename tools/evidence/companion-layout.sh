#!/usr/bin/env bash
# Before and after of the companion page's layout work, on the owner's Galaxy S23 Ultra (Chrome at its default
# display size: 384 CSS px wide at a pixel ratio of 2.8125, with the browser's toolbar shown), portrait and landscape:
# the page of v1.1 (13d607f) and the page of this tree, side by side in the same state. docs/COMPANION.md, section 6.1.
#   s23-before-TAB-day.png, s23-after-TAB-day.png     384 x 744, the party with the first card open, the battle,
#                                                      where, trainer, bag
#   s23l-before-TAB-day.png, s23l-after-TAB-day.png   824 x 304 (a phone on its side, toolbar shown, a camera cut-out at
#                                                      the left: the tightest screen the page has to fit)
# Both pages are served by tools/companion/mock-server.py (made-up Pokemon, no game art) with ?art=off, so the repository
# holds none of the game's art; the data is the mock's fixtures (03-field-ivs-en, 05-double-trainer-en). The old page is
# taken from git, so this script keeps working after the old files are gone from the tree.
#   tools/evidence/companion-layout.sh [OUT_DIR]      (needs node 22+ and google-chrome)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="${1:-$ROOT/docs/evidence/companion}"
BEFORE_REV=13d607f
WORK="$(mktemp -d "${TMPDIR:-/tmp}/companion-layout-evidence.XXXXXX")"
mock=""
cleanup() { [[ -z "$mock" ]] || kill "$mock" 2> /dev/null || true; rm -rf "$WORK"; }
trap cleanup EXIT
mkdir -p "$OUT"
git -C "$ROOT" archive "$BEFORE_REV" web/companion | tar -x -C "$WORK"

serve() { # serve WEB_DIR FIXTURE: starts the mock game, sets port
  port=$((19300 + RANDOM % 500))
  python3 -I "$ROOT/tools/companion/mock-server.py" --port "$port" --web "$1" --fixture "$2" --max-clients 0 > /dev/null 2>&1 &
  mock=$!
  for _ in $(seq 1 50); do curl -fs "http://127.0.0.1:$port/api/health" > /dev/null 2>&1 && return 0; sleep 0.2; done
  echo "the mock game did not start" >&2
  return 1
}
halt() { kill "$mock" 2> /dev/null || true; wait "$mock" 2> /dev/null || true; mock=""; }

for pair in "before:$WORK/web/companion" "after:$ROOT/web/companion"; do
  label="${pair%%:*}" web="${pair#*:}"
  serve "$web" 03-field-ivs-en.json
  SHOTS_QUERY="art=off" node "$ROOT/tools/companion/shots.mjs" "$port" "$OUT" "$label" \
    s23:party-open:day s23:where:day s23:trainer:day s23:bag:day s23l:party-open:day s23l:trainer:day s23l:bag:day
  halt
  serve "$web" 05-double-trainer-en.json
  SHOTS_QUERY="art=off" node "$ROOT/tools/companion/shots.mjs" "$port" "$OUT" "$label" s23:battle:day s23l:battle:day
  halt
done
ls "$OUT"/s23*-{before,after}-*.png | wc -l
