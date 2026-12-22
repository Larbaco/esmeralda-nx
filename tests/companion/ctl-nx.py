#!/usr/bin/env python3
"""Phone control in the NRO under Ryujinx (docs/COMPANION.md 11.10, the five steps of the Ryujinx check).

usage: ctl-nx.py NRO HOST_CTL_DIR OUT_DIR       (run by tests/companion/run-nx.sh under flock; HOST_CTL_DIR is tests/companion/ctl.sh's
                                                  output: the fixture save, the key stream, the host's final snapshot, the region)
Two guest runs of the NRO, each with its own settings.txt:
  A. PHONE CONTROL on, PIN 482916: this process, the phone, pairs over a real socket (libnx's randomGet makes the token), is refused
     wrongly and locked out, then plays a wild battle from HTTP at the NRO's own pace (no --companion-pace-us: 59.73 frames a second),
     and the guest's log and frames.csv are read: every command answered ok, the battle won, every `ctl key` at a question (kind 1-3).
  B. control OFF: the host build's recorded key stream (tests/companion/ctl.sh) is played as plain buttons; at its end /api/state is the
     host build's byte for byte after seq (the game is deterministic across the two builds: the cross-build form of 11.2.3); POST
     /api/pair is 405, /api/state has no ctl; /api/region is the host's 16,400 bytes.
Both: the thread is joined and closed, no companion error, the heap probe borrows nothing.
"""
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import ctl  # noqa: E402  (the phone's side: Phone, state, post, play, the refusal checks)

NRO, HOST, OUT = (pathlib.Path(a).resolve() for a in sys.argv[1:4])
RYU_ROOT = pathlib.Path(os.environ.get("RYU_ROOT", "/tmp/esmeralda-ryu"))
SD = RYU_ROOT / "sdcard/switch/esmeralda-nx"
GUEST = "sdmc:/switch/esmeralda-nx"
PIN = ctl.PIN
check = ctl.check


class Nx:
    """One guest run: files on the SD, ryu-run.sh in the background, the run's log folder once it appears."""

    def __init__(self, label, files, args):
        SD.mkdir(parents=True, exist_ok=True)
        for name, content in files.items():
            (SD / name).write_bytes(content if isinstance(content, bytes) else content.encode())
        self.before = (SD / "logs/latest.txt").read_text() if (SD / "logs/latest.txt").exists() else None
        self.start = time.time()
        self.out = OUT / label
        self.ryu = subprocess.Popen([str(ROOT / "tools/ryu-run.sh"), "--nro", str(NRO), "--out", str(self.out / "ryu"), "--args", args,
                                     f"ctl-nx-{label}", "900", ""], stdout=open(OUT / f"{label}-ryu.out", "w"), stderr=subprocess.STDOUT,
                                    start_new_session=True)
        self.dir = None

    def wait_for(self, fn, timeout):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            v = fn()
            if v:
                return v
            if self.ryu.poll() is not None:
                return fn()
            time.sleep(0.25)
        return None

    def run_dir(self):
        latest = SD / "logs/latest.txt"
        if not latest.exists() or latest.read_text() == self.before:
            return None
        d = SD / "logs" / latest.read_text().strip().rsplit("/", 1)[-1]
        return d if d.is_dir() and (d / "boot.log").exists() and (d / "boot.log").stat().st_mtime >= self.start - 2 else None

    def started(self):
        self.dir = self.wait_for(self.run_dir, 180)
        return self.dir

    def boot(self):
        return (self.dir / "boot.log").read_text(errors="replace")

    def stdout(self):
        p = self.dir / "stdout.log"
        return p.read_text(errors="replace") if p.exists() else ""

    def port(self):
        m = self.wait_for(lambda: re.search(r"companion: listening 0\.0\.0\.0:(\d+)", self.boot()), 120)
        return int(m.group(1)) if m else None

    def kill(self):
        """The whole tree of the run (ryu-run.sh, xvfb-run, Ryujinx): killing the script alone leaves the emulator running."""
        try:
            os.killpg(self.ryu.pid, 15)
        except (ProcessLookupError, PermissionError):
            pass

    def finish(self):
        rc = self.ryu.wait(timeout=900) if self.ryu.poll() is None else self.ryu.returncode
        time.sleep(1)
        return rc


def log_checks(label, nx):
    b = nx.boot()
    check(f"{label}: the guest log says stopped, thread joined and closed", bool(re.search(r"companion: stopped", b))
          and bool(re.search(r"thread joined \(rc=0x0\) and closed \(rc=0x0\)", b)))
    check(f"{label}: no companion error in the guest log", not [ln for ln in b.splitlines() if "companion: error" in ln and "errno=104" not in ln])
    heap = [ln for ln in b.splitlines() if "heap probe (final)" in ln]
    check(f"{label}: the heap probe at exit borrows nothing", bool(heap) and " 0 borrowed" in heap[-1], heap[-1] if heap else "no line")
    check(f"{label}: the PIN is in no line of the guest's log", PIN not in b and PIN not in nx.stdout())
    (nx.out / "guest-companion.log").parent.mkdir(parents=True, exist_ok=True)
    (nx.out / "guest-companion.log").write_text(re.sub(r"\d+\.\d+\.\d+\.\d+", "192.0.2.7", "\n".join(
        ln for ln in b.splitlines() if "companion:" in ln or "heap probe" in ln)) + "\n")


def body_of(text):
    """The snapshot after its seq, without the play clock (a second boundary may fall either side)."""
    return re.sub(r'"play":\[\d+,\d+,\d+\]', '"play":[]', text[text.index('"seq":'):].split(",", 1)[1])


shutil.rmtree(OUT, ignore_errors=True)
OUT.mkdir(parents=True)
save = (HOST / "run/ctl.sav").read_bytes()

# ---- A. a battle from HTTP at the NRO's own pace -----------------------------------------------------------------
settings = f"companion=on\ncompanion_control=on\ncompanion_pin={PIN}\n"
files = {"companion-ctl.sav": save, "companion-ctl.txt": settings, "companion-ctl.replay": (HERE / "ctl.replay").read_text() + "\nlog CTL-NX-END\npause-ms 8000\nwait 30\n"}
# no --headless: the guest paces itself at the GBA's frame rate, as it does on a console (a headless replay runs as fast as it can)
nx = Nx("live", files, f"--save {GUEST}/companion-ctl.sav --settings {GUEST}/companion-ctl.txt --replay {GUEST}/companion-ctl.replay")
check("A the NRO started in Ryujinx", bool(nx.started()))
if not nx.dir:
    nx.kill()
    sys.exit(1)
port = nx.port()
check("A the guest listens", port is not None)
if port is None:
    nx.kill()
    sys.exit(1)
phone = ctl.Phone(port)
st, body = ctl.post(port, "/api/pair", {"pin": "000000"})
check("1 a wrong PIN is 401 with the tries left", st == 401 and body.get("left") == 4, f"{st} {body}")
st, body = phone.pair()
check("1 the right PIN pairs in the NRO: a 26-character token (libnx's randomGet) and the lifetime", st == 200 and len(body.get("tok", "")) == 26
      and body.get("ttl") == 43200, f"{st} {body}")
paired = nx.wait_for(lambda: re.search(r"companion: pair ok peer=\S+ token=#0", nx.boot()), 30)
check("1 the guest's log has the pairing, with the token's slot and not its text", paired is not None and phone.tok not in nx.boot())
d = ctl.state(port)
check("1 control is on: the snapshot has ctl, and no question outside a battle", d.get("ctl", {}).get("k") is None and d["scene"] != "battle")
check("A the replay reached the first menu", nx.wait_for(lambda: re.search(r"# CTL-BATTLE-OPEN", nx.stdout()), 400) is not None)

flags = {"action": False, "move": False}
turn = [0]
plan = [2, 0, 1] + [3] * 40  # MUD-SLAP... as the host's baseline plays it: slots 2, 0, 1, then TACKLE


def policy(d, c):
    if c["k"] == "action":
        if not flags["action"]:
            flags["action"] = True
            ctl.wrong_state_matrix(phone, c, "action")
            time.sleep(2.0)  # the token's burst refills at 10 a second
        return "fight", {}
    if c["k"] == "move":
        if not flags["move"]:
            flags["move"] = True
            ctl.wrong_state_matrix(phone, c, "move")
        slot = plan[turn[0]]
        turn[0] += 1
        return "move", {"m": slot}
    return None, {}


results, wall = ctl.play(phone, policy, "nx", limit=600, wait_s=0.05)
check("3 the battle was played from HTTP at the NRO's pace: every command that was answered was ok", bool(results) and all(r[2] == "ok" for r in results), str(results[:12]))
check("3 the replay saw the battle close", nx.wait_for(lambda: re.search(r"# CTL-BATTLE-CLOSED", nx.stdout()), 120) is not None)
over = re.search(r"battle over: (.*)", nx.stdout())
check("3 the battle is WON", over is not None and over.group(1).startswith("WON"), over and over.group(1))
print(f"   nx: {over.group(1) if over else None}; {turn[0]} turns, {len(results)} commands in {wall:.1f} s of wall time")
fails = [ctl.post(port, "/api/pair", {"pin": "00000%d" % (i + 1)}) for i in range(6)]
check("1 five wrong PINs from one address lock it out in the NRO: 429 and the wait", fails[-1][0] == 429 and fails[-1][1].get("e") == "locked" and fails[0][0] == 401,
      str([(f[0], f[1].get("e")) for f in fails]))
rc = nx.finish()
b = nx.boot()
accepts = re.findall(r"companion: ctl accept n=(\d+) q=(\d+) act=(\w+) arg=(\d+) at kind=(\d) q=(\d+) -> ok", b)
ends = re.findall(r"companion: ctl end n=(\d+) act=(\w+) r=([\w-]+) frames=(\d+)", b)
keys = re.findall(r"companion: ctl key (\w+) frame=(\d+) kind=(\d) q=(\d+)", b)
check("3 every accepted command named the question that was waiting, and every command ended 'done'", bool(accepts) and all(a[1] == a[5] for a in accepts)
      and bool(ends) and all(e[2] == "done" for e in ends), str(sorted(set(e[2] for e in ends))))
check("3 every key the phone pressed was pressed at kind 1 to 3", bool(keys) and all(k[2] in "123" for k in keys), str(keys[:5]))
check("A the guest saw the pairing, a wrong PIN and the lockout in its log", all(s in b for s in ("pair ok", "pair wrong", "pair peer-lock")))
# The frames of the battle itself (the open menu to the closed battle; the replay's last pause is no frame of the game): the guest paces itself
# at the GBA's rate with a phone playing, as it does without one (G2's limits: 59.5 fps and p99 17.5 ms: tools/frame-stats.py)
frames = sorted(nx.dir.glob("frames.csv"))
fps = p99 = None
opened = re.search(r"^\s*(\d+)\s+# CTL-BATTLE-OPEN", nx.stdout(), re.M)
closed = re.search(r"^\s*(\d+)\s+# CTL-BATTLE-CLOSED", nx.stdout(), re.M)
if frames and opened and closed:
    import csv
    rows = list(csv.reader(open(frames[0])))
    header, body = rows[0], [r for r in rows[1:] if int(opened.group(1)) <= int(r[0]) <= int(closed.group(1))]
    window = OUT / "live-battle-frames.csv"
    with open(window, "w", newline="") as f:
        csv.writer(f).writerows([header] + body)
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/frame-stats.py"), "--warmup", "0", str(window)], capture_output=True, text=True)
    (OUT / "live-frame-stats.txt").write_text(r.stdout)
    m = re.search(r"^1x: \d+ frames over [0-9.]+ s, ([0-9.]+) fps", r.stdout, re.M)
    fps = float(m.group(1)) if m else None
    m = re.search(r"dt ms\s+p50 [0-9.]+\s+p95 [0-9.]+\s+p99 ([0-9.]+)", r.stdout)
    p99 = float(m.group(1)) if m else None
    print(f"   nx frames of the battle: {len(body)} rows, {fps} fps, dt p99 {p99} ms")
check("3 frames.csv, the battle's frames: the frame rate with a phone playing is the GBA's (59.5 or more; 59.727 is the cap) and the p99 of dt is at most 17.5 ms (G2)",
      fps is not None and fps >= 59.5 and p99 is not None and p99 <= 17.5, f"{fps} fps, p99 {p99}")
cost = re.findall(r"companion: ctl cost: (.*)", b)
check("3 the guest says what the executor cost (a line at shutdown)", bool(cost), "")
log_checks("A", nx)

# ---- B. the host's key stream as plain buttons, control off ----------------------------------------------------------
keys_replay = (HOST / "run/single-keys.replay").read_text() + "\nlog KEYS-END\npause-ms 20000\nwait 30\n"
files = {"companion-keys.sav": save, "companion-keys.txt": "companion=on\n", "companion-keys.replay": keys_replay}
nx = Nx("keys", files, f"--headless --save {GUEST}/companion-keys.sav --settings {GUEST}/companion-keys.txt --replay {GUEST}/companion-keys.replay")
check("B the NRO started in Ryujinx", bool(nx.started()))
if not nx.dir:
    nx.kill()
    sys.exit(1)
port = nx.port()
check("B the guest listens", port is not None)
if port is None:
    nx.kill()
    sys.exit(1)
import http.client  # noqa: E402


def get(path):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=15)
    c.request("GET", path)
    r = c.getresponse()
    data = r.read()
    c.close()
    return r.status, {k.lower(): v for k, v in r.getheaders()}, data


def poll_until_end():
    """The game samples its snapshot only while somebody asks (docs/COMPANION.md 4): a phone that looks now and then keeps it current."""
    if re.search(r"# KEYS-END", nx.stdout()):
        return True
    try:
        get("/api/state")
    except OSError:
        pass
    time.sleep(0.4)
    return False


check("B the replay of the host's keys reached its end", nx.wait_for(poll_until_end, 600) is not None)
time.sleep(1.0)
st, hd, data = get("/api/state")
text = data.decode("utf-8")
host_last = (HOST / "run/single-buttons/snap.log").read_text().splitlines()[-1]
same = body_of(host_last) == body_of(text)
if not same:
    (OUT / "keys-state.nx.json").write_text(text + "\n")
    (OUT / "keys-state.host.json").write_text(host_last + "\n")
    a, c = body_of(host_last), body_of(text)
    k = next((i for i in range(min(len(a), len(c))) if a[i] != c[i]), min(len(a), len(c)))
    print(f"  host {a[max(0, k - 60):k + 80]!r}\n  nro  {c[max(0, k - 60):k + 80]!r}")
check("2 the host build's recorded key stream, played as plain buttons in the NRO, ends in the host's /api/state, byte for byte after seq "
      "(the same battle across the two builds)", st == 200 and same, f"{st}")
doc = json.loads(text)
check("4 control off: the snapshot has no ctl and no battler ids", "ctl" not in doc and '"b":' not in re.sub(r'"(party|bag)":.*', "", text))
c = http.client.HTTPConnection("127.0.0.1", port, timeout=15)
c.request("POST", "/api/pair", body='{"pin":"482916"}', headers={"Content-Type": "application/json"})
r = c.getresponse()
r.read()
check("4 control off: POST /api/pair is 405 with Allow: GET", r.status == 405 and r.getheader("Allow") == "GET", str(r.status))
c.close()
st, hd, region = get("/api/region")
host_region = HOST / "run/region.bin"
check("2 GET /api/region in the NRO is the host build's 16,400 bytes (tables filled from the ROM, LZ77 decoded on the aarch64 server thread)",
      st == 200 and host_region.exists() and region == host_region.read_bytes(), f"{st} {len(region)}")
rc = nx.finish()
log_checks("B", nx)
b = nx.boot()
check("B no `ctl` and no `pair` line in a run with control off", not re.search(r"companion: (ctl|pair)", b))
sys.exit(ctl.harness.failed)
