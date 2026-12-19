#!/usr/bin/env python3
"""The companion app in the NRO under Ryujinx, with curl-like clients on Linux (docs/COMPANION.md, section 6).

usage: e2e-nx.py NRO FIELD_SAV HOST_E2E_DIR OUT_DIR       (run by tests/companion/run-nx.sh under flock)

The guest plays tests/companion/hold.replay headless from the fixture save with
companion=on in its settings.txt. Ryujinx makes the guest's listening socket a real
host socket, so this process, outside the emulator, asks it what a phone would. At each
of the replay's three holds (field, Route 102, a wild battle) it checks, and compares
/api/state with the one the host build served at the same hold (HOST_E2E_DIR is
tests/companion/e2e.py's output): the same text after "seq", byte for byte. Also: the event
stream, the bundle, a refusal, an icon, the guest's log lines and a clean exit (the server
thread joined and closed, no thread stack left borrowed).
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
sys.path.insert(0, str(ROOT / "tests/companion"))
NRO, SAVE, HOST, OUT = (pathlib.Path(a).resolve() for a in sys.argv[1:5])
RYU_ROOT = pathlib.Path(os.environ.get("RYU_ROOT", "/tmp/esmeralda-ryu"))
SD = RYU_ROOT / "sdcard/switch/esmeralda-nx"
GUEST = "sdmc:/switch/esmeralda-nx"
failed = 0


def check(name, ok, detail=""):
    global failed
    print(("PASS " if ok else "FAIL ") + name + ("" if ok or not detail else f"  ({detail})"), flush=True)
    if not ok:
        failed = 1


# Reuse the clients of e2e.py without running it: only its helpers.
import http.client  # noqa: E402
import socket  # noqa: E402
import threading  # noqa: E402


def request(port, path, method="GET", headers=None, timeout=15):
    try:
        c = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout)
        c.request(method, path, headers=headers or {})
        r = c.getresponse()
        body = r.read()
        c.close()
        return r.status, {k.lower(): v for k, v in r.getheaders()}, body
    except Exception as e:  # noqa: BLE001
        return None, {}, repr(e)


class Stream(threading.Thread):
    def __init__(self, port):
        super().__init__(daemon=True)
        self.events = []
        self.ended = False
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=10)
        self.sock.sendall(b"GET /api/events HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n")

    def run(self):
        buf = b""
        self.sock.settimeout(1.0)
        while not self.ended:
            try:
                chunk = self.sock.recv(65536)
            except socket.timeout:
                continue
            except OSError:
                break
            if not chunk:
                break
            buf += chunk
            while b"\n\n" in buf:
                block, buf = buf.split(b"\n\n", 1)
                data = [ln[6:] for ln in block.split(b"\n") if ln.startswith(b"data: ")]
                if data:
                    doc = json.loads(data[0])
                    self.events.append((doc["seq"], doc))


def body_of(text):
    """The snapshot text after its seq field, without the play time: the last sample before a hold is taken at an
    arbitrary frame (the demand starts when a client asks), so two runs of the same replay can sit either side of a
    second boundary of the play clock."""
    return re.sub(r'"play":\[\d+,\d+,\d+\]', '"play":[]', text[text.index('"seq":'):].split(",", 1)[1])


def curl_checks(doc):
    """The real curl binary against the guest, through loopback and through the LAN address Ryujinx reports, as a
    person debugging from a laptop would. The transcript is kept in OUT/curl.txt, addresses redacted."""
    lan = re.search(r"companion: address (\d+\.\d+\.\d+\.\d+)/", boot())
    lines = []

    def curl(label, *a, expect_rc=(0,)):
        r = subprocess.run(["curl", "-sS", "--max-time", "4", *a], capture_output=True, timeout=30)
        text = r.stdout.decode("utf-8", "replace")
        lines.append(f"$ curl {label}  (exit {r.returncode})")
        lines.extend("  " + ln for ln in (text if len(text) < 1500 else text[:1500] + " ...").splitlines()[:30])
        if r.stderr:
            lines.append("  [stderr] " + r.stderr.decode("utf-8", "replace").strip())
        return r.returncode in expect_rc, text

    base = f"http://127.0.0.1:{port}"
    ok, text = curl("-i /api/state", "-i", f"{base}/api/state")
    check("1 curl -i /api/state: 200, application/json, no-store, the v1 snapshot",
          ok and text.startswith("HTTP/1.1 200 OK") and "application/json" in text and "no-store" in text.lower() and '"v":1' in text)
    ok, text = curl("-N /api/events (2 s)", "-N", "--max-time", "2", f"{base}/api/events", expect_rc=(0, 28))
    check("1 curl -N /api/events: retry, a snapshot with an id, then it keeps going until curl stops it",
          ok and "retry: 2000" in text and "\nid: " in text and "data: {" in text)
    ok, text = curl("-I /api/state", "-I", f"{base}/api/state")
    check("1 curl -I /api/state: 405 (read-only: GET only)", ok and text.startswith("HTTP/1.1 405"))
    ok, text = curl("-i -H 'Host: evil.example' /api/state", "-i", "-H", "Host: evil.example", f"{base}/api/state")
    check("1 curl with a foreign Host: 403", ok and text.startswith("HTTP/1.1 403"))
    ok, text = curl("-X POST /api/state", "-i", "-X", "POST", f"{base}/api/state")
    check("1 curl -X POST: 405, there is no input from the phone", ok and text.startswith("HTTP/1.1 405"))
    ok, text = curl("-i /../etc/passwd", "-i", "--path-as-is", f"{base}/../etc/passwd")
    check("1 curl --path-as-is /../etc/passwd: 404", ok and text.startswith("HTTP/1.1 404"))
    ok, text = curl(f"-s -o /dev/null -w '%{{http_code}} %{{size_download}}' /api/icon/{doc['party'][0]['icon']}", "-o", "/dev/null",
                    "-w", "%{http_code} %{size_download}", f"{base}/api/icon/{doc['party'][0]['icon']}")
    check("1 curl an icon: 200 and 1056 bytes", ok and text == "200 1056", text)
    if lan:
        via = f"http://{lan.group(1)}:{port}"
        ok, text = curl("-i http://LAN:PORT/api/state", "-i", f"{via}/api/state")
        check("1 curl through the LAN address Ryujinx reports: 200 and the same scene", ok and text.startswith("HTTP/1.1 200 OK")
              and f'"scene":"{doc["scene"]}"' in text)
    else:
        check("1 the guest log shows a LAN address", False)
    (OUT / "curl.txt").write_text(re.sub(r"\d+\.\d+\.\d+\.\d+", "192.0.2.7", "\n".join(lines)) + "\n")


# The guest's run: pauses of 8 s, the fixture save, the setting on.
shutil.rmtree(OUT, ignore_errors=True)
OUT.mkdir(parents=True)
SD.mkdir(parents=True, exist_ok=True)
replay = re.sub(r"^pause-ms \d+$", "pause-ms 8000", (ROOT / "tests/companion/hold.replay").read_text(), flags=re.M)
(SD / "companion-hold.replay").write_text(replay)
shutil.copy(SAVE, SD / "companion-field.sav")
(SD / "companion-on.txt").write_text("companion=on\n")
args = (f"--headless --save {GUEST}/companion-field.sav --settings {GUEST}/companion-on.txt "
        f"--replay {GUEST}/companion-hold.replay")
# the newest run's folder before this one starts (see run_dir)
LATEST_BEFORE = (SD / "logs/latest.txt").read_text() if (SD / "logs/latest.txt").exists() else None
ryu = subprocess.Popen([str(ROOT / "tools/ryu-run.sh"), "--nro", str(NRO), "--out", str(OUT / "ryu"), "--args", args,
                        "companion-nx", "600", ""], stdout=open(OUT / "ryu-run.out", "w"), stderr=subprocess.STDOUT)


def run_dir():
    # logs/latest.txt names the newest run: until it changes it is the PREVIOUS run's, which may still be shutting
    # down and writing its log (back-to-back runs read its port and found nobody listening)
    latest = SD / "logs/latest.txt"
    if not latest.exists() or latest.read_text() == LATEST_BEFORE:
        return None
    name = latest.read_text().strip().rsplit("/", 1)[-1]
    d = SD / "logs" / name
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
started = wait_for(lambda: (d := run_dir()) is not None and (d / "boot.log").exists() and (d / "boot.log").stat().st_mtime >= start - 2 and d, 180)
check("the NRO started in Ryujinx", bool(started))
if not started:
    ryu.kill()
    sys.exit(1)
d = started
boot = lambda: (d / "boot.log").read_text(errors="replace")  # noqa: E731
stdout = lambda: (d / "stdout.log").read_text(errors="replace") if (d / "stdout.log").exists() else ""  # noqa: E731
m = wait_for(lambda: re.search(r"companion: listening 0\.0\.0\.0:(\d+)", boot()), 120)
check("the guest listens (companion: listening)", m is not None)
if not m:
    ryu.kill()
    sys.exit(1)
port = int(m.group(1))
b = boot()
check("the guest log has socketInitialize/net up, the address and the port", "companion:" in b and re.search(r"companion: address \d+\.\d+\.\d+\.\d+/\d+", b) is not None)
stream = Stream(port)
stream.start()
docs = {}
for n, scene in ((1, "field"), (2, "field"), (3, "battle")):
    mk = wait_for(lambda: re.search(rf"# HOLD {n}\b", stdout()), 300)
    check(f"the guest reached hold {n}", mk is not None)
    if not mk:
        break
    time.sleep(1.0)
    st, hd, body = request(port, "/api/state")
    check(f"{n} /api/state is 200 JSON", st == 200 and hd.get("content-type", "").startswith("application/json"), f"{st} {body!r}"[:200])
    if st != 200:
        continue
    text = body.decode("utf-8")
    doc = json.loads(text)
    docs[n] = text
    check(f"{n} the scene is {scene}", doc["scene"] == scene, doc["scene"])
    ref_path = HOST / f"state-hold{n}.json"
    ref = ref_path.read_text(encoding="utf-8").strip() if ref_path.exists() else None
    same = ref is not None and body_of(ref) == body_of(text)
    if not same and ref is not None:  # keep both, and say where they part
        (OUT / f"state-hold{n}.nx.json").write_text(text + "\n", encoding="utf-8")
        a, b = body_of(ref), body_of(text)
        k = next((i for i in range(min(len(a), len(b))) if a[i] != b[i]), min(len(a), len(b)))
        print(f"  hold {n}: host {a[max(0, k - 60):k + 80]!r}\n  hold {n}: nro  {b[max(0, k - 60):k + 80]!r}", flush=True)
    check(f"{n} /api/state equals the host build's at the same hold, byte for byte after seq", same,
          "no host reference" if ref is None else "differs")
    check(f"{n} the stream's last event is that seq", bool(stream.events) and stream.events[-1][0] == doc["seq"],
          str(stream.events[-1][0] if stream.events else None))
    if n == 1:
        sizes = [len(request(port, f"/api/icon/{p['icon']}")[2]) for p in doc["party"]]
        check("1 every party icon is 1056 bytes", sizes and all(s == 1056 for s in sizes), str(sizes))
        first = next(p for p in doc["party"] if not p["egg"])
        for name, path in {"frame": f"/api/frame/{doc['frame']}", "front": f"/api/front/{first['icon']}", "front-alt": f"/api/front/{first['icon']}s",
                           "item": f"/api/item/{first['iid']}", "trainer": f"/api/trainer/{doc['trainer']['pic']}"}.items():
            st, hd, body = request(port, path)
            ref = HOST / f"art-{name}.bin"
            check(f"1 {path}: the NRO (assets from the ROM, decoded on the aarch64 server thread) serves the host build's bytes",
                  st == 200 and ref.exists() and body == ref.read_bytes(), f"{st} {len(body)}")
        st, hd, body = request(port, "/")
        check("1 / is the bundle with the CSP", st == 200 and "default-src 'self'" in hd.get("content-security-policy", "")
              and body == (ROOT / "web/companion/index.html").read_bytes())
        st, hd, body = request(port, "/api/state", headers={"Host": "evil.example"})
        check("1 a foreign Host is refused with 403", st == 403, str(st))
        st, hd, body = request(port, "/api/health")
        check("1 /api/health", st == 200 and json.loads(body)["v"] == 1)
        if shutil.which("curl"):
            curl_checks(doc)
seqs = [e[0] for e in stream.events]
check("the stream delivered snapshots in order across the run", len(seqs) > 3 and seqs == sorted(set(seqs)), str(seqs[:10]))
stream.ended = True
rc = ryu.wait(timeout=600) if ryu.poll() is None else ryu.returncode
time.sleep(1)
b = boot()
check("the guest log: stopped, thread joined and closed", re.search(r"companion: stopped", b) and re.search(r"thread joined \(rc=0x0\) and closed \(rc=0x0\)", b), "")
check("the guest log has no companion error", not [ln for ln in b.splitlines() if "companion: error" in ln and "errno=104" not in ln], "")
heap = [ln for ln in b.splitlines() if "heap probe (final)" in ln]
check("the heap probe at exit borrows nothing (the thread stack was closed)", bool(heap) and " 0 borrowed" in heap[-1], heap[-1] if heap else "no line")
(OUT / "guest-companion.log").write_text(
    re.sub(r"\d+\.\d+\.\d+\.\d+", "192.0.2.7", "\n".join(ln for ln in b.splitlines() if "companion:" in ln or "heap probe" in ln)) + "\n")
sys.exit(failed)
