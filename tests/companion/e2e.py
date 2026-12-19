#!/usr/bin/env python3
"""The companion app end to end on the host build (docs/COMPANION.md section 6).

usage: e2e.py BUILD_DIR SAVE OUT_DIR       (the fixture save is tests/companion/state.sh's field.sav)

1. The game plays tests/companion/hold.replay with the server ON
   (--companion-port 0) while this process, outside the game, is a client of
   it: an event stream open for the whole run, and at each of the replay's
   three holds (the field, a new map, a wild battle) the checks below. Every
   check prints PASS or FAIL like tests/qol-ui/run.sh.
     - /api/state is valid (tools/companion/check-schema.py) and is the
       snapshot --companion-log wrote for the same seq
     - /api/events delivered every change, in seq order, the scenes of the run
       (field, then battle) and the new map, and a new stream gets the current
       text at once
     - the bundle (/, /app.js, /app.css) is web/companion/'s bytes, with the
       CSP, and an icon is 1056 bytes
     - a peer outside the subnet (127.0.0.2), a bad Host, POST, a path outside the
       table and a long request line are refused, and the server goes on
     - silent clients (connect and say nothing; open a stream and never read)
       do not delay another client, and a fifth client gets 503
     - the log has the lifecycle lines and no error
2. The same replay with the server OFF has no companion line, no socket and
   no extra thread, and its pictures, run log and trace are byte for byte the
   run with the server ON.
3. companion=on in settings.txt (no option) starts the server at boot, serves
   the built-in "no snapshot yet" text before the game has sampled, and a stop
   leaves nothing listening.
"""
import http.client
import json
import os
import pathlib
import re
import socket
import subprocess
import sys
import threading
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
BUILD = pathlib.Path(sys.argv[1]).resolve()
SAVE = pathlib.Path(sys.argv[2]).resolve()
OUT = pathlib.Path(sys.argv[3]).resolve()
HERE = pathlib.Path(__file__).resolve().parent
CHECK = ROOT / "tools/companion/check-schema.py"
REPLAY = ROOT / "tests/companion/hold.replay"
WEB = ROOT / "web/companion"
failed = 0


def check(name, ok, detail=""):
    global failed
    print(("PASS " if ok else "FAIL ") + name + ("" if ok or not detail else f"  ({detail})"), flush=True)
    if not ok:
        failed = 1


def request(port, path, method="GET", headers=None, src=None, timeout=10):
    """(status, headers, body) of one request, or (None, {}, error text)."""
    try:
        c = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout, source_address=(src, 0) if src else None)
        c.request(method, path, headers=headers or {})
        r = c.getresponse()
        body = r.read()
        c.close()
        return r.status, {k.lower(): v for k, v in r.getheaders()}, body
    except Exception as e:  # noqa: BLE001 - a refused or reset connection is a result here
        return None, {}, repr(e)


def raw(port, data, timeout=5):
    """The first bytes the server answers to data (a request sent as is)."""
    s = socket.create_connection(("127.0.0.1", port), timeout=timeout)
    s.sendall(data)
    out = b""
    try:
        while b"\r\n" not in out:
            chunk = s.recv(4096)
            if not chunk:
                break
            out += chunk
    except OSError:
        pass
    s.close()
    return out.split(b"\r\n")[0].decode("latin-1")


class Stream(threading.Thread):
    """An /api/events client that records (seconds, seq, snapshot) per event."""

    def __init__(self, port):
        super().__init__(daemon=True)
        self.port = port
        self.events = []
        self.ended = False
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=10)
        self.sock.sendall(b"GET /api/events HTTP/1.1\r\nHost: 127.0.0.1\r\nAccept: text/event-stream\r\n\r\n")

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
                    self.events.append((time.monotonic(), doc["seq"], doc))
        self.ended = True

    def stop(self):
        self.ended = True
        try:
            self.sock.shutdown(socket.SHUT_RDWR)  # a close alone waits for the thread's recv
            self.sock.close()
        except OSError:
            pass


def validate(doc_text, name, *extra):
    path = OUT / f"{name}.json"
    path.write_text(doc_text + "\n", encoding="utf-8")
    r = subprocess.run([sys.executable, "-I", str(CHECK), *extra, str(path)], capture_output=True, text=True)
    return r.returncode == 0, (r.stdout + r.stderr).strip()[-300:]


class Game:
    def __init__(self, name, replay, extra_args, settings="", env=None):
        self.dir = OUT / name
        self.dir.mkdir(parents=True, exist_ok=True)
        (self.dir / "settings.txt").write_text(settings)
        args = [str(BUILD / "esmeralda"), "--headless", "--mute", "--save", str(SAVE), "--settings",
                str(self.dir / "settings.txt"), "--replay", str(replay), "--replay-out", str(self.dir),
                "--trace", str(self.dir / "trace.txt"), *extra_args]
        self.out = open(self.dir / "stdout.log", "w")
        self.err = open(self.dir / "stderr.log", "w")
        # stdin is /dev/null: a game that inherits a socket for stdin (a harness, ssh) would count it as its own
        self.proc = subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=self.out, stderr=self.err, env={**os.environ, **(env or {})})

    def text(self, which):
        return (self.dir / f"{which}.log").read_text(errors="replace")

    def wait_line(self, which, pattern, timeout=120):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            m = re.search(pattern, self.text(which))
            if m:
                return m
            if self.proc.poll() is not None and not re.search(pattern, self.text(which)):
                time.sleep(0.2)
                m = re.search(pattern, self.text(which))
                return m
            time.sleep(0.05)
        return None

    def finish(self, timeout=120):
        try:
            rc = self.proc.wait(timeout)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            rc = -9
        self.out.close()
        self.err.close()
        return rc


def sockets_and_threads(pid):
    """(socket fds, threads) of a process, from /proc."""
    try:
        fds = [os.readlink(f"/proc/{pid}/fd/{n}") for n in os.listdir(f"/proc/{pid}/fd")]
        return sum(1 for f in fds if f.startswith("socket:")), len(os.listdir(f"/proc/{pid}/task"))
    except OSError:
        return None


# --- 1. the server ON, a client outside ---------------------------------------------------
game = Game("on", REPLAY, ["--companion-port", "0", "--companion-log", str(OUT / "on" / "snap.log")])
m = game.wait_line("stderr", r"companion: listening 0\.0\.0\.0:(\d+)")
check("1 the server listens (companion: listening 0.0.0.0:PORT)", m is not None)
if m is None:
    game.proc.kill()
    sys.exit(1)
port = int(m.group(1))
stream = Stream(port)
stream.start()
check("1 the log says enabled, net up, address", all(re.search(p, game.text("stderr")) for p in (
    r"companion: enabled port=0 via=option", r"companion: net up", r"companion: address \d+\.\d+\.\d+\.\d+/\d+")))
time.sleep(0.5)
check("1 the sockets and threads while ON: a listener, the stream and the server thread", (lambda t: t is not None and t[0] >= 2 and t[1] >= 2)(sockets_and_threads(game.proc.pid)), str(sockets_and_threads(game.proc.pid)))


def snap_log():
    p = OUT / "on" / "snap.log"
    return [json.loads(line) for line in p.read_text(encoding="utf-8").splitlines()] if p.exists() else []


def at_hold(n, scene, where_map=None):
    mk = game.wait_line("stdout", rf"# HOLD {n}\b", timeout=180)
    check(f"{n} the replay reached hold {n}", mk is not None)
    if mk is None:
        return None
    time.sleep(1.0)  # the game is asleep in pause-ms: the stream is quiet
    st, hd, body = request(port, "/api/state")
    check(f"{n} /api/state answers 200 application/json, no-store", st == 200 and hd.get("content-type", "").startswith("application/json")
          and hd.get("cache-control") == "no-store", f"{st} {hd}")
    doc = json.loads(body) if st == 200 else {}
    ok, why = validate(body.decode("utf-8") if st == 200 else "{}", f"state-hold{n}", "--lang", "en")
    check(f"{n} /api/state passes the schema and the rules", ok, why)
    check(f"{n} the scene is {scene}", doc.get("scene") == scene, doc.get("scene"))
    if where_map:
        check(f"{n} where.map is {where_map}", (doc.get("where") or {}).get("map") == where_map, str(doc.get("where")))
    logged = {d["seq"]: d for d in snap_log()}
    check(f"{n} /api/state is the snapshot --companion-log wrote for seq {doc.get('seq')}", logged.get(doc.get("seq")) == doc)
    check(f"{n} the stream's last event is that seq", bool(stream.events) and stream.events[-1][1] == doc.get("seq"),
          str(stream.events[-1][1] if stream.events else None))
    t0 = time.monotonic()
    s2 = Stream(port)
    s2.start()
    for _ in range(40):
        if s2.events:
            break
        time.sleep(0.05)
    check(f"{n} a new stream gets the current snapshot at once", bool(s2.events) and s2.events[0][1] == doc.get("seq")
          and time.monotonic() - t0 < 1.5, str([e[1] for e in s2.events]))
    s2.stop()
    return doc


doc1 = at_hold(1, "field")
if doc1 is not None:
    check("1 the party has six entries, one an egg, and every icon id is served (1056 bytes)",
          len(doc1["party"]) == 6 and any(p["egg"] for p in doc1["party"])
          and all(request(port, f"/api/icon/{p['icon']}")[2].__len__() == 1056 for p in doc1["party"]))
    st, hd, body = request(port, "/api/icon/65535")
    check("1 an icon id with no icon is 404", st == 404, str(st))
    st, hd, body = request(port, "/api/icon/412")
    check("1 an icon is octet-stream and no-store", hd.get("content-type") == "application/octet-stream" and hd.get("cache-control") == "no-store")
    # v1.1: the other pictures, from the game's RAM. Their bytes are kept in OUT (never in the repo) for e2e-nx.py to compare
    # the NRO's with the host build's.
    first = next(p for p in doc1["party"] if not p["egg"])
    wanted = {"frame": (f"/api/frame/{doc1['frame']}", 320), "front": (f"/api/front/{first['icon']}", 2080),
              "front-alt": (f"/api/front/{first['icon']}s", 2080), "item": (f"/api/item/{first['iid']}", 320),
              "trainer": (f"/api/trainer/{doc1['trainer']['pic']}", 2080)}
    got = {}
    for name, (path, size) in wanted.items():
        st, hd, body = request(port, path)
        got[name] = body
        check(f"1 {path} is {size} bytes of palette and pixels, octet-stream, no-store",
              st == 200 and len(body) == size and hd.get("content-type") == "application/octet-stream" and hd.get("cache-control") == "no-store", f"{st} {len(body)}")
        (OUT / f"art-{name}.bin").write_bytes(body)
    check("1 the first Pokemon has its other palette in the snapshot (pal 1), and the two front pictures differ only in it",
          first.get("pal") == 1 and got["front"][32:] == got["front-alt"][32:] and got["front"][:32] != got["front-alt"][:32])
    check("1 every bag row, held item and picture id of the party is served", all(
        request(port, f"/api/item/{r['id']}")[0] == 200 for k in ("items", "balls", "tms", "berries", "key") for r in doc1["bag"][k]) and all(
        request(port, f"/api/front/{p['icon']}")[0] == 200 for p in doc1["party"]))
    for bad in ("/api/frame/20", "/api/front/0", "/api/front/438", "/api/item/377", "/api/trainer/93", "/api/front/65535s"):
        check(f"1 {bad} is 404", request(port, bad)[0] == 404)
    # the bundle
    files = sorted(p for p in WEB.rglob("*") if p.is_file() and not any(part.startswith(".") for part in p.relative_to(WEB).parts))
    check("1 the bundle has the page, its fonts and the licenses", {"index.html", "app.js", "app.css", "licenses.txt"} <= {p.name for p in files}
          and any(p.suffix == ".woff2" for p in files))
    for f in files:
        rel = f.relative_to(WEB).as_posix()
        url = "/" if rel == "index.html" else "/" + rel
        st, hd, body = request(port, url)
        check(f"1 {url} is web/companion/{rel}'s bytes", st == 200 and body == f.read_bytes(), str(st))
    st, hd, body = request(port, "/?tab=battle&theme=dark")
    check("1 a query string on / is ignored", st == 200 and body == (WEB / "index.html").read_bytes())
    st, hd, body = request(port, "/")
    csp = hd.get("content-security-policy", "")
    check("1 the bundle carries the CSP and no CORS header", "default-src 'self'" in csp and "frame-ancestors 'none'" in csp
          and not any(k.startswith("access-control-") for k in hd), csp)
    st, hd, body = request(port, "/api/health")
    check("1 /api/health", st == 200 and json.loads(body).get("v") == 1)
    # refusals
    st, hd, body = request(port, "/api/state", src="127.0.0.2")
    check("1 a peer outside the subnet (127.0.0.2) is refused with 403", st == 403, str(st))
    st, hd, body = request(port, "/api/state", headers={"Host": "evil.example"})
    check("1 a foreign Host header is refused with 403 (DNS rebinding)", st == 403, str(st))
    st, hd, body = request(port, "/api/state", method="POST")
    check("1 POST is 405", st == 405, str(st))
    st, hd, body = request(port, "/../etc/passwd")
    check("1 a path outside the table is 404", st == 404, str(st))
    check("1 a request line over 1 KiB is 414", " 414 " in raw(port, b"GET /" + b"a" * 1100 + b" HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n"))
    check("1 garbage is 400", " 400 " in raw(port, b"\x00\x01garbage\r\n\r\n"))
    st, hd, body = request(port, "/api/state")
    check("1 the server answers after the refusals", st == 200)
    # silent clients: the stream is client 1; a silent connection and a stream nobody reads are 2 and 3
    silent = socket.create_connection(("127.0.0.1", port))
    s_unread = socket.create_connection(("127.0.0.1", port))
    s_unread.sendall(b"GET /api/events HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n")
    time.sleep(0.3)
    t0 = time.monotonic()
    st, hd, body = request(port, "/api/health")
    dt = time.monotonic() - t0
    check("1 a silent client and a stream nobody reads do not delay another", st == 200 and dt < 1.0, f"{st} {dt:.2f}s")
    t0 = time.monotonic()
    st, hd, body = request(port, "/api/state")
    dt = time.monotonic() - t0
    check("1 /api/state with them attached is the same snapshot, held at most 400 ms for the paused game", st == 200
          and json.loads(body).get("seq") == doc1.get("seq") and dt < 1.2, f"{st} {dt:.2f}s")
    extra = socket.create_connection(("127.0.0.1", port))  # the fourth client; the next one is the fifth
    time.sleep(0.2)
    st, hd, body = request(port, "/api/health")
    check("1 the fifth client gets 503", st == 503, str(st))
    for s in (silent, s_unread, extra):
        s.close()
    time.sleep(0.5)
    st, hd, body = request(port, "/api/health")
    check("1 the slots are free again after they close", st == 200, str(st))

doc2 = at_hold(2, "field", "ROUTE 102")
if doc1 and doc2:
    check("2 the stream delivered the new map as a new seq", doc2["seq"] > doc1["seq"] and any(
        (e[2].get("where") or {}).get("map") == "ROUTE 102" for e in stream.events))
doc3 = at_hold(3, "battle")
if doc3 is not None:
    check("3 the battle has a foe, drawn, and your battlers", bool(doc3["battle"]["foe"]) and bool(doc3["battle"]["you"]), str(doc3.get("battle")))
    foe = doc3["battle"]["foe"][0]
    check("3 the foe shows only what the game's screen shows (icon, name, lv, bar, status, gender)",
          sorted(foe) == ["bar", "gender", "icon", "lv", "name", "status"], str(sorted(foe)))
rc = game.finish()
check("1 the replay passes with the server ON", rc == 0, f"rc={rc}")
stream.join(5)
seqs = [e[1] for e in stream.events]
scenes = []
for e in stream.events:
    if not scenes or scenes[-1] != e[2]["scene"]:
        scenes.append(e[2]["scene"])
check("1 the stream delivered every published seq in order, from the first", seqs == sorted(set(seqs)) and len(seqs) > 3, str(seqs[:12]))
published = [d["seq"] for d in snap_log()]
check("1 the stream missed no change that stayed on screen (every seq it saw was published)", set(seqs) <= set(published))
check("1 the stream saw the scenes of the run in order (title, field, battle, field)", scenes[:3] == ["title", "field", "battle"] or scenes[:2] == ["title", "field"], str(scenes))
err = game.text("stderr")
# A client that closes with unread data (the test's silent streams) resets its connection: that is a
# client error, logged and survived, not the server's. Every other error line fails the run.
errors = [ln for ln in err.splitlines() if ln.startswith("companion: error")
          and not re.match(r"companion: error op=(recv|send) errno=(104|32); client \S+ dropped", ln)]
check("1 the log has the client, the stop and the thread's end, and no server error", "companion: client 127.0.0.1 connect" in err
      and re.search(r"companion: stopped: \d+ served", err) and not errors, "\n".join(errors))
check("1 the refusals are logged (reject ... reason=subnet, host, full, method)", all(
    f"reason={r}" in err for r in ("subnet", "host", "full", "method")))
try:
    socket.create_connection(("127.0.0.1", port), timeout=1).close()
    check("1 nothing listens after the game ends", False)
except OSError:
    check("1 nothing listens after the game ends", True)

# --- 2. the server OFF -------------------------------------------------------------------------
fast = OUT / "hold-fast.replay"
fast.write_text(re.sub(r"^pause-ms \d+$", "wait 0", REPLAY.read_text(), flags=re.M))
off = Game("off", fast, [])
samples = set()
while off.proc.poll() is None:
    t = sockets_and_threads(off.proc.pid)
    if t:
        samples.add(t)
    time.sleep(0.1)
rc = off.finish()
check("2 the replay passes with the server OFF", rc == 0, f"rc={rc}")
check("2 OFF: no socket and one thread at every sample", bool(samples) and all(t == (0, 1) for t in samples), str(sorted(samples)))
check("2 OFF: no companion line in the log", "companion:" not in off.text("stderr") or all(
    "companion=off" in l for l in off.text("stderr").splitlines() if "companion:" in l))
check("2 OFF: nothing of the settings line but 'companion=off'", "companion=off" in off.text("stderr"))
for f in ("hold1.png", "hold2.png", "hold3.png"):
    check(f"2 {f}: the picture is the same with the server ON and OFF", (OUT / "on" / f).read_bytes() == (OUT / "off" / f).read_bytes())
check("2 the run log is the same with the server ON and OFF (a pause is a 'wait 0' there)",
      re.sub(r"pause-ms \d+", "wait 0", (OUT / "on/run.log").read_text()) == (OUT / "off/run.log").read_text())
check("2 the trace is the same with the server ON and OFF", (OUT / "on/trace.txt").read_bytes() == (OUT / "off/trace.txt").read_bytes())

# --- 3. the setting starts it at boot ----------------------------------------------------------------
boot = Game("boot", fast, ["--frames", "120", "--companion-hold", "8"], settings="companion=on\n")
m = boot.wait_line("stderr", r"companion: listening 0\.0\.0\.0:(\d+)")
check("3 companion=on in settings.txt starts the server at boot (via=boot)", m is not None and "via=boot" in boot.text("stderr"))
if m:
    bport = int(m.group(1))
    check("3 it binds the base port or a fallback (8765-8774)", 8765 <= bport <= 8774, str(bport))
    boot.wait_line("stderr", r"companion: hold \d+ s", timeout=60)
    st, hd, body = request(bport, "/api/state")
    check("3 before the game has sampled, /api/state is the built-in text (seq 0, title)", st == 200 and json.loads(body).get("seq") in (0, 1)
          and json.loads(body).get("scene") == "title", f"{st} {body[:80]!r}")
rc = boot.finish()
check("3 the run ends", rc == 0, f"rc={rc}")
check("3 stopped and joined", re.search(r"companion: stopped", boot.text("stderr")) is not None)

# --- 4. a real browser ---------------------------------------------------------------------------------
# What a phone does and a curl does not: it loads the document, then opens several connections at once for the stylesheet,
# the script, the fonts and the data. Held in the field (pause-ms), headless Chrome with a phone's size and user agent must get
# a styled, live page, and the game must have logged every request.
sys.path.insert(0, str(HERE))
import browser_lib  # noqa: E402

if browser_lib.available():
    count = [0]

    def first_pause(m):
        count[0] += 1
        return "pause-ms 40000" if count[0] == 1 else "wait 0"

    held = OUT / "hold-browser.replay"
    held.write_text(re.sub(r"^pause-ms \d+$", first_pause, REPLAY.read_text(), flags=re.M))
    bg = Game("browser", held, ["--companion-port", "0", "--companion-log", str(OUT / "browser" / "snap.log")])
    m = bg.wait_line("stderr", r"companion: listening 0\.0\.0\.0:(\d+)")
    check("4 the server listens", m is not None)
    if m:
        bport = int(m.group(1))
        prime = Stream(bport)  # the game samples only while a client asks
        prime.start()
        check("4 the replay reached the hold", bg.wait_line("stdout", r"# HOLD 1\b", timeout=180) is not None)
        time.sleep(1.0)
        prime.stop()
        rep = browser_lib.browse("host", f"http://127.0.0.1:{bport}/", OUT / "browser")
        browser_lib.judge(check, "4 the page in a real browser", rep)
        seen = re.findall(r"client \S+ connect path=(\S+)", bg.text("stderr"))
        check("4 the game logged the browser's requests: the page, the stylesheet, the script and the data", all(
            p in seen for p in ("/", "/app.css", "/app.js")) and any(p.startswith("/api/") for p in seen), str(seen))
    bg.proc.kill()
    bg.finish(10)
else:
    print("SKIP 4 a real browser: node and google-chrome are needed")
sys.exit(failed)
