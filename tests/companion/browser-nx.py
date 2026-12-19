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
# the newest run's folder before this one starts (see run_dir)
LATEST_BEFORE = (SD / "logs/latest.txt").read_text() if (SD / "logs/latest.txt").exists() else None
ryu = subprocess.Popen([str(ROOT / "tools/ryu-run.sh"), "--nro", str(NRO), "--out", str(OUT / "ryu"), "--args", args,
                        "companion-browser", "400", ""], stdout=open(OUT / "ryu-run.out", "w"), stderr=subprocess.STDOUT)


def run_dir():
    # logs/latest.txt names the newest run: until it changes it is the PREVIOUS run's, which may still be shutting
    # down and writing its log (back-to-back runs read its port and found nobody listening)
    latest = SD / "logs/latest.txt"
    if not latest.exists() or latest.read_text() == LATEST_BEFORE:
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
import http.client  # noqa: E402
import threading  # noqa: E402

sys.path.insert(0, str(ROOT / "tests/companion"))
import browser_lib  # noqa: E402


def keep_asking():
    """The game samples only while a client asks (and pauses inside pause-ms): ask until the browser does."""
    while not stop_asking.is_set():
        try:
            c = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
            c.request("GET", "/api/state")
            c.getresponse().read()
            c.close()
        except OSError:
            pass
        time.sleep(0.4)


stop_asking = threading.Event()
threading.Thread(target=keep_asking, daemon=True).start()
check("the guest reached the first hold", wait_for(lambda: re.search(r"# HOLD 1\b", stdout()), 300) is not None)
time.sleep(1.5)
stop_asking.set()
time.sleep(0.5)
judge = lambda name, rep: browser_lib.judge(check, name, rep)  # noqa: E731
browse = lambda name, url: browser_lib.browse(name, url, OUT)  # noqa: E731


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
