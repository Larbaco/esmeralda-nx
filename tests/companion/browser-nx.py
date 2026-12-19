#!/usr/bin/env python3
"""A real browser against the companion server in the NRO under Ryujinx (docs/COMPANION.md, section 6).

usage: browser-nx.py NRO FIELD_SAV OUT_DIR       (run under `flock /tmp/esmeralda-ryujinx.lock`; see run-nx.sh)

The guest plays tests/companion/hold.replay from the fixture save with companion=on and is held in the field. Headless
Chrome with a phone's size and user agent (tools/companion/browser-check.mjs) loads the page from this machine's LAN
address, as a phone would, and from loopback; what it asks for, what it gets and what the page shows are checked, and the
guest's own count of what it served (the "stats" and "client closed" lines of boot.log) must agree with the browser's.
A page that is not styled and live, or a request the server never saw, fails. Writes OUT_DIR/browser-*.json and
OUT_DIR/browser-*.png (private: they may show the game's art; keep them out of the repo).
"""
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
NRO, SAVE, OUT = (pathlib.Path(a).resolve() for a in sys.argv[1:4])
RYU_ROOT = pathlib.Path(os.environ.get("RYU_ROOT", "/tmp/esmeralda-ryu"))
SD = RYU_ROOT / "sdcard/switch/esmeralda-nx"
GUEST = "sdmc:/switch/esmeralda-nx"
failed = 0


def check(name, ok, detail=""):
    global failed
    print(("PASS " if ok else "FAIL ") + name + ("" if ok or not detail else f"  ({detail})"), flush=True)
    if not ok:
        failed = 1


shutil.rmtree(OUT, ignore_errors=True)
OUT.mkdir(parents=True)
SD.mkdir(parents=True, exist_ok=True)
replay = re.sub(r"^pause-ms \d+$", "pause-ms 60000", (ROOT / "tests/companion/hold.replay").read_text(), count=1, flags=re.M)
replay = re.sub(r"^pause-ms 4000$", "pause-ms 0", replay, flags=re.M)
(SD / "companion-hold.replay").write_text(replay)
shutil.copy(SAVE, SD / "companion-field.sav")
(SD / "companion-on.txt").write_text("companion=on\n")
args = f"--headless --save {GUEST}/companion-field.sav --settings {GUEST}/companion-on.txt --replay {GUEST}/companion-hold.replay"
ryu = subprocess.Popen([str(ROOT / "tools/ryu-run.sh"), "--nro", str(NRO), "--out", str(OUT / "ryu"), "--args", args,
                        "companion-browser", "400", ""], stdout=open(OUT / "ryu-run.out", "w"), stderr=subprocess.STDOUT)


def run_dir():
    latest = SD / "logs/latest.txt"
    if not latest.exists():
        return None
    d = SD / "logs" / latest.read_text().strip().rsplit("/", 1)[-1]
    return d if d.is_dir() else None


def wait_for(fn, timeout):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        v = fn()
        if v:
            return v
        if ryu.poll() is not None:
            return fn()
        time.sleep(0.25)
    return None


start = time.time()
d = wait_for(lambda: (x := run_dir()) is not None and (x / "boot.log").exists() and (x / "boot.log").stat().st_mtime >= start - 2 and x, 180)
check("the NRO started in Ryujinx", bool(d))
if not d:
    ryu.kill()
    sys.exit(1)
boot = lambda: (d / "boot.log").read_text(errors="replace")  # noqa: E731
stdout = lambda: (d / "stdout.log").read_text(errors="replace") if (d / "stdout.log").exists() else ""  # noqa: E731
m = wait_for(lambda: re.search(r"companion: listening 0\.0\.0\.0:(\d+)", boot()), 120)
check("the guest listens", m is not None)
lan = re.search(r"companion: address (\d+\.\d+\.\d+\.\d+)/", boot())
check("the guest reports a LAN address", lan is not None)
if not m or not lan:
    ryu.kill()
    sys.exit(1)
port = int(m.group(1))
check("the guest reached the first hold", wait_for(lambda: re.search(r"# HOLD 1\b", stdout()), 300) is not None)
time.sleep(1.5)


def browse(name, url, extra=()):
    r = subprocess.run(["node", str(ROOT / "tools/companion/browser-check.mjs"), url, "--seconds", "9", "--shot", str(OUT / f"browser-{name}.png"), *extra],
                       capture_output=True, text=True, timeout=120)
    try:
        report = json.loads(r.stdout)
    except ValueError:
        check(f"{name}: the browser ran", False, (r.stdout + r.stderr)[:300])
        return None
    (OUT / f"browser-{name}.json").write_text(json.dumps(report, indent=1))
    return report


def judge(name, rep):
    if rep is None:
        return
    by = {q["url"].split("?")[0]: q for q in rep["requests"]}
    check(f"{name}: / arrived whole", by.get("/", {}).get("status") == 200 and by.get("/", {}).get("finished") and not by.get("/", {}).get("failed"), str(by.get("/")))
    for path, kind in (("/app.css", "the stylesheet"), ("/app.js", "the script")):
        q = by.get(path, {})
        check(f"{name}: {kind} was asked for, answered 200 and finished", q.get("status") == 200 and q.get("finished") and not q.get("failed"), str(q))
    check(f"{name}: /api/state or /api/events was asked for and answered", any(q["url"].startswith(("/api/state", "/api/events")) and q.get("status") == 200 for q in rep["requests"]))
    pg = rep["page"]
    check(f"{name}: the script ran and the page shows the game (a style, a place, a live link)", pg.get("scriptRan") and pg.get("sheets", 0) >= 1 and bool(pg.get("place")) and pg.get("link") == "Live", json.dumps(pg)[:300])
    check(f"{name}: no request failed and the console has no error", all(not q.get("failed") for q in rep["requests"]) and not rep["consoleErrors"], json.dumps([q for q in rep["requests"] if q.get("failed")] + rep["consoleErrors"])[:400])


judge("lan", browse("lan", f"http://{lan.group(1)}:{port}/"))
judge("loopback", browse("loopback", f"http://127.0.0.1:{port}/"))
time.sleep(2)
b = boot()
text = re.sub(r"\d+\.\d+\.\d+\.\d+", "a.b.c.d", "\n".join(ln for ln in b.splitlines() if "companion:" in ln))
(OUT / "guest-companion.log").write_text(text + "\n")
seen = re.findall(r"client \S+ connect path=(\S+)", b)
check("the guest saw the requests the browser made (every path in its log; css and js among them)", "/app.css" in seen and "/app.js" in seen, str(seen))
ryu.terminate()
try:
    ryu.wait(timeout=60)
except subprocess.TimeoutExpired:
    ryu.kill()
print("\nguest's companion: lines:\n" + text)
sys.exit(failed)
