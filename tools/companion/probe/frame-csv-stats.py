#!/usr/bin/env python3
"""frame_csv_stats.py CSV...: dt_ms statistics of the host probe's frame CSV (first 120 frames skipped)."""
import csv, os, sys
lo, hi = (int(x) for x in os.environ.get("WIN", "120:100000000").split(":"))
for path in sys.argv[1:]:
    v = sorted(float(r["dt_ms"]) for r in csv.DictReader(open(path)) if lo <= int(r["frame"]) < hi)
    n = len(v)
    def p(q): return v[min(n - 1, int(q * n))]
    print(f"{path.split('/')[-1]:28s} n={n} mean={sum(v)/n:.3f} p50={p(.5):.3f} p99={p(.99):.3f} p99.9={p(.999):.3f} max={v[-1]:.3f} over17.5={sum(1 for x in v if x>17.5)} over20={sum(1 for x in v if x>20)}")
