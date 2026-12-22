#!/usr/bin/env bash
# The companion app (docs/COMPANION.md), a group of tools/perf-gates.sh:
#   net     tests/companion/net.sh: the server thread alone, against a fake game
#           thread (routes, refusals, freshness, event streams, slow and silent
#           clients, address changes and rebuilds, fuzzing, ASan and UBSan)
#   state   tests/companion/state.sh: the snapshot builder on the host build,
#           replays with --companion-log, schema and rules, the hidden-information
#           and read-only checks, the icons
#   e2e     tests/companion/e2e.py: the real server and the real snapshots over
#           sockets while the game plays tests/companion/hold.replay: /api/state
#           against the logged snapshot, the event stream, the bundle, refusals,
#           silent clients, the server OFF (no socket, no thread, the same
#           pictures, run log and trace), the setting starting it at boot
#   page    the page's own fixtures (tests/companion/fixtures) pass the schema
# v2 added: net also tests phone control's routes against a fake game thread (the PIN, the tokens, the lockouts, every
# refusal of a POST, the body parser fuzzed); state the Hoenn map (the marks and the cell against pret, GET /api/region against
# gbagfx) and the control's part of the snapshot; ctl.sh a battle won from HTTP commands, single and double, with the proof
# that the game cannot tell them from buttons; ctl-state.sh the executor's view of the controller against pret's own variables.
#   layout  tests/companion/layout.sh: the page at 28 screen shapes (the Galaxy S23 Ultra, other phones, a foldable,
#           tablets, a desktop), every tab, field and battle, English and Portuguese, in headless Chrome; and the same check
#           on the page of v1.1, which it must fail (docs/COMPANION.md, "The layout check")
# v1.1 added to these: state checks the window frame, the contest conditions, the Area strip, the stat stages
# (stages.replay and a gdb run), the pictures against pret's gbagfx (art.py), the LZ77 decoder and the QR code
# (lz_test.c, qr_test.c, qr_overlay_test.c); net checks the picture routes and the socket budget (the server
# never has more sockets open than the console's driver has buffers for, docs/COMPANION.md, "Sockets"); e2e serves every
# picture and loads the page in a real Chrome (browser_lib.py). tests/companion/browser-nx.py is the same browser
# against the NRO in Ryujinx (run-nx.sh).
# usage: tests/companion/run.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM)
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="$(realpath -m "${2:-$ROOT/build/companion}")"
HERE="$ROOT/tests/companion"
rm -rf "$OUT"
mkdir -p "$OUT"
failed=0

# net and state are independent: run them side by side.
"$HERE/net.sh" "$OUT/net" > "$OUT/net.log" 2>&1 &
net_pid=$!
"$HERE/state.sh" "$BUILD" "$OUT/state" > "$OUT/state.log" 2>&1
state_status=$?
wait "$net_pid"
net_status=$?
for g in net state; do
  st=${g}_status
  cat "$OUT/$g.log"
  if [[ ${!st} -ne 0 ]]; then echo "FAIL $g (exit ${!st})"; failed=1; else echo "PASS $g"; fi
done

if [[ -f "$OUT/state/field.sav" ]]; then
  python3 -I "$HERE/e2e.py" "$BUILD" "$OUT/state/field.sav" "$OUT/e2e" || failed=1
else
  echo "FAIL e2e: state.sh did not leave the fixture save"
  failed=1
fi

# Phone control (v2): the battle played from HTTP, and the executor under gdb. Each runs the game headless a few times.
"$HERE/ctl.sh" "$BUILD" "$OUT/ctl" > "$OUT/ctl.log" 2>&1
ctl_status=$?
cat "$OUT/ctl.log"
if [[ $ctl_status -ne 0 ]]; then echo "FAIL ctl (exit $ctl_status)"; failed=1; else echo "PASS ctl"; fi
"$HERE/ctl-state.sh" "$BUILD" "$OUT/ctl-state" > "$OUT/ctl-state.log" 2>&1
ctl_state_status=$?
cat "$OUT/ctl-state.log"
if [[ $ctl_state_status -ne 0 ]]; then echo "FAIL ctl-state (exit $ctl_state_status)"; failed=1; else echo "PASS ctl-state"; fi

# The page's fixtures: English and Portuguese, with the QoL gates their names say.
for f in "$HERE"/fixtures/*.json; do
  name="$(basename "$f")"
  lang=en; [[ $name == *-ptbr.json ]] && lang=pt-BR
  extra=()
  [[ $name == *-ivs-* ]] && extra+=(--ivs on)
  [[ $name == *double-trainer* ]] && extra+=(--effect on)
  if python3 -I "$ROOT/tools/companion/check-schema.py" --lang "$lang" "${extra[@]}" "$f" > "$OUT/page-$name.out" 2>&1; then
    echo "PASS page: $name passes the schema"
  else
    echo "FAIL page: $name"; cat "$OUT/page-$name.out"; failed=1
  fi
done
# v2: the snapshots with phone control's part and the map (tests/companion/make_ctl_fixtures.py), the question each touch menu answers.
for f in "$HERE"/fixtures/control/*.json; do
  name="$(basename "$f")"
  lang=en; [[ $name == *-ptbr.json ]] && lang=pt-BR
  extra=()
  [[ $name == *-move-* || $name == *-target-* ]] && extra+=(--effect on)
  if python3 -I "$ROOT/tools/companion/check-schema.py" --lang "$lang" --control on "${extra[@]}" "$f" > "$OUT/page-control-$name.out" 2>&1; then
    echo "PASS page: control/$name passes the schema with phone control on"
  else
    echo "FAIL page: control/$name"; cat "$OUT/page-control-$name.out"; failed=1
  fi
done
if python3 -I "$HERE/make_ctl_fixtures.py" > "$OUT/make-ctl-fixtures.out" 2>&1 && git -C "$ROOT" diff --quiet -- tests/companion/fixtures/control; then
  echo "PASS page: tests/companion/make_ctl_fixtures.py writes the committed control fixtures"
else
  echo "FAIL page: the control fixtures differ from what make_ctl_fixtures.py writes"; failed=1
fi

# The page's layout at every screen shape, and the check's own negative control (tests/companion/layout.sh).
"$HERE/layout.sh" "$OUT/layout" || failed=1
# The page's behaviour in headless Chrome (tools/companion/page-test.mjs: the event stream, the themes, the PIN box, the touch menus, the
# Map tab), the map module with real touch, wheel and key events (map-test.mjs) and the colour pairs (contrast.py). `awake` needs an
# address of this machine on a plain http origin (Wake Lock): it is skipped, loudly, without one.
if command -v node > /dev/null && command -v "${CHROME:-google-chrome}" > /dev/null; then
  scenarios=$(sed -n 's#^//   SCENARIO = ##p' "$ROOT/tools/companion/page-test.mjs" | head -1)
  lan=${LAN_IP:-$(hostname -I 2> /dev/null | tr ' ' '\n' | grep -E '^(10|192\.168)\.' | head -1)}
  [[ -z "$lan" ]] && { echo "SKIP page-test awake: no LAN_IP"; scenarios=${scenarios/awake/}; }
  if LAN_IP="$lan" node "$ROOT/tools/companion/page-test.mjs" $scenarios > "$OUT/page-test.log" 2>&1; then
    echo "PASS page-test: $(grep -c '^PASS' "$OUT/page-test.log") checks"
  else
    grep -v '^PASS' "$OUT/page-test.log" | head -40; echo "FAIL page-test"; failed=1
  fi
  if node "$ROOT/tools/companion/map-test.mjs" > "$OUT/map-test.log" 2>&1; then
    echo "PASS map-test: $(grep -c '^PASS' "$OUT/map-test.log") checks"
  else
    grep -v '^PASS' "$OUT/map-test.log" | head -40; echo "FAIL map-test"; failed=1
  fi
else
  echo "SKIP page-test and map-test: need node 22+ and google-chrome"
fi
if python3 -I "$ROOT/tools/companion/contrast.py" > "$OUT/contrast.log" 2>&1; then
  echo "PASS contrast: every colour pair of the page passes"
else
  cat "$OUT/contrast.log"; echo "FAIL contrast"; failed=1
fi
exit $failed
