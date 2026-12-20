#!/usr/bin/env bash
# Interleaved A/B of NROs on the G2 segment in Ryujinx (tools/nx-g2.sh):
# rounds of A, B, ... so host drift and warm-up favour no side, one line per
# run appended to OUT/runs.txt, then the medians of the clean runs: a host
# under 5 s at >= 95% busy, and no frame over 100 ms (a Ryujinx pause).
#
# usage: tools/nx-g2-ab.sh [--docked] [--rounds N] [--out DIR] [--args OPTS] NAME=NRO[|OPTS] [NAME=NRO[|OPTS]...]
#   NRO|OPTS  more options for that variant's runs only (after --args's)
#   AB_LOCK   a lock file each run holds (flock), e.g. /tmp/esmeralda-ryujinx.lock
#   AB_CLIENT, AB_CLIENT_FOR  a command started in the background for the runs of the variants
#             named in AB_CLIENT_FOR (space separated) and stopped after each (the companion
#             app's load, tools/companion/load-client.py)
#   AB_CLIENT_<name>  the same for one variant alone, with its own command (a variant's name
#             may use letters and digits only here): the phone of v2's variants pairs and sends
#             commands, the others only read (tools/nx-v2-ab.sh)
#   --rounds  default 2
#   --args    more options for every run (tools/nx-g2.sh --args), e.g. --uncapped:
#             then fps is the segment's frames over its time (throughput)
#   --out     default ~/.cache/esmeralda-nx/ryu-evidence/ab
#   RYU_ROOT, G2_SAVE as for tools/nx-g2.sh
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mode=handheld
docked=()
rounds=2
extra=""
out="$HOME/.cache/esmeralda-nx/ryu-evidence/ab"
while [[ $# -gt 0 && "$1" == --* ]]; do
  case "$1" in
    --docked) mode=docked; docked=(--docked); shift ;;
    --rounds) rounds="$2"; shift 2 ;;
    --out) out="$2"; shift 2 ;;
    --args) extra="$2"; shift 2 ;;
    *) echo "unknown option $1" >&2; exit 2 ;;
  esac
done
[[ $# -ge 1 ]] || { sed -n '2,13p' "$0" >&2; exit 2; }
mkdir -p "$out"
runs="$out/runs.txt"

line() { # name dir
  local g="$2/g2.txt" seg="$2/segment.csv"
  python3 - "$1" "$g" "$seg" <<'EOF'
import csv, re, statistics as st, sys
name, g2, seg = sys.argv[1:]
text = open(g2).read()
def grab(pat, default="?"):
    m = re.search(pat, text)
    return m.group(1) if m else default
rows = list(csv.DictReader(open(seg)))
if not rows:
    print(f"{name:<22} no segment frames (the run ended early: crash, hang or time limit) | 0 pauses | FAIL")
    sys.exit(0)
work = [float(r["work_ms"]) for r in rows]
stages = ""
if rows and "mix_ms" in rows[0]:
    stages = " | " + " ".join(f"{c[:-3]} {st.mean(float(r[c]) for r in rows):.3f}"
                             for c in ["game_ms", "lines_ms", "ppu_ms", "vblank_ms", "m4a_ms", "mix_ms", "draw_ms",
                                       "workers_ms", "render_ms"] if c in rows[0])
else:
    stages = f" | draw {st.mean(float(r['draw_ms']) for r in rows):.3f}"
comp = ""
if rows and "companion_ms" in rows[0]:
    sampled = sorted(float(r["companion_ms"]) for r in rows if float(r["companion_ms"]) > 0)
    if sampled:
        comp = (f" | companion_ms n {len(sampled)} p50 {sampled[len(sampled) // 2]:.3f}"
                f" p99 {sampled[int(0.99 * (len(sampled) - 1))]:.3f} max {sampled[-1]:.3f}")
hot = float(grab(r"busy, ([0-9.]+) s at >=95%", "999"))
mem = grab(r"memory pressure full avg10 max ([0-9.]+)%", "?")
# A Ryujinx pause stops every guest thread for 100 ms or more (seen with
# the host swapping); frames over 100 ms count them.
pauses = sum(float(r["dt_ms"]) > 100 for r in rows)
trace = grab(r"trace: (\S+)")
verdict = "PASS" if re.search(r"^PASS$", text, re.M) else "FAIL"
dts = sorted(float(r["dt_ms"]) for r in rows)
fps = len(dts) * 1000 / sum(dts)
if rows and rows[0]["ff_mult"] == "0":
    verdict = "uncapped"
# CPU a frame on every thread: the game thread's work, the line workers', and
# the render thread's (render_ms is logged once per drawn frame, so its mean
# over all frames is its share of each).
cpu = st.mean(work) + sum(st.mean(float(r[c]) for r in rows) for c in ("workers_ms", "render_ms") if c in rows[0])
cpu_text = f" | cpu/frame {cpu:.3f}" if rows and "workers_ms" in rows[0] else ""
p99 = grab(r"dt ms .*p99 ([0-9.]+)") if verdict != "uncapped" else f"{dts[int(0.99 * (len(dts) - 1))]:.3f}"
print(f"{name:<22} trace: {trace} | {fps:.3f} fps | p99 {p99}"
      f" | work mean {st.mean(work):.3f} p50 {st.median(work):.3f}{stages}{cpu_text}{comp}"
      f" | host {grab(r'host cpu: mean ([0-9]+%) busy')} busy, {hot:.1f} s at >=95%, mem pressure {mem}%,"
      f" {pauses} pauses"
      f" | {verdict}")
EOF
}

for ((r = 1; r <= rounds; r++)); do
  for spec in "$@"; do
    name=${spec%%=*}
    nro=${spec#*=}
    vargs=""
    if [[ "$nro" == *"|"* ]]; then vargs="${nro#*|}"; nro="${nro%%|*}"; fi
    label="$name-$mode-$r"
    dir="$out/$label"
    client=""
    own="AB_CLIENT_${name//[^A-Za-z0-9]/_}"
    if [[ -n "${!own:-}" ]]; then
      mkdir -p "$dir"
      ${!own} > "$dir/client.out" 2>&1 &
      client=$!
    elif [[ -n "${AB_CLIENT:-}" && " ${AB_CLIENT_FOR:-} " == *" $name "* ]]; then
      mkdir -p "$dir"
      $AB_CLIENT > "$dir/client.out" 2>&1 &
      client=$!
    fi
    # AB_LOCK (a lock file): each run holds it, so another agent's Ryujinx waits between runs.
    ${AB_LOCK:+flock "$AB_LOCK"} "$ROOT/tools/nx-g2.sh" "${docked[@]}" --nro "$nro" --out "$dir" --args "$extra $vargs" "$label" > /dev/null 2>&1
    if [[ -n "$client" ]]; then kill "$client" 2> /dev/null; wait "$client" 2> /dev/null; fi
    line "$label" "$dir" | tee -a "$runs"
  done
done

# Medians over the clean runs, per NRO.
python3 - "$runs" "$mode" "$@" <<'EOF'
import re, statistics as st, sys
runs, mode, specs = sys.argv[1], sys.argv[2], sys.argv[3:]
lines = open(runs).read().splitlines()
for spec in specs:
    name = spec.split("=", 1)[0]
    mine = [l for l in lines if re.match(rf"{re.escape(name)}-{mode}-\d+ ", l)]
    clean = [l for l in mine if float(re.search(r"([0-9.]+) s at >=95%", l).group(1)) < 5
             and re.search(r" 0 pauses", l)]
    if not clean:
        print(f"{name} {mode}: no clean run of {len(mine)}")
        continue
    mean = st.median(float(re.search(r"work mean ([0-9.]+)", l).group(1)) for l in clean)
    p50 = st.median(float(re.search(r"p50 ([0-9.]+)", l).group(1)) for l in clean)
    fps = st.median(float(re.search(r"\| ([0-9.]+) fps", l).group(1)) for l in clean)
    cpu = [float(m.group(1)) for l in clean for m in [re.search(r"cpu/frame ([0-9.]+)", l)] if m]
    print(f"{name} {mode}: {len(clean)} clean of {len(mine)} runs, median work mean {mean:.3f} ms, p50 {p50:.3f} ms,"
          f" {fps:.1f} fps" + (f", cpu/frame {st.median(cpu):.3f} ms" if cpu else ""))
EOF
