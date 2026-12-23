#!/usr/bin/env bash
# The pixel gates a PPU or frame-loop change must pass (docs/NX_GAME.md, "Performance"):
#   p1     tools/evidence/p1.sh reproduces docs/evidence/p1 byte for byte (--narrow)
#   g3     tools/evidence/g3.sh passes every check and reproduces docs/evidence/g3
#   g1     tests/route/run.sh passes, run.log equals docs/evidence/g1's and the
#          screenshots match (below)
#   check  ESMERALDA_PPU_CHECK=1 on the G2 segment (tests/g2): every frame's
#          deferred lines equal the lines drawn at their moment
# usage: tools/ppu-gates.sh [BUILD_DIR]     (needs ESMERALDA_ROM; G2_SAVE as tools/nx-g2.sh)
# The four run at once; each one's output is in $WORK/<gate>.log.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="${1:-$ROOT/build/dev}"
SAVE="${G2_SAVE:-$HOME/.cache/esmeralda-nx/saves/pokedaisy-backup-Emerald.sav}"
WORK="$(mktemp -d)"
echo "logs in $WORK"

p1() {
  "$ROOT/tools/evidence/p1.sh" "$BUILD" && git -C "$ROOT" diff --quiet -- docs/evidence/p1 \
    && [[ -z "$(git -C "$ROOT" status --porcelain -- docs/evidence/p1)" ]]
}
g3() {
  "$ROOT/tools/evidence/g3.sh" "$BUILD" && git -C "$ROOT" diff --quiet -- docs/evidence/g3 \
    && [[ -z "$(git -C "$ROOT" status --porcelain -- docs/evidence/g3)" ]]
}
# docs/evidence/g1's screenshots are the GBA's 240 columns (taken before the
# widescreen frames): each new screenshot's center 240 columns must equal
# them (docs/WIDESCREEN.md, the invariant; in a battle, all but the text
# box's outer columns, tools/check-battle-margins.py), and with G1_REF=DIR (a
# reference build's route output, DIR/run1/*.png) the whole 284-column
# picture too.
g1() {
  "$ROOT/tests/route/run.sh" "$BUILD" "$WORK/route" || return 1
  diff "$ROOT/docs/evidence/g1/run.log" "$WORK/route/run1/run.log" || return 1
  python3 -I - "$ROOT/docs/evidence/g1" "$WORK/route/run1" "${G1_REF:-}" "$ROOT/tools" <<'EOF_PY'
import importlib.util, pathlib, sys
from PIL import Image
evidence, new, ref = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), sys.argv[3]
spec = importlib.util.spec_from_file_location("battle", pathlib.Path(sys.argv[4]) / "check-battle-margins.py")
battle = importlib.util.module_from_spec(spec)
spec.loader.exec_module(battle)
bad = 0
for e in sorted(evidence.glob("*.png")):
    n = Image.open(new / e.name).convert("RGB")
    left = (n.width - 240) // 2
    gba = Image.open(e).convert("RGB").tobytes()
    in_battle = battle.shows_box(gba)
    if battle.gba_part(n.crop((left, 0, left + 240, 160)).tobytes(), in_battle) != battle.gba_part(gba, in_battle):
        print(f"{e.name}: center 240 columns differ from the evidence"); bad += 1
    if ref and list(n.getdata()) != list(Image.open(pathlib.Path(ref) / "run1" / e.name).convert("RGB").getdata()):
        print(f"{e.name}: differs from {ref}"); bad += 1
print(f"g1 screenshots: {bad} difference(s)")
sys.exit(1 if bad else 0)
EOF_PY
}
check() {
  cp "$SAVE" "$WORK/g2.sav" && chmod u+w "$WORK/g2.sav" || return 1
  # shellcheck disable=SC2046
  # --trace: a headless run draws every frame only with it (main.c).
  ESMERALDA_PPU_CHECK=1 "$BUILD/esmeralda" --headless --rtc-fixed 1798761600 --save "$WORK/g2.sav" \
    --frames 9000 $(cat "$ROOT/tests/g2/presses.txt") --trace "$WORK/check-trace.txt" 2>&1 | tee "$WORK/check.out" || return 1
  grep -q "ESMERALDA_PPU_CHECK: 0 frame(s)" "$WORK/check.out"
}

for gate in p1 g3 g1 check; do
  ( $gate > "$WORK/$gate.log" 2>&1; echo $? > "$WORK/$gate.status" ) &
done
wait
fail=0
for gate in p1 g3 g1 check; do
  if [[ "$(cat "$WORK/$gate.status")" == 0 ]]; then echo "$gate: PASS"; else echo "$gate: FAIL ($WORK/$gate.log)"; fail=1; fi
done
exit $fail
