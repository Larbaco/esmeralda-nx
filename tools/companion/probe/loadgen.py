#!/usr/bin/env python3
"""loadgen.py URL RATE SECONDS [THREADS]: GET URL at RATE requests/s (0 = as fast
as possible) for SECONDS; prints count, errors and latency percentiles."""
import http.client, sys, threading, time, urllib.parse

url, rate, secs = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
threads = int(sys.argv[4]) if len(sys.argv) > 4 else 4
u = urllib.parse.urlparse(url)
lat, errs, lock = [], [0], threading.Lock()
end = time.monotonic() + secs

def worker(n):
    gap = threads / rate if rate > 0 else 0
    nxt = time.monotonic() + gap * n / threads
    while time.monotonic() < end:
        t0 = time.monotonic()
        try:
            c = http.client.HTTPConnection(u.hostname, u.port, timeout=3)
            c.request("GET", u.path or "/")
            r = c.getresponse(); r.read(); c.close()
            ok = r.status == 200
        except Exception:
            ok = False
        dt = time.monotonic() - t0
        with lock:
            if ok: lat.append(dt)
            else: errs[0] += 1
        nxt += gap
        d = nxt - time.monotonic()
        if d > 0: time.sleep(d)

ts = [threading.Thread(target=worker, args=(i,)) for i in range(threads)]
[t.start() for t in ts]; [t.join() for t in ts]
lat.sort()
def p(q): return lat[min(len(lat) - 1, int(q * len(lat)))] * 1000 if lat else float("nan")
print(f"loadgen: {len(lat)} ok, {errs[0]} errors, {len(lat)/secs:.0f} req/s, latency ms p50 {p(.5):.2f} p99 {p(.99):.2f} max {lat[-1]*1000 if lat else float('nan'):.2f}")
