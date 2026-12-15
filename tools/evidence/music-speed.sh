#!/usr/bin/env bash
# The sound's tempo at every speed (patch 0180, docs/NEXT.md "Music at every
# speed"), from a host build:
#   speeds   the title screen and main menu, from a clean start: 1x, and the
#            same keys with 2x, 4x or 8x from frame 700 on. Each fast run's
#            sound must be the 1x run's, sample for sample (tempo and pitch
#            kept), and as long as its engine frames (one in N).
#   route    tests/route/first-gym.replay at 8x (ZR seven times before the
#            title) must pass: every wait on a cry, a fanfare, a sound effect
#            or a music fade on the way resolves. gdb times each fanfare
#            (PlayFanfareByFanfareNum to the frame Task_Fanfare resumes the
#            music) in game frames and engine frames, at 8x and at 1x: each
#            lasts its length in engine frames, give or take the one frame
#            the 1x run shows too, so it is heard whole at every speed.
#   before   with BEFORE_BUILD (a build without patch 0180): the 1x title run
#            and the 1x route's sound byte for byte equal to that build's.
# The WAV files stay in a temporary folder (they are the game's sound); the
# text results go to docs/evidence/music-speed/.
#   tools/evidence/music-speed.sh BUILD_DIR [BEFORE_BUILD]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
BEFORE="${2:+$(realpath "$2")}"
OUT="$ROOT/docs/evidence/music-speed"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/music-speed.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$OUT"
SUMMARY="$OUT/summary.txt"
: > "$SUMMARY"
say() { echo "$*" | tee -a "$SUMMARY"; }
failed=0
fail() { say "FAIL $*"; failed=1; }

title() { # title BIN NAME SPEED: 700 frames at 1x, then 1600 at SPEED (1x: 1800, the reference)
  local presses=() i frames=$((700 + 1600 * $3))
  for ((i = 1; i < $3; i++)); do presses+=(--press "ZR@$((696 + i * 4)):2"); done
  (($3 > 1)) || frames=2500
  (cd "$WORK" && "$1" --headless --frames "$frames" --save "$2.sav" --press START@600 \
    "${presses[@]}" --audio-dump "$2.wav" 2> "$2.log")
}

say "build: $(git -C "$ROOT" rev-parse --short=10 HEAD)"
say "== speeds"
title "$BUILD/esmeralda" title-1x 1
for n in 2 4 8; do
  title "$BUILD/esmeralda" "title-${n}x" "$n"
  grep '^audio: tempo locked' "$WORK/title-${n}x.log" | tail -1 | tee -a "$SUMMARY"
  python3 -I - "$WORK/title-1x.wav" "$WORK/title-${n}x.wav" "$n" <<'EOF_PY' | tee -a "$SUMMARY" || fail "speed ${n}x"
import sys, wave
def read(path):
    with wave.open(path) as f:
        return f.getframerate(), f.readframes(f.getnframes())
rate, normal = read(sys.argv[1])
_, fast = read(sys.argv[2])
n = int(sys.argv[3])
game_frames = 700 + 1600 * n
samples = len(fast) // 4
print(f"{n}x: {game_frames} game frames, {samples} samples = {samples / rate:.3f} s of sound, "
      f"{samples * 16777216 / 280896 / rate:.2f} engine frames; the 1x run's first {samples} samples: "
      f"{'identical' if fast == normal[:len(fast)] else 'DIFFERENT'}")
sys.exit(0 if fast == normal[:len(fast)] and any(fast[-rate * 4:]) else 1)
EOF_PY
done

say "== route at 8x"
sed 's/^label start$/label start\npress ZR 7/' "$ROOT/tests/route/first-gym.replay" > "$WORK/first-gym-8x.replay"
cat > "$WORK/fanfares.gdb" <<'EOF_GDB'
set pagination off
set confirm off
break PlayFanfareByFanfareNum
commands
silent
printf "fanfare %d (%d engine frames long) starts: game frame %u, engine frame %u\n", fanfareNum, sFanfares[fanfareNum].duration, 'frame.c'::frame.frames, 'frame.c'::frame.audio_frames_queued
continue
end
break Task_Fanfare if 'sound.c'::sFanfareCounter == 0
commands
silent
printf "fanfare ends: game frame %u, engine frame %u\n", 'frame.c'::frame.frames, 'frame.c'::frame.audio_frames_queued
continue
end
run
EOF_GDB
fanfares() { # fanfares BIN REPLAY NAME
  gdb -q -batch -x "$WORK/fanfares.gdb" --args "$1" --headless --replay "$2" --replay-out "$WORK/$3" \
    --audio-dump "$WORK/$3.wav" > "$WORK/$3.gdb" 2>&1 < /dev/null || true
  grep -E '^fanfare' "$WORK/$3.gdb" > "$OUT/$3-fanfares.txt"
  cp "$WORK/$3/run.log" "$OUT/$3-run.log"
  tail -1 "$WORK/$3/run.log" | tee -a "$SUMMARY"
  python3 -I - "$OUT/$3-fanfares.txt" "$WORK/$3.wav" <<'EOF_PY' | tee -a "$SUMMARY" || fail "$3: a fanfare ended early or late"
import re, sys, wave
from collections import Counter
starts, played, last = 0, Counter(), None
for line in open(sys.argv[1]):
    if "starts" in line:
        starts += 1
        last = tuple(map(int, re.findall(r"fanfare (\d+) \((\d+) engine.*game frame (\d+), engine frame (\d+)", line)[0]))
    else:
        g1, e1 = map(int, re.findall(r"game frame (\d+), engine frame (\d+)", line)[0])
        number, length, g0, e0 = last
        played[(number, length, e1 - e0, round((g1 - g0) / max(e1 - e0, 1)))] += 1
with wave.open(sys.argv[2]) as f:
    seconds = f.getnframes() / f.getframerate()
ends = sum(played.values())
print(f"{starts} fanfares started, {ends} ended; sound recorded: {seconds:.1f} s")
for (number, length, engine, ratio), count in sorted(played.items()):
    print(f"  fanfare {number}, {length} frames long: {count} x ended after {engine} engine frames, "
          f"{ratio} game frames per engine frame")
sys.exit(0 if starts == ends and all(abs(e - n) <= 1 for _, n, e, _ in played) else 1)
EOF_PY
}
fanfares "$BUILD/esmeralda" "$WORK/first-gym-8x.replay" route-8x
grep -q 'PASS$' "$OUT/route-8x-run.log" || fail "route at 8x"
fanfares "$BUILD/esmeralda" "$ROOT/tests/route/first-gym.replay" route-1x
diff -q "$ROOT/docs/evidence/g1/run.log" "$OUT/route-1x-run.log" > /dev/null || fail "route at 1x differs from docs/evidence/g1"
rm -f "$OUT/route-1x-run.log"

if [[ -n "$BEFORE" ]]; then
  say "== before: ${BEFORE#"$ROOT"/}"
  title "$BEFORE/esmeralda" before-title-1x 1
  (cd "$WORK" && "$BEFORE/esmeralda" --headless --replay "$ROOT/tests/route/first-gym.replay" \
    --replay-out before-route --audio-dump before-route-1x.wav > before-route.log 2>&1)
  for pair in "title-1x before-title-1x" "route-1x before-route-1x"; do
    set -- $pair
    a="$(sha256sum < "$WORK/$1.wav" | cut -c1-64)"
    b="$(sha256sum < "$WORK/$2.wav" | cut -c1-64)"
    say "$1.wav $(stat -c %s "$WORK/$1.wav") bytes sha256 $a; before: $b"
    [[ "$a" == "$b" ]] || fail "$1 differs from the build before"
  done
fi
if ((failed)); then say "== music-speed: FAILED"; exit 1; fi
say "== music-speed: all passed"
