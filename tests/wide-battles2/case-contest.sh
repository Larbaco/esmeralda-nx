# Sourced by run.sh. Pokemon Contests: contest.replay plays one from the
# Lilycove lobby's receptionist (Normal rank, the Cool contest, an ALAKAZAM
# that knows four moves with an animation of their own) through the hall's
# introduction, the five rounds of appeals (the move selection, the move
# animations in contest mode, the judge, the hearts, the applause), "all out
# of appeal time" and the results screen, to the winner's banner;
# contest-painting.replay looks at the lobby's six Hall of Fame paintings
# (the Contest Painting screen). None of it is a battle: a contest screen is
# the GBA's 240 columns between black bars.
#
# Beyond play()'s margin checks (the frames after each contest callback
# starts), each run's whole span (contest.replay from the hall's first
# frame) is shot every CONTEST_STEP frames, wide and narrow, and checked by
# tools/check-battle-margins.py (the center is the GBA's frame; a pillarboxed
# frame's bars are black; no undrawn cell). Its pillarbox check only covers
# the frames the port gave the GBA's width, so the frames of the contest's
# own screens are also checked for black bars whatever width the port gave
# them (a wide frame's margins show OBJs: what slides in from off screen is
# seen beside the screen).
#
# Faults these checks found, now fixed: the results screen and the Contest
# Painting screen were wide frames (the field's wide view still shown when
# they start: patch 0095), their sliding boxes, confetti and BGs showing in
# the bars; and leaving the results screen crashed (patch 0069).
# contest.replay goes on to the ribbon and back to the lobby.
CONTEST_STEP=8
CONTEST_SCREENS='^(CB2_StartContest|CB2_ContestMain|CB2_StartShowContestResults|CB2_ShowContestResults)$'
CONTEST_PAINTING_SCREENS='^(CB2_ContestPainting|CB2_HoldContestPainting|CB2_QuitContestPainting)$'

# contest_frames TRACE STEP FIRST LAST: the frames FIRST to LAST every STEP,
# and those within 3 of a change of width.
contest_frames() {
  python3 -I - "$@" <<'EOF_PY'
import sys
trace, step, first, last = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
want, wide = set(range(first, last + 1, step)), None
for line in open(trace):
    if line.startswith("#"):
        continue
    parts = line.split()
    frame, is_wide = int(parts[0]), parts[-1]
    if wide is not None and is_wide != wide and first <= frame <= last:
        want.update(range(frame - 3, frame + 4))
    wide = is_wide
print("\n".join(str(f) for f in sorted(f for f in want if f > 0)))
EOF_PY
}

# contest_shots NAME STEP FIRST SAVE: the run's frames from FIRST on, wide and
# narrow, in OUT/NAME/{wide,narrow}-dense.
contest_shots() {
  local name=$1 step=$2 first=$3 save=$4 dir="$OUT/$1" last kind f opt
  last=$(awk '$2 == "PASS" { frame = $1 } END { print frame }' "$dir/trace/run.log")
  mapfile -t want < <(contest_frames "$dir/trace.txt" "$step" "$first" "$last")
  for kind in wide narrow; do
    local shots=()
    opt=--wide-debug
    [[ $kind == narrow ]] && opt=--narrow
    mkdir -p "$dir/$kind-dense"
    for f in "${want[@]}"; do shots+=(--shot "$f:$dir/$kind-dense/$(printf 'f%06d' "$f").png"); done
    "$BUILD/esmeralda" --headless --save "$save" --settings "$dir/settings.txt" \
      --replay "$HERE/$name.replay" --replay-out "$dir/d-$kind" "$opt" "${shots[@]}" \
      > "$dir/dense-$kind.out" 2>&1 &
  done
  wait
  DENSE_FRAMES=${#want[@]}
}

# contest_bars DIR TRACE REGEX: every wide frame whose callback matches
# REGEX has black bars (the 22 columns on each side).
contest_bars() {
  python3 -I - "$@" <<'EOF_PY'
import bisect, os, re, sys
from PIL import Image
wide_dir, trace, regex = sys.argv[1], sys.argv[2], re.compile(sys.argv[3])
frames, callbacks = [], []
for line in open(trace):
    if not line.startswith("#"):
        parts = line.split()
        frames.append(int(parts[0]))
        callbacks.append(parts[1])
checked, failing = 0, []
for name in sorted(os.listdir(wide_dir)):
    frame = int(name[1:-4])
    i = bisect.bisect_right(frames, frame) - 1
    if i < 0 or not regex.search(callbacks[i]):
        continue
    image = Image.open(os.path.join(wide_dir, name)).convert("RGB")
    margin = (image.width - 240) // 2
    checked += 1
    bars = image.crop((0, 0, margin, 160)).tobytes() + image.crop((image.width - margin, 0, image.width, 160)).tobytes()
    if bars.strip(b"\0"):
        failing.append(frame)
print(f"bars       {checked - len(failing)}/{checked} pass" + (f"; failing: {failing[:10]}" if failing else ""))
sys.exit(1 if failing else 0)
EOF_PY
}

if wanted contest; then
  fixture contest party:1 "mon:0:SPECIES_ALAKAZAM:30:MOVE_PSYCHIC/MOVE_SURF/MOVE_HYPER_BEAM/MOVE_THUNDER" \
    flag:FLAG_RECEIVED_POKEBLOCK_CASE warp:MAP_LILYCOVE_CITY_CONTEST_LOBBY:14:3
  if play contest contest "$OUT/contest.sav" "$CONTEST_STEP" "$CONTEST_SCREENS"; then
    # From the hall's first frame (the lobby's warp into it).
    contest_hall=$(awk '/ map MAP_CONTEST_HALL_COOL/ { print $1; exit }' "$OUT/contest/trace/run.log")
    contest_shots contest "$CONTEST_STEP" "$contest_hall" "$OUT/contest.sav"
    check "contest screens: margins ($DENSE_FRAMES frames from the hall)" \
      python3 -I "$ROOT/tools/check-battle-margins.py" --wide "$OUT/contest/wide-dense" \
      --narrow "$OUT/contest/narrow-dense" --trace "$OUT/contest/trace.txt"
    check "contest screens: black bars in every frame of the contest's own screens" \
      contest_bars "$OUT/contest/wide-dense" "$OUT/contest/trace.txt" "$CONTEST_SCREENS"
    check "contest: the five rounds of appeals ran" \
      test "$(grep -c 'screenshot round[1-5]-result' "$OUT/contest/trace/run.log")" -eq 5
    check "contest: the results screen's winner banner" grep -q "# results screen done" "$OUT/contest/trace/run.log"
    check "contest: left the results screen, back in the lobby" grep -q "# back in the lobby" "$OUT/contest/trace/run.log"
  fi
  # The Contest Painting screen, the lobby's six Hall of Fame paintings.
  if play contest-painting contest-painting "$OUT/contest.sav" "$CONTEST_STEP" "$CONTEST_PAINTING_SCREENS"; then
    contest_shots contest-painting 4 1 "$OUT/contest.sav"
    check "contest-painting screens: margins ($DENSE_FRAMES frames from the start)" \
      python3 -I "$ROOT/tools/check-battle-margins.py" --wide "$OUT/contest-painting/wide-dense" \
      --narrow "$OUT/contest-painting/narrow-dense" --trace "$OUT/contest-painting/trace.txt"
    check "contest painting: black bars in every frame of the painting screens" \
      contest_bars "$OUT/contest-painting/wide-dense" "$OUT/contest-painting/trace.txt" "$CONTEST_PAINTING_SCREENS"
  fi
fi
