#!/usr/bin/env python3
"""Frame-time statistics from the host's per-frame log (frames.csv).

usage: tools/frame-stats.py [--warmup N] [--min-fps F] [--max-p99 MS] frames.csv

The CSV comes from nx_host_present (platform/switch/nx_host.c): one row per
game frame with frame, dt_ms (boundary to boundary), work_ms (boundary to the
start of the pacing sleep), ff, ff_mult, drawn, draw_ms (the game thread's
part of drawing, included in work_ms: upload + render + present in older
logs, the hand-over to the render thread since it has one), audio columns,
keys, late_ms (the boundary minus its pacing deadline; absent in older
logs), the game's stage times (game_ms, lines_ms, ppu_ms, vblank_ms, m4a_ms,
mix_ms; absent in older logs: platform/frame.h), workers_ms (the line
workers' CPU time, on their own threads; absent in older logs) and
render_ms, the render
thread's upload + render + present of the last picture it finished (absent
in older logs; not part of work_ms). work_ms minus the stages and draw_ms
is "other": the host hook, the frame log and the pad.

Rows split by pacing: 1x rows (ff=0, ff_mult=1) give the G2 numbers, ff=1 rows
the G5 fast-forward rate. The first --warmup rows (default 120, 2 s) are left
out: Ryujinx compiles shaders on the first frames. fps is frames / sum(dt), not
a mean of per-frame rates. --min-fps / --max-p99 make the exit code a verdict
on the 1x rows (G2: --min-fps 59.5 --max-p99 17.5).
"""
import argparse
import csv
import sys

FRAME_MS = 1000.0 * 280896 / 16777216  # 16.7427 ms, GBA frame


def pct(sorted_vals, p):
    if not sorted_vals:
        return float("nan")
    k = (len(sorted_vals) - 1) * p / 100.0
    lo = int(k)
    hi = min(lo + 1, len(sorted_vals) - 1)
    return sorted_vals[lo] + (sorted_vals[hi] - sorted_vals[lo]) * (k - lo)


def describe(name, rows):
    dts = sorted(float(r["dt_ms"]) for r in rows)
    works = sorted(float(r["work_ms"]) for r in rows)
    total = sum(dts)
    fps = len(dts) * 1000.0 / total if total > 0 else float("nan")
    out = [
        f"{name}: {len(dts)} frames over {total / 1000:.2f} s, {fps:.3f} fps",
        f"  dt ms   p50 {pct(dts, 50):.3f}  p95 {pct(dts, 95):.3f}  p99 {pct(dts, 99):.3f}  max {dts[-1]:.3f}",
        f"  work ms p50 {pct(works, 50):.3f}  p95 {pct(works, 95):.3f}  p99 {pct(works, 99):.3f}  max {works[-1]:.3f}"
        f"  mean {sum(works) / len(works):.3f}",
    ]
    if "draw_ms" in rows[0]:
        draws = sorted(float(r["draw_ms"]) for r in rows if r["drawn"] == "1")
        if draws:
            out.append(f"  draw ms p50 {pct(draws, 50):.3f}  p95 {pct(draws, 95):.3f}  p99 {pct(draws, 99):.3f}"
                       f"  max {draws[-1]:.3f}  ({len(draws)} drawn)")
    if "mix_ms" in rows[0]:
        # m4a_ms runs inside vblank_ms; the rest of work_ms is the host hook,
        # the frame log and the pad (other).
        cols = ["game_ms", "lines_ms", "ppu_ms", "vblank_ms", "m4a_ms", "mix_ms", "draw_ms"]
        other = sorted(float(r["work_ms"]) - sum(float(r[c]) for c in cols if c != "m4a_ms") for r in rows)
        parts = []
        for c in cols + [c for c in ("workers_ms", "render_ms") if c in rows[0]]:
            v = sorted(float(r[c]) for r in rows)
            parts.append(f"{c[:-3]} {sum(v) / len(v):.3f}/{pct(v, 50):.3f}")
        parts.append(f"other {sum(other) / len(other):.3f}/{pct(other, 50):.3f}")
        out.append("  stages ms mean/p50: " + "  ".join(parts))
    out += [
        f"  frames over 16.74 ms: {sum(d > 16.74 for d in dts)}  over 17.5 ms: {sum(d > 17.5 for d in dts)}"
        f"  over 33 ms: {sum(d > 33.0 for d in dts)}",
    ]
    if "late_ms" in rows[0]:
        # late_ms: the frame boundary minus its deadline (nx_host.c). A frame
        # over 17.5 ms whose own work fit in a frame was made long by a late
        # wake from the pacing sleep (or by the previous frame's overrun).
        lates = sorted(float(r["late_ms"]) for r in rows)
        slow = [r for r in rows if float(r["dt_ms"]) > 17.5]
        work_bound = sum(float(r["work_ms"]) > FRAME_MS for r in slow)
        out += [
            f"  late ms p50 {pct(lates, 50):.3f}  p95 {pct(lates, 95):.3f}  p99 {pct(lates, 99):.3f}"
            f"  max {lates[-1]:.3f}",
            f"  over 17.5 ms: {work_bound} with work over a frame, {len(slow) - work_bound} with work under",
        ]
    return fps, pct(dts, 99), out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("csv")
    ap.add_argument("--warmup", type=int, default=120)
    ap.add_argument("--min-fps", type=float)
    ap.add_argument("--max-p99", type=float)
    a = ap.parse_args()

    with open(a.csv, newline="") as f:
        rows = list(csv.DictReader(f))
    if len(rows) <= a.warmup:
        print(f"{a.csv}: {len(rows)} rows, not more than --warmup {a.warmup}", file=sys.stderr)
        return 2
    rows = rows[a.warmup:]
    one_x = [r for r in rows if r["ff"] == "0" and r["ff_mult"] == "1"]
    ff = [r for r in rows if r["ff"] == "1"]
    other = len(rows) - len(one_x) - len(ff)

    print(f"{a.csv}: rows {a.warmup}..{a.warmup + len(rows) - 1} (warmup {a.warmup} skipped)")
    print(f"GBA frame {FRAME_MS:.4f} ms = {1000 / FRAME_MS:.4f} fps")
    verdict = 0
    if one_x:
        fps, p99, lines = describe("1x", one_x)
        print("\n".join(lines))
        if a.min_fps is not None and not fps >= a.min_fps:
            print(f"FAIL: 1x {fps:.3f} fps < {a.min_fps}")
            verdict = 1
        if a.max_p99 is not None and not p99 <= a.max_p99:
            print(f"FAIL: 1x p99 {p99:.3f} ms > {a.max_p99}")
            verdict = 1
    elif a.min_fps is not None or a.max_p99 is not None:
        print("FAIL: no 1x rows")
        verdict = 1
    if ff:
        mults = sorted({r["ff_mult"] for r in ff})
        fps, _, lines = describe(f"fast-forward (ff_mult {','.join(mults)})", ff)
        print("\n".join(lines))
        drawn = sum(r["drawn"] == "1" for r in ff)
        print(f"  {fps / (1000 / FRAME_MS):.2f}x GBA speed; drawn {drawn} of {len(ff)} frames")
    if other:
        print(f"other pacing rows (uncapped): {other}")

    first, last = rows[0], rows[-1]
    secs = sum(float(r["dt_ms"]) for r in rows[1:]) / 1000
    played = int(last["audio_played"]) - int(first["audio_played"])
    print(f"audio: {int(last['underruns']) - int(first['underruns'])} underrun(s), "
          f"{int(last['audio_dropped']) - int(first['audio_dropped'])} frame(s) dropped, "
          f"consumed {played / secs if secs > 0 else float('nan'):.0f} frames/s, "
          f"queue now {last['audio_queued']}")
    if verdict == 0 and (a.min_fps is not None or a.max_p99 is not None):
        print("PASS")
    return verdict


if __name__ == "__main__":
    sys.exit(main())
