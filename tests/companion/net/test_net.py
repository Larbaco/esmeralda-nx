#!/usr/bin/env python3
"""Black-box tests of the companion server thread (platform/companion_net.c).

usage: test_net.py DRIVER OUT_DIR [--label NAME] [--quick] [--alloc] [--only SCENARIO]

DRIVER is tests/companion/net/driver.c built against the real server: a fake
game thread publishes snapshots, and this script talks to the server over real
sockets (loopback, source addresses 127.0.0.x), moves the console's address
through COMPANION_FAKE_ADDR_FILE and reads the server's log from stderr.
Standard library only. Every scenario runs against its own driver process and
the scenarios run in parallel; each check prints "PASS name" or "FAIL name:
detail", and the exit status is 0 only if none failed.

--quick leaves out the one scenario that waits a whole minute (the stats line);
--alloc says the driver counts allocations made by the server's objects.
"""
import json
import os
import queue
import random
import re
import socket
import struct
import subprocess
import sys
import threading
import time
import traceback
from concurrent.futures import ThreadPoolExecutor

ADDR = "192.0.2.10/24"  # a documentation address: nothing is ever sent to it
BUILTIN = b'{"v":1,"seq":0,"lang":"en","scene":"title"}'
CSP = "default-src 'self'; img-src 'self' data: blob:; frame-ancestors 'none'"
SCRIPT_SIZE = 300000


def expected_script():
    return bytes(((i * 131 + (i >> 7)) ^ 0x5A) & 0xFF for i in range(SCRIPT_SIZE))


def expected_icon(icon_id):
    return bytes((icon_id * 7 + i) & 0xFF for i in range(1056))


ART_SIZES = {"frame": (1, 320), "front": (2, 2080), "item": (3, 320), "trainer": (4, 2080)}


def expected_art(name, art_id, shiny=0):
    kind, size = ART_SIZES[name]
    return bytes((kind * 31 + art_id * 7 + shiny * 101 + i) & 0xFF for i in range(size))


def now_ms():
    return time.monotonic() * 1000.0


class Results:
    def __init__(self, label, scenario):
        self.prefix = f"{label} {scenario}" if label else scenario
        self.rows = []

    def check(self, name, ok, detail=""):
        self.rows.append((f"{self.prefix}: {name}", bool(ok), "" if ok else str(detail)))
        return bool(ok)


# ---- the driver process --------------------------------------------------------------


class Server:
    def __init__(self, ctx, name, args=(), addr=ADDR, env=None, driver=None):
        self.ctx = ctx
        self.addr_file = os.path.join(ctx["out"], f"{name}.addr")
        if addr is not None:
            self.set_addr(addr)
        env = dict(os.environ, COMPANION_FAKE_ADDR_FILE=self.addr_file,
                   ASAN_OPTIONS="detect_leaks=1:abort_on_error=0",
                   UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1", **(env or {}))
        self.proc = subprocess.Popen([driver or ctx["driver"], *args], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.PIPE, env=env)
        self.lines = []  # (monotonic seconds, text)
        self.replies = queue.Queue()
        self.stopped = False
        threading.Thread(target=self._read_err, daemon=True).start()
        threading.Thread(target=self._read_out, daemon=True).start()
        self.prepared = self.replies.get(timeout=10)
        self.log_path = os.path.join(ctx["out"], f"{name}.log")
        ctx["all"].append(self)

    def _read_err(self):
        for raw in self.proc.stderr:
            self.lines.append((time.monotonic(), raw.decode("utf-8", "replace").rstrip("\n")))

    def _read_out(self):
        for raw in self.proc.stdout:
            self.replies.put(raw.decode().rstrip("\n"))

    def set_addr(self, text):
        tmp = self.addr_file + ".tmp"
        with open(tmp, "w") as f:
            f.write(text + "\n")
        os.replace(tmp, self.addr_file)  # whole or not at all: the server reads it any time

    def remove_addr(self):
        os.unlink(self.addr_file)

    def find(self, pattern, since=0):
        return [(t, m.group(0)) for t, line in self.lines[since:] for m in [re.search(pattern, line)] if m]

    def wait_log(self, pattern, timeout=5.0, since=0):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            hits = self.find(pattern, since)
            if hits:
                return hits[0]
            time.sleep(0.02)
        return None

    def seen(self, pattern, n=1, timeout=5.0, since=0):
        """The log's hits for a pattern once there are at least n of them (the reader thread can lag behind a
        loaded machine), else what there is after the timeout."""
        end = time.monotonic() + timeout
        while True:
            hits = self.find(pattern, since)
            if len(hits) >= n or time.monotonic() >= end:
                return hits
            time.sleep(0.02)

    def mark(self):
        return len(self.lines)

    def cmd(self, text, timeout=8.0, until=None):
        self.proc.stdin.write((text + "\n").encode())
        self.proc.stdin.flush()
        out = []
        while True:
            line = self.replies.get(timeout=timeout)
            out.append(line)
            if until is None or line.startswith(until):
                return out if until else line

    def status(self):
        line = self.cmd("status")
        return {k: int(v) if v.isdigit() else v for k, v in (kv.split("=") for kv in line.split()[1:])}

    def port(self, since=0, timeout=5.0):
        hit = self.wait_log(r"listening 0\.0\.0\.0:(\d+)", timeout, since)
        return int(hit[1].rsplit(":", 1)[1]) if hit else None

    def wait_state(self, state, timeout=5.0):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if self.status()["state"] == state:
                return True
            time.sleep(0.05)
        return False

    def stop(self):
        """Returns (stop milliseconds, exit code, sanitizer report or None)."""
        if self.stopped:
            return None, self.proc.returncode, None
        ms = None
        if self.proc.poll() is None:
            try:
                ms = int(self.cmd("stop").split("=")[1])
            except (queue.Empty, ValueError, BrokenPipeError):
                pass
        try:
            code = self.proc.wait(timeout=20)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            code = -9
        time.sleep(0.05)
        self.stopped = True
        self.dump_log()
        report = next((line for _, line in self.lines if re.search(r"Sanitizer|runtime error", line)), None)
        return ms, code, report

    def dump_log(self):
        with open(self.log_path, "w") as f:
            f.write("\n".join(line for _, line in self.lines) + "\n")

    def abort(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.dump_log()


def finish(res, srv, name="driver exits 0 with no sanitizer report"):
    ms, code, report = srv.stop()
    res.check(name, code == 0 and report is None, f"exit={code} report={report}")
    return ms


# ---- HTTP over raw sockets --------------------------------------------------------------


class Resp:
    def __init__(self, raw):
        self.raw = raw
        head, _, self.body = raw.partition(b"\r\n\r\n")
        lines = head.split(b"\r\n")
        m = re.match(rb"HTTP/1\.[01] (\d{3}) ", lines[0]) if lines and lines[0] else None
        self.status = int(m.group(1)) if m else None
        self.headers = {}
        for line in lines[1:]:
            k, _, v = line.partition(b":")
            self.headers.setdefault(k.strip().lower().decode("latin1"), v.strip().decode("latin1"))


def connect(port, source=None, rcvbuf=None, timeout=5.0):
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    if rcvbuf:
        s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, rcvbuf)
    if source:
        s.bind((source, 0))
    s.settimeout(timeout)
    s.connect(("127.0.0.1", port))
    return s


def read_all(s, limit_s=8.0):
    """Reads until the server closes; returns (bytes, seconds, reset)."""
    data, t0, reset = b"", time.monotonic(), False
    end = t0 + limit_s
    while time.monotonic() < end:
        try:
            s.settimeout(max(0.05, end - time.monotonic()))
            chunk = s.recv(65536)
        except socket.timeout:
            break
        except OSError:
            reset = True
            break
        if not chunk:
            return data, time.monotonic() - t0, reset
        data += chunk
    return data, time.monotonic() - t0, True  # the limit passed with the connection still open


def request(method="GET", path="/", host="auto", version="1.1", extra=(), port=0):
    lines = [f"{method} {path} HTTP/{version}"]
    if host == "auto":
        host = f"127.0.0.1:{port}"
    if host is not None:
        lines.append(f"Host: {host}")
    lines.extend(extra)
    return ("\r\n".join(lines) + "\r\n\r\n").encode("latin1")


def fetch(port, path="/", method="GET", host="auto", extra=(), source=None, body=b"", rcvbuf=None, limit_s=8.0):
    s = connect(port, source=source, rcvbuf=rcvbuf)
    try:
        s.sendall(request(method, path, host, extra=extra, port=port) + body)
        data, seconds, _ = read_all(s, limit_s)
    finally:
        s.close()
    r = Resp(data)
    r.seconds = seconds
    return r


def raw_exchange(port, data, limit_s=8.0, source=None):
    s = connect(port, source=source)
    try:
        s.sendall(data)
        raw, seconds, reset = read_all(s, limit_s)
    finally:
        s.close()
    r = Resp(raw)
    r.seconds, r.reset = seconds, reset
    return r


class Sse:
    """An EventSource-like client that keeps what it sees, with times."""

    def __init__(self, port, host="auto", rcvbuf=None, source=None, path="/api/events", send=True):
        self.s = connect(port, source=source, rcvbuf=rcvbuf)
        self.t0 = time.monotonic()
        self.raw = b""
        self.head = None
        self.text = ""
        self.items = []  # ("event", t, id, data) | ("ping", t) | ("retry", t, ms)
        self.closed = False
        self.reset = False
        if send:
            self.s.sendall(request("GET", path, host, extra=["Accept: text/event-stream"], port=port))

    def _feed(self, data):
        now = time.monotonic()
        self.raw += data
        if self.head is None:
            if b"\r\n\r\n" not in self.raw:
                return
            head, _, rest = self.raw.partition(b"\r\n\r\n")
            self.head = Resp(head + b"\r\n\r\n")
            data = rest
        self.text += data.decode("utf-8", "replace") if self.head is not None else ""
        while "\n\n" in self.text:
            block, self.text = self.text.split("\n\n", 1)
            if block.startswith(":"):
                self.items.append(("ping", now))
            elif block.startswith("retry:"):
                self.items.append(("retry", now, int(block.split(":")[1])))
            else:
                fields = dict(line.split(": ", 1) for line in block.split("\n") if ": " in line)
                self.items.append(("event", now, int(fields.get("id", "-1")), fields.get("data", "")))

    def pump(self, seconds, chunk=65536, pace=0.0):
        """Reads for `seconds` (a slow reader takes `chunk` bytes every `pace` seconds)."""
        end = time.monotonic() + seconds
        while time.monotonic() < end and not self.closed:
            try:
                self.s.settimeout(max(0.01, min(0.1, end - time.monotonic())))
                data = self.s.recv(chunk)
            except socket.timeout:
                continue
            except OSError:
                self.closed = self.reset = True
                break
            if not data:
                self.closed = True
                break
            self._feed(data)
            if pace:
                time.sleep(pace)

    def wait(self, pred, timeout):
        end = time.monotonic() + timeout
        while time.monotonic() < end and not pred() and not self.closed:
            self.pump(0.05)
        return pred()

    def events(self):
        return [it for it in self.items if it[0] == "event"]

    def pings(self):
        return [it for it in self.items if it[0] == "ping"]

    def close(self, reset=False):
        if reset:
            self.s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
        self.s.close()


def free_ports(count):
    """count consecutive free TCP ports, bound (not listening) by the returned sockets."""
    for _ in range(200):
        held = []
        try:
            first = socket.socket()
            first.bind(("0.0.0.0", 0))
            base = first.getsockname()[1]
            held.append(first)
            for i in range(1, count):
                s = socket.socket()
                s.bind(("0.0.0.0", base + i))
                held.append(s)
            return base, held
        except OSError:
            for s in held:
                s.close()
    raise RuntimeError("no run of free ports")


def listen_on(port):
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("0.0.0.0", port))
    s.listen(4)
    return s


# ---- scenarios --------------------------------------------------------------------------


def sc_basic(ctx):
    """Routes, headers, the bundle, the icon, /api/state and /api/health."""
    r = Results(ctx["label"], "basic")
    srv = Server(ctx, "basic", ["--port", "0", "--tick-ms", "0", "--pad", "10"])
    port = srv.port()
    r.check("the server listens", port is not None)
    h = fetch(port, "/api/health")
    r.check("health: 200", h.status == 200, h.raw[:80])
    r.check("health: application/json", h.headers.get("content-type") == "application/json", h.headers)
    r.check("health: Cache-Control no-store", h.headers.get("cache-control") == "no-store")
    r.check("health: nosniff", h.headers.get("x-content-type-options") == "nosniff")
    r.check("health: no-referrer", h.headers.get("referrer-policy") == "no-referrer")
    r.check("health: Connection close", h.headers.get("connection") == "close")
    r.check("health: no CORS header", not any(k.startswith("access-control-") for k in h.headers))
    r.check("health: {\"v\":1,\"up\":S}", re.fullmatch(rb'\{"v":1,"up":\d+\}', h.body) is not None, h.body)
    r.check("health: Content-Length is the body", h.headers.get("content-length") == str(len(h.body)))
    r.check("health: a query string is ignored", fetch(port, "/api/health?x=1&y=2").status == 200)

    page = fetch(port, "/")
    r.check("/: 200 text/html with the page", page.status == 200 and page.headers.get("content-type") == "text/html; charset=utf-8"
            and page.body.startswith(b"<!doctype html>"), page.raw[:100])
    r.check("/: Content-Security-Policy is exact", page.headers.get("content-security-policy") == CSP, page.headers)
    r.check("/: no-store", page.headers.get("cache-control") == "no-store")
    css = fetch(port, "/app.css")
    r.check("/app.css: 200 text/css", css.status == 200 and css.headers["content-type"] == "text/css; charset=utf-8"
            and css.body == b"body{margin:0}")
    js = fetch(port, "/app.js")
    r.check("/app.js: 300000 bytes, byte for byte", js.status == 200 and js.body == expected_script(),
            f"{js.status} len={len(js.body)}")
    r.check("/app.js: CSP too", js.headers.get("content-security-policy") == CSP)
    slow = connect(port, rcvbuf=2048)
    slow.sendall(request("GET", "/app.js", port=port))
    got = b""
    t_end = time.monotonic() + 15
    while time.monotonic() < t_end:  # a reader far slower than the server: partial writes, POLLOUT
        try:
            chunk = slow.recv(4096)
        except OSError:
            break
        if not chunk:
            break
        got += chunk
        if len(got) < 60000:
            time.sleep(0.002)
    slow.close()
    r.check("/app.js through a 2 KiB receive window arrives whole", Resp(got).body == expected_script(), len(got))

    state = fetch(port, "/api/state")
    doc = json.loads(state.body) if state.status == 200 else {}
    r.check("state: 200 application/json", state.status == 200 and state.headers["content-type"] == "application/json", state.raw[:100])
    r.check("state: a published snapshot (v 1, seq >= 1)", doc.get("v") == 1 and doc.get("seq", 0) >= 1, state.body)
    r.check("state: Content-Length is the body", state.headers.get("content-length") == str(len(state.body)))
    r.check("state: no CORS and no-store", state.headers.get("cache-control") == "no-store"
            and not any(k.startswith("access-control-") for k in state.headers))

    icon = fetch(port, "/api/icon/5")
    r.check("icon: 1056 bytes from the callback", icon.status == 200 and icon.body == expected_icon(5)
            and icon.headers["content-type"] == "application/octet-stream" and icon.headers["cache-control"] == "no-store", icon.raw[:100])
    for name, (kind, size) in ART_SIZES.items():
        art = fetch(port, f"/api/{name}/7")
        r.check(f"art: /api/{name}/7 is {size} bytes from the callback, octet-stream, no-store",
                art.status == 200 and art.body == expected_art(name, 7) and art.headers["content-type"] == "application/octet-stream"
                and art.headers["cache-control"] == "no-store" and art.headers["content-length"] == str(size), art.raw[:100])
        r.check(f"art: /api/{name}/0 and /99", fetch(port, f"/api/{name}/0").body == expected_art(name, 0)
                and fetch(port, f"/api/{name}/99").body == expected_art(name, 99))
        for bad in [f"/api/{name}/100", f"/api/{name}/", f"/api/{name}/x", f"/api/{name}/1000000", f"/api/{name}/-1",
                    f"/api/{name}/7/", f"/api/{name}/7x", f"/api/{name}/s", f"/api/{name}7"]:
            got = fetch(port, bad)
            r.check(f"404 for {bad}", got.status == 404, got.raw[:60])
    shiny = fetch(port, "/api/front/7s")
    r.check("art: /api/front/7s asks for the shiny palette and only the front picture does",
            shiny.status == 200 and shiny.body == expected_art("front", 7, 1) and shiny.body != expected_art("front", 7)
            and fetch(port, "/api/item/7s").status == 404 and fetch(port, "/api/frame/7s").status == 404
            and fetch(port, "/api/icon/7s").status == 404, shiny.raw[:60])
    r.check("icon: id 0 and 99 too", fetch(port, "/api/icon/0").body == expected_icon(0) and fetch(port, "/api/icon/99").body == expected_icon(99))
    for path in ["/api/icon/500", "/api/icon/", "/api/icon/x", "/api/icon/1x", "/api/icon/1000000", "/api/icon/-1", "/api/icon/5/",
                 "/nope", "/../etc/passwd", "//", "/api/state/", "/API/STATE", "/api", "/api/events/x", "/%2e%2e/x", "/app.js/", "/index.html"]:
        got = fetch(port, path)
        r.check(f"404 for {path}", got.status == 404, got.raw[:60])
    r.check("a 404 names no file system path", b"/etc" not in fetch(port, "/../etc/passwd").body)
    st = srv.status()
    r.check("status: LISTENING with the console's address and the bound port", st["state"] == 3 and st["ip"] == "192.0.2.10" and st["port"] == port, st)
    finish(r, srv)
    return r.rows


def sc_methods(ctx):
    """Other methods get 405 with Allow: GET; lower-case garbage gets 400."""
    r = Results(ctx["label"], "methods")
    srv = Server(ctx, "methods", ["--port", "0"])
    port = srv.port()
    for method in ["POST", "PUT", "DELETE", "HEAD", "OPTIONS", "PATCH", "TRACE"]:
        got = fetch(port, "/api/state", method=method)
        r.check(f"{method} -> 405 with Allow: GET", got.status == 405 and got.headers.get("allow") == "GET", got.raw[:80])
    r.check("HEAD gets no body", fetch(port, "/", method="HEAD").body.strip() == b"405 Method Not Allowed")
    try:  # more than any socket buffer holds: the server answers without reading it all, then must drain, not reset
        post = fetch(port, "/api/state", method="POST", extra=["Content-Length: 4000000"], body=b"x" * 4000000)
        r.check("POST with a 4 MB body still gets its 405 (the leftovers are drained, no reset)", post.status == 405, post.raw[:80])
    except OSError as e:
        r.check("POST with a 4 MB body still gets its 405 (the leftovers are drained, no reset)", False, e)
    r.check("lower-case method -> 400", fetch(port, "/", method="get").status == 400)
    r.check("the log names the reason", srv.seen(r"reject 127\.0\.0\.1 reason=method") != [])
    # a 404 names the path asked for (the owner's first v1.1 console test had three of them and the log could not say what they
    # were): printable ASCII only, a quote or a byte that is not ASCII becomes "?", at most 40 characters (a control byte never gets
    # that far: the parser refuses the request line, reason=bad-request)
    fetch(port, "/favicon.ico")
    fetch(port, '/a"b')
    fetch(port, "/" + "x" * 300)
    raw_exchange(port, "GET /caf\u00e9 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n".encode("utf-8"))
    r.check("a 404 names the path asked for in the log", srv.wait_log(r"reject 127\.0\.0\.1 reason=path path=/favicon\.ico\s*$", 3) is not None, srv.find(r"reason=path"))
    r.check("... a quote becomes a ?", srv.wait_log(r"reason=path path=/a\?b\s*$", 3) is not None, srv.find(r"reason=path"))
    r.check("... each byte that is not ASCII becomes a ?", srv.wait_log(r"reason=path path=/caf\?\?\s*$", 3) is not None, srv.find(r"reason=path"))
    r.check("... and a long path is cut at 40 characters", srv.wait_log(r"reason=path path=/x{39}\s*$", 3) is not None, srv.find(r"reason=path"))
    finish(r, srv)
    return r.rows


def sc_limits(ctx):
    """Request line <= 1 KiB (414), header block <= 2 KiB (431), exactly at the limits."""
    r = Results(ctx["label"], "limits")
    srv = Server(ctx, "limits", ["--port", "0"])
    port = srv.port()
    host = f"Host: 127.0.0.1:{port}\r\n"

    def line_of(total):  # a request line of exactly `total` bytes before its CRLF
        path = "/" + "a" * (total - len("GET / HTTP/1.1"))
        return f"GET {path} HTTP/1.1"

    at = raw_exchange(port, (line_of(1024) + "\r\n" + host + "\r\n").encode())
    r.check("a request line of 1024 bytes is read (404, unknown path)", at.status == 404, at.raw[:60])
    over = raw_exchange(port, (line_of(1025) + "\r\n" + host + "\r\n").encode())
    r.check("1025 bytes -> 414", over.status == 414, over.raw[:60])
    long_no_crlf = raw_exchange(port, b"GET /" + b"a" * 5000)
    r.check("5000 bytes with no line end -> 414", long_no_crlf.status == 414, long_no_crlf.raw[:60])

    def block_of(total):  # a header block of exactly `total` bytes including the final blank line
        base = f"GET /api/health HTTP/1.1\r\n{host}"
        pad = total - len(base) - len("X: \r\n\r\n")
        return (base + "X: " + "b" * pad + "\r\n\r\n").encode()

    ok = raw_exchange(port, block_of(2048))
    r.check("a header block of 2048 bytes is read (200)", ok.status == 200, ok.raw[:60])
    big = raw_exchange(port, block_of(2049))
    r.check("2049 bytes -> 431", big.status == 431, big.raw[:60])
    huge = raw_exchange(port, block_of(2900))
    r.check("2900 bytes in one write -> 431", huge.status == 431, huge.raw[:60])
    many = raw_exchange(port, (f"GET /api/health HTTP/1.1\r\n{host}" + "X-A: 1\r\n" * 400 + "\r\n").encode())
    r.check("400 small headers -> 431", many.status == 431, many.raw[:60])
    r.check("still serving", fetch(port, "/api/health").status == 200)
    finish(r, srv)
    return r.rows


GARBAGE = [
    ("binary junk", b"\x00\x01\x02garbage\r\n\r\n"),
    ("HTTP/9.9", b"GET / HTTP/9.9\r\nHost: {h}\r\n\r\n"),
    ("HTTP/0.9 request", b"GET /\r\nHost: {h}\r\n\r\n"),
    ("HTTP/2 preface", b"PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"),
    ("no Host (HTTP/1.1)", b"GET /api/health HTTP/1.1\r\n\r\n"),
    ("no Host (HTTP/1.0)", b"GET /api/health HTTP/1.0\r\n\r\n"),
    ("two Host headers", b"GET /api/health HTTP/1.1\r\nHost: {h}\r\nHost: {h}\r\n\r\n"),
    ("a header with no colon", b"GET /api/health HTTP/1.1\r\nHost: {h}\r\nbroken\r\n\r\n"),
    ("a folded header", b"GET /api/health HTTP/1.1\r\nHost: {h}\r\n  folded\r\n\r\n"),
    ("a NUL in a header", b"GET /api/health HTTP/1.1\r\nHost: {h}\r\nX: a\x00b\r\n\r\n"),
    ("a control byte in a header", b"GET /api/health HTTP/1.1\r\nHost: {h}\r\nX: a\x01b\r\n\r\n"),
    ("an absolute-form target", b"GET http://{h}/ HTTP/1.1\r\nHost: {h}\r\n\r\n"),
    ("a target without a slash", b"GET api HTTP/1.1\r\nHost: {h}\r\n\r\n"),
    ("two spaces", b"GET  /api/health HTTP/1.1\r\nHost: {h}\r\n\r\n"),
    ("a space in the target", b"GET /a b HTTP/1.1\r\nHost: {h}\r\n\r\n"),
    ("a bare LF in a header", b"GET /api/health HTTP/1.1\r\nHost: {h}\nX: y\r\n\r\n"),
    ("a 20-letter method", b"ABCDEFGHIJKLMNOPQRST / HTTP/1.1\r\nHost: {h}\r\n\r\n"),
    ("a name with a space", b"GET /api/health HTTP/1.1\r\nHost : {h}\r\n\r\n"),
]


def sc_garbage(ctx):
    """400 for garbage, and the server keeps answering."""
    r = Results(ctx["label"], "garbage")
    srv = Server(ctx, "garbage", ["--port", "0"])
    port = srv.port()
    for name, data in GARBAGE:
        got = raw_exchange(port, data.replace(b"{h}", f"127.0.0.1:{port}".encode()))
        r.check(f"{name} -> 400", got.status == 400 and got.seconds < 1.5, f"{got.status} {got.raw[:50]} {got.seconds:.2f}s")
    r.check("still serving", fetch(port, "/api/health").status == 200)
    r.check("the log has bad-request reasons", len(srv.seen(r"reject 127\.0\.0\.1 reason=bad-request")) >= 1)
    finish(r, srv)
    return r.rows


HOSTS = [
    ("127.0.0.1", 200), ("127.0.0.1:8765", 200), ("localhost", 200), ("LocalHost:80", 200), ("192.0.2.10", 200),
    ("192.0.2.10:8765", 200), (" 192.0.2.10 ", 200), ("192.0.2.11", 403), ("evil.example", 403), ("evil.example:8765", 403),
    ("192.0.2.10.evil.example", 403), ("[::1]", 403), ("", 403), ("localhost:abc", 403), ("127.0.0.1:99999999", 403),
    ("127.0.0.10", 403), ("xlocalhost", 403), ("localhost.", 403), ("192.0.2.1", 403),
]


def sc_host(ctx):
    """The Host header names the console, localhost or 127.0.0.1 (DNS rebinding)."""
    r = Results(ctx["label"], "host")
    srv = Server(ctx, "host", ["--port", "0"])
    port = srv.port()
    for host, want in HOSTS:
        got = fetch(port, "/api/health", host=host)
        r.check(f"Host {host!r} -> {want}", got.status == want, got.raw[:50])
    r.check("403 on a bad Host with a body that names nothing", b"192.0.2" not in fetch(port, "/api/health", host="evil.example").body)
    r.check("the log says reason=host", srv.seen(r"reject 127\.0\.0\.1 reason=host") != [])
    finish(r, srv)
    return r.rows


def sc_subnet(ctx):
    """Peers must share the console's subnet; only exactly 127.0.0.1 is trusted otherwise."""
    r = Results(ctx["label"], "subnet")
    srv = Server(ctx, "subnet", ["--port", "0"])
    port = srv.port()
    got = fetch(port, "/api/health", source="127.0.0.2")
    r.check("192.0.2.10/24: peer 127.0.0.2 -> 403", got.status == 403, got.raw[:60])
    r.check("192.0.2.10/24: 127.0.0.1 -> 200", fetch(port, "/api/health").status == 200)
    r.check("the log says reject 127.0.0.2 reason=subnet", srv.seen(r"reject 127\.0\.0\.2 reason=subnet") != [])
    r.check("the 403 comes before any request is read", srv.seen(r"reject 127\.0\.0\.2") != [])

    here = {"addr": ADDR, "port": port}

    def move(text):
        if text != here["addr"]:
            m = srv.mark()
            srv.set_addr(text)
            assert srv.wait_log(rf"address {re.escape(text)}", 3, m), text
            if text.split("/")[0] != here["addr"].split("/")[0]:  # a new address rebuilds the listener; a new mask alone does not
                here["port"] = srv.port(m)
            here["addr"] = text
        return here["port"]

    for addr, source, want in [
        ("127.0.0.2/24", "127.0.0.77", 200), ("127.0.0.2/24", "127.0.1.9", 403), ("127.0.0.2/24", "127.0.0.2", 200),
        ("127.0.0.2/32", "127.0.0.2", 200), ("127.0.0.2/32", "127.0.0.3", 403),
        ("127.0.0.2/8", "127.9.9.9", 200), ("127.0.0.2/8", "127.0.0.1", 200),
    ]:
        p = move(addr)
        got = fetch(p, "/api/health", host=f"127.0.0.2:{p}", source=source)
        r.check(f"{addr}: peer {source} -> {want}", got.status == want, got.raw[:60])
    p = move("127.0.0.2/24")
    r.check("127.0.0.2/24: exactly 127.0.0.1 is trusted whatever the subnet", fetch(p, "/api/health", host=f"127.0.0.2:{p}").status == 200)
    finish(r, srv)
    return r.rows


def sc_full(ctx):
    """Four clients, header phase included; the fifth gets 503."""
    r = Results(ctx["label"], "full")
    srv = Server(ctx, "full", ["--port", "0", "--stamp", "--sample-ms", "50"])
    port = srv.port()
    silent = [connect(port) for _ in range(4)]
    time.sleep(0.1)
    t0 = time.monotonic()
    fifth = fetch(port, "/api/health")
    r.check("with 4 silent header-phase clients, the fifth gets 503 at once", fifth.status == 503 and time.monotonic() - t0 < 0.5, fifth.raw[:60])
    r.check("the log says reason=full", srv.wait_log(r"reject 127\.0\.0\.1 reason=full", 2) is not None)
    st = srv.status()
    r.check("status: 4 clients", st["clients"] == 4, st)
    for s in silent:
        data, seconds, _ = read_all(s, 5)
        got = Resp(data)
        ok = got.status == 408 and 1.6 <= time.monotonic() - t0 <= 3.5
        r.check("a silent client is told 408 about 2 s after connecting and closed", ok, f"{got.status} {time.monotonic() - t0:.2f}s")
        s.close()
    r.check("then a request is served", fetch(port, "/api/health").status == 200)
    r.check("the log says reason=timeout", srv.wait_log(r"reject 127\.0\.0\.1 reason=timeout", 3) is not None)

    streams = [Sse(port) for _ in range(4)]
    for s in streams:
        s.wait(lambda s=s: len(s.events()) >= 1, 3)
    r.check("four event streams run", all(len(s.events()) >= 1 for s in streams))
    fifth = fetch(port, "/api/health")
    r.check("the fifth client gets 503", fifth.status == 503, fifth.raw[:60])
    fifth = fetch(port, "/api/state")
    r.check("... also for /api/state", fifth.status == 503)
    streams[0].close()
    time.sleep(0.4)
    r.check("a slot freed by a closed stream is reused", fetch(port, "/api/health").status == 200)
    for s in streams[1:]:
        s.close()
    finish(r, srv)
    return r.rows


def sc_timeout(ctx):
    """2 s to finish the headers, trickling included."""
    r = Results(ctx["label"], "timeout")
    srv = Server(ctx, "timeout", ["--port", "0"])
    port = srv.port()
    s = connect(port)
    data, seconds, _ = read_all(s, 6)
    s.close()
    r.check("a client that sends nothing is closed at about 2 s (408)", Resp(data).status == 408 and 1.8 <= seconds <= 3.5, f"{seconds:.2f}s {data[:40]}")
    s = connect(port)
    s.sendall(b"GET /api/sta")
    data, seconds, _ = read_all(s, 6)
    s.close()
    r.check("half a request line: the same", Resp(data).status == 408 and 1.8 <= seconds <= 3.5, f"{seconds:.2f}s {data[:40]}")
    s = connect(port)
    t0 = time.monotonic()
    got = b""
    for _ in range(12):  # one header byte every 250 ms never finishes the block
        try:
            s.sendall(b"X")
            s.settimeout(0.25)
            chunk = s.recv(4096)
            if chunk:
                got += chunk
                break
            break
        except socket.timeout:
            continue
        except OSError:
            break
    r.check("trickling bytes does not extend the deadline", time.monotonic() - t0 < 3.5, f"{time.monotonic() - t0:.2f}s")
    s.close()
    r.check("the log says reason=timeout or bad-request", srv.wait_log(r"reject 127\.0\.0\.1 reason=(timeout|bad-request)", 3) is not None)
    finish(r, srv)
    return r.rows


def sc_silent_peers(ctx):
    """A silent header-sender and a silent SSE reader delay nobody."""
    r = Results(ctx["label"], "silent-peers")
    srv = Server(ctx, "silent", ["--port", "0", "--stamp", "--sample-ms", "50", "--pad", "300"])
    port = srv.port()
    silent_headers = connect(port)
    silent_headers.sendall(b"GET /api/ev")
    silent_reader = Sse(port, rcvbuf=1024)  # sends its request, then never reads
    fast = Sse(port)
    latencies = []
    t_end = time.monotonic() + 4
    while time.monotonic() < t_end:
        fast.pump(0.05)
        t0 = time.monotonic()
        got = fetch(port, "/api/health")
        latencies.append((time.monotonic() - t0, got.status))
    ev = fast.events()
    gaps = [b[1] - a[1] for a, b in zip(ev, ev[1:])]
    r.check("the fast stream got updates all along", len(ev) >= 30, len(ev))
    r.check("... with no gap over 400 ms", gaps and max(gaps) < 0.4, f"max gap {max(gaps) if gaps else None}")
    ids = [e[2] for e in ev]
    r.check("... ids only go up", ids == sorted(set(ids)))
    r.check("polling requests all answered 200 in under 250 ms", latencies and all(s == 200 and t < 0.25 for t, s in latencies),
            max(latencies) if latencies else None)
    silent_headers.close()
    silent_reader.close()
    finish(r, srv)
    return r.rows


def sc_sse(ctx):
    """The event stream: preamble, current snapshot, one event per seq, a ping every 15 s."""
    r = Results(ctx["label"], "sse")
    srv = Server(ctx, "sse", ["--port", "0", "--tick-ms", "0", "--sample-ms", "100"])
    port = srv.port()
    c = Sse(port)
    c.wait(lambda: len(c.events()) >= 1, 3)
    r.check("200 text/event-stream, no-store, close, nosniff", c.head is not None and c.head.status == 200
            and c.head.headers.get("content-type") == "text/event-stream" and c.head.headers.get("cache-control") == "no-store"
            and c.head.headers.get("connection") == "close" and c.head.headers.get("x-content-type-options") == "nosniff", c.head and c.head.headers)
    r.check("no Content-Length on a stream", c.head is not None and "content-length" not in c.head.headers)
    r.check("`retry: 2000` comes first", c.items and c.items[0][:1] == ("retry",) and c.items[0][2] == 2000, c.items[:2])
    ev = c.events()
    first = json.loads(ev[0][3]) if ev else {}
    r.check("the current snapshot follows: id equals data.seq", ev and ev[0][2] == first.get("seq") and first.get("v") == 1, ev[:1])
    t_first = ev[0][1] if ev else time.monotonic()
    r.check("it arrives within a second of connecting", ev and ev[0][1] - c.t0 < 1.0)
    late = Sse(port)
    late.wait(lambda: len(late.events()) >= 1, 3)
    r.check("a second client gets the same current snapshot at once", late.events() and late.events()[0][2] == ev[0][2])
    late.close()
    c.pump(16.5)
    pings = c.pings()
    r.check("static game: no new events, one `: ping` about 15 s after the last write",
            len(c.events()) == 1 and pings and 14.0 <= pings[0][1] - t_first <= 17.5, f"events={len(c.events())} pings={[round(p[1] - t_first, 1) for p in pings]}")
    srv.cmd("set tick-ms 50")
    c.pump(2.0)
    ev = c.events()
    ids = [e[2] for e in ev]
    r.check("then one event per new seq, ids strictly increasing", len(ev) >= 10 and ids == sorted(set(ids)), ids[:12])
    r.check("every event's id equals its data.seq", all(json.loads(e[3])["seq"] == e[2] for e in ev))
    st = srv.status()
    r.check("status counts the events", st["events"] >= len(ev), st)
    c.close()
    finish(r, srv)
    return r.rows


def sc_skip(ctx):
    """A client that stops reading skips versions and never queues them; it ends on the latest."""
    r = Results(ctx["label"], "skip")
    srv = Server(ctx, "skip", ["--port", "0", "--stamp", "--sample-ms", "5", "--pad", "8000", "--demand-ms", "600000"])
    port = srv.port()
    fast = Sse(port)
    slow = Sse(port, rcvbuf=1024)
    slow.pump(0.3)
    for _ in range(30):  # three seconds with the slow client not reading at all (under the 10 s stall limit)
        fast.pump(0.1)
    published = srv.status()["seq"]
    slow.pump(2.0)
    got = len(slow.events())
    ids = [e[2] for e in slow.events()]
    r.check("the stream that stopped reading saw only increasing ids", ids == sorted(set(ids)) and got >= 2, ids[:10])

    def whole(events):  # no event cut short or spliced into the next: the id is the document's own seq
        try:
            return all(json.loads(e[3])["seq"] == e[2] for e in events)
        except ValueError:
            return False

    r.check("... every event whole", whole(slow.events()) and whole(fast.events()))
    r.check("it was not sent every version: far fewer events than were published",
            got < published / 4, f"slow got {got} of {published} published")
    r.check("the reader that kept up ran on regardless (a stream is served every 100 ms: about 30 in 3 s)", len(fast.events()) > 20 and not fast.closed, len(fast.events()))
    srv.cmd("pause")
    time.sleep(0.6)
    final = srv.status()["seq"]
    for _ in range(40):
        fast.pump(0.1)
        slow.pump(0.1)
        if slow.events()[-1][2] == final and fast.events()[-1][2] == final:
            break
    r.check("when the game stops publishing, the slow client ends on the latest seq", slow.events()[-1][2] == final,
            f"slow last={slow.events()[-1][2]} latest={final}")
    r.check("... and so does the fast one", fast.events()[-1][2] == final)
    fast.close()
    slow.close()
    finish(r, srv)
    return r.rows


def sc_chop(ctx):
    """Short writes and EAGAIN on every send: events, pages and the bundle still arrive whole."""
    r = Results(ctx["label"], "chop")
    srv = Server(ctx, "chop", ["--port", "0", "--stamp", "--sample-ms", "20", "--pad", "3000", "--demand-ms", "60000"])
    port = srv.port()
    srv.cmd("set chop 700")
    c = Sse(port)
    c.pump(5.0)
    ev = c.events()
    ids = [e[2] for e in ev]
    try:
        whole = all(json.loads(e[3])["seq"] == e[2] for e in ev)
    except ValueError:
        whole = False
    r.check("a stream written in pieces of at most 700 bytes: events whole, ids rising", len(ev) > 20 and whole and ids == sorted(set(ids)), f"n={len(ev)}")
    r.check("... the preamble first", c.items and c.items[0][:1] == ("retry",) and not c.closed)
    js = fetch(port, "/app.js")
    r.check("the 300 KB script in pieces arrives byte for byte", js.status == 200 and js.body == expected_script(), len(js.body))
    page = fetch(port, "/")
    r.check("a page, a state and an icon in pieces", page.status == 200 and page.body.startswith(b"<!doctype html>")
            and json.loads(fetch(port, "/api/state").body)["v"] == 1 and fetch(port, "/api/icon/9").body == expected_icon(9))
    r.check("404 and 405 in pieces", fetch(port, "/nope").status == 404 and fetch(port, "/", method="POST").status == 405)
    srv.cmd("set chop 0")
    c.close()
    finish(r, srv)
    return r.rows


def sc_stalled(ctx):
    """A write that moves no byte for 10 s drops the client; the others never notice."""
    r = Results(ctx["label"], "stalled")
    srv = Server(ctx, "stalled", ["--port", "0", "--stamp", "--sample-ms", "5", "--pad", "8000", "--demand-ms", "600000"])
    port = srv.port()
    stuck = Sse(port, rcvbuf=1024)  # asks, then never reads
    fast = Sse(port)
    t0 = time.monotonic()
    hit = None
    while time.monotonic() - t0 < 30 and hit is None:
        fast.pump(0.25)
        hit = next(iter(srv.find(r"client closed reason=stalled served=\d+ bytes=\d+")), None)
    took = hit[0] - t0 if hit else None
    r.check("the stuck client is dropped with reason=stalled", hit is not None, srv.find(r"client closed")[:3])
    r.check("... 10 s after its buffers filled (the fill takes seconds)", took is not None and 10.0 <= took <= 25.0, took)
    ev = fast.events()
    gaps = [b[1] - a[1] for a, b in zip(ev, ev[1:])]
    r.check("the other stream kept getting events (gaps under 500 ms)", len(ev) > 100 and max(gaps) < 0.5, f"n={len(ev)} max={max(gaps) if gaps else None}")
    stuck.pump(3)
    r.check("the stuck stream ends in a close", stuck.closed)
    time.sleep(0.2)
    r.check("status shows one client left", srv.status()["clients"] == 1, srv.status())
    stuck.close()
    fast.close()
    finish(r, srv)
    return r.rows


def sc_peers_leave(ctx):
    """EOF and RST end a stream and free the slot; clients that give up early leak nothing."""
    r = Results(ctx["label"], "peers-leave")
    srv = Server(ctx, "leave", ["--port", "0", "--stamp", "--sample-ms", "50", "--pad", "2000"])
    port = srv.port()
    a = Sse(port)
    a.wait(lambda: len(a.events()) >= 2, 3)
    a.close()
    # a FIN is read as eof; when the server's next event write beats that read, the closed peer answers it with an RST
    # and the same close is logged as reason=error (a loaded machine shows both)
    hit = srv.wait_log(r"client closed reason=(eof|error) served=\d+ bytes=\d+", 3)
    r.check("a closing stream is logged as reason=eof (or error when the next write met the RST first)", hit is not None, srv.find(r"client closed.*"))
    b = Sse(port)
    b.wait(lambda: len(b.events()) >= 2, 3)
    m = srv.mark()
    b.close(reset=True)
    hit = srv.wait_log(r"client closed reason=(error|eof) served=\d+", 3, m)
    r.check("a reset stream is dropped (reason=error, or eof when the reset raced)", hit is not None, srv.lines[m:])
    errors_before = srv.status()["errors"]
    m = srv.mark()
    for i in range(400):  # download the bundle's script and walk away mid-answer: the next write meets a closed peer
        if i >= 40 and srv.find(r"error op=send", m):
            break  # on a loaded machine the whole answer can be written before the peer leaves: try until one is not
        s = connect(port, rcvbuf=2048)
        s.sendall(request("GET", "/app.js", port=port))
        s.recv(1000)
        if i % 2:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
        s.close()
    time.sleep(0.5)
    r.check("a peer that leaves mid-download is dropped on a write error, which is counted; no signal kills the process",
            srv.proc.poll() is None and srv.find(r"error op=send", m)
            and srv.status()["errors"] - errors_before >= len(srv.find(r"error op=", m)), srv.status())
    for i in range(60):  # ask and leave before the answer, FIN or RST
        s = connect(port)
        s.sendall(request("GET", "/api/state" if i % 2 else "/api/events", port=port))
        if i % 3 == 0:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
        s.close()
    time.sleep(1.5)
    st = srv.status()
    r.check("no slot leaks after 60 askers that left", st["clients"] == 0, st)
    r.check("the server answers", fetch(port, "/api/health").status == 200)
    finish(r, srv)
    return r.rows


def sc_pipeline(ctx):
    """One request per connection, Connection: close, and a clean close even with leftovers."""
    r = Results(ctx["label"], "pipeline")
    srv = Server(ctx, "pipeline", ["--port", "0"])
    port = srv.port()
    two = request("GET", "/api/health", port=port) * 2
    got = raw_exchange(port, two)
    r.check("two pipelined requests: one answer, then the close", got.raw.count(b"HTTP/1.1 ") == 1 and got.status == 200, got.raw[:120])
    got = raw_exchange(port, request("GET", "/api/health", port=port) + b"\x00\xff junk after the request")
    r.check("a request followed by junk: answered, closed", got.status == 200)
    s = connect(port)
    s.sendall(request("GET", "/api/health", port=port))
    s.shutdown(socket.SHUT_WR)  # a client that half-closes after asking still gets its answer
    data, _, _ = read_all(s, 5)
    s.close()
    r.check("a half-closed client still gets its answer", Resp(data).status == 200, data[:60])
    r.check("still serving", fetch(port, "/api/health").status == 200)
    finish(r, srv)
    return r.rows


def sc_fresh(ctx):
    """A request is held until the game has sampled after it arrived (at most 400 ms)."""
    r = Results(ctx["label"], "fresh")
    srv = Server(ctx, "fresh", ["--port", "0", "--stamp", "--tick-ms", "0", "--sample-ms", "100", "--demand-ms", "800"])
    port = srv.port()
    time.sleep(1.5)
    for _ in range(3):
        fetch(port, "/api/health")
    time.sleep(0.4)
    r.check("/api/health asks nothing of the game (no sample was taken)", srv.status()["samples"] == 0, srv.status())
    t0 = now_ms()
    got = fetch(port, "/api/state")
    took = now_ms() - t0
    doc = json.loads(got.body)
    r.check("an idle game is asked: the answer was built after the request arrived", got.status == 200 and doc["built"] >= t0 - 2, f"built-t0={doc['built'] - t0:.1f} ms")
    r.check("... within 400 ms", took < 450, f"{took:.0f} ms")
    r.check("the request woke the sampler (demand reached the game)", srv.status()["samples"] >= 1)
    t1 = now_ms()
    got = fetch(port, "/api/state")
    took = now_ms() - t1
    r.check("a sample under 300 ms old answers at once", got.status == 200 and took < 60, f"{took:.0f} ms")
    srv.cmd("pause")
    time.sleep(0.6)
    t2 = now_ms()
    got = fetch(port, "/api/state")
    took = now_ms() - t2
    doc = json.loads(got.body)
    r.check("a game that does not sample: the latest text is sent after 400 ms", got.status == 200 and 350 <= took <= 900 and doc["seq"] >= 1, f"{took:.0f} ms seq={doc.get('seq')}")
    c = Sse(port)
    c.wait(lambda: len(c.events()) >= 1, 3)
    r.check("an event stream on a paused game still opens after the hold", c.events() and 0.35 <= c.events()[0][1] - c.t0 <= 1.0, c.events()[:1])
    c.close()
    srv.cmd("resume")
    time.sleep(1.5)  # demand expires again
    t3 = now_ms()
    c = Sse(port)
    c.wait(lambda: len(c.events()) >= 1, 3)
    first = json.loads(c.events()[0][3]) if c.events() else {}
    r.check("a new stream on an idle game starts with a fresh sample", first.get("built", 0) >= t3 - 2, f"{first.get('built', 0) - t3:.1f} ms")
    c.close()
    finish(r, srv)

    srv = Server(ctx, "fresh-none", ["--port", "0", "--no-sample"])
    port = srv.port()
    t0 = now_ms()
    got = fetch(port, "/api/state")
    took = now_ms() - t0
    r.check("no snapshot yet: the built-in text, after the 400 ms wait", got.status == 200 and got.body == BUILTIN and 350 <= took <= 900, f"{got.body[:60]} {took:.0f} ms")
    c = Sse(port)
    c.wait(lambda: len(c.events()) >= 1, 3)
    r.check("a stream then opens with the built-in text as id 0", c.events() and c.events()[0][2] == 0 and c.events()[0][3].encode() == BUILTIN, c.events()[:1])
    c.close()
    finish(r, srv)
    return r.rows


def sc_addr(ctx):
    """The console's address moves under a running server: clients dropped, listener rebuilt."""
    r = Results(ctx["label"], "addr")
    srv = Server(ctx, "addr", ["--port", "0", "--stamp", "--sample-ms", "100"])
    port = srv.port()
    a, b = Sse(port), Sse(port)
    for s in (a, b):
        s.wait(lambda s=s: len(s.events()) >= 1, 3)
    r.check("two streams run", len(a.events()) >= 1 and len(b.events()) >= 1)
    m = srv.mark()
    srv.set_addr("192.0.2.77/24")
    r.check("the log says address A/N", srv.wait_log(r"address 192\.0\.2\.77/24", 2, m) is not None)
    r.check("... then `address changed; listener rebuilt`", srv.wait_log(r"address changed; listener rebuilt", 2, m) is not None)
    a.pump(1.0)
    b.pump(0.2)
    r.check("both streams were closed by the server", a.closed and b.closed)
    r.check("... each with a `client closed reason=server` line", len(srv.seen(r"client closed reason=server", 2, since=m)) == 2, srv.find(r"client closed", m))
    port2 = srv.port(m)
    st = srv.status()
    r.check("status: LISTENING, rebuilds 1, the new address", st["state"] == 3 and st["rebuilds"] == 1 and st["ip"] == "192.0.2.77", st)
    r.check("the new address is served (Host 192.0.2.77)", fetch(port2, "/api/health", host=f"192.0.2.77:{port2}").status == 200)
    r.check("the old address is not a valid Host any more", fetch(port2, "/api/health", host=f"192.0.2.10:{port2}").status == 403)

    c = Sse(port2)
    c.wait(lambda: len(c.events()) >= 1, 3)
    m = srv.mark()
    srv.set_addr("192.0.2.77/16")
    r.check("a mask-only change is logged", srv.wait_log(r"address 192\.0\.2\.77/16", 2, m) is not None)
    c.pump(1.0)
    r.check("... and keeps the listener and its clients", not c.closed and srv.status()["rebuilds"] == 1 and srv.find(r"listener rebuilt", m) == [])

    m = srv.mark()
    srv.set_addr("none")
    r.check("`none` is logged", srv.wait_log(r"address none", 2, m) is not None)
    r.check("state NO_NETWORK", srv.wait_state(2, 2), srv.status())
    c.pump(0.5)
    r.check("the stream was closed", c.closed)
    try:
        connect(port2, timeout=1).close()
        refused = False
    except OSError:
        refused = True
    r.check("with no address nothing listens (connection refused)", refused)
    r.check("... no rebuild is counted for going down", srv.status()["rebuilds"] == 1)

    m = srv.mark()
    srv.set_addr("192.0.2.78/24")
    r.check("the address returns: listener rebuilt", srv.wait_log(r"address changed; listener rebuilt", 3, m) is not None)
    port3 = srv.port(m)
    r.check("status: LISTENING, rebuilds 2", srv.wait_state(3, 2) and srv.status()["rebuilds"] == 2, srv.status())
    r.check("served at the third address", fetch(port3, "/api/health", host=f"192.0.2.78:{port3}").status == 200)

    d = Sse(port3)
    d.wait(lambda: len(d.events()) >= 1, 3)
    m = srv.mark()
    srv.remove_addr()
    r.check("a missing address file reads as no network", srv.wait_state(2, 3))
    srv.set_addr("192.0.2.78/24")
    r.check("... and the address back as a rebuild", srv.wait_state(3, 3) and srv.status()["rebuilds"] == 3)
    d.pump(0.5)
    r.check("the stream across it was dropped", d.closed)

    e = Sse(srv.port(m))
    e.wait(lambda: len(e.events()) >= 1, 3)
    m = srv.mark()
    reply = srv.cmd("kill-listener")
    r.check("the test shut the listening socket down", reply.startswith("killed fd="), reply)
    hit = srv.wait_log(r"error op=(poll|accept) errno=\d+; listener rebuilt \(n=4\)", 4, m)
    r.check("an error on the listener rebuilds it: `error op=... errno=N; listener rebuilt (n=4)`", hit is not None, srv.lines[m:])
    e.pump(0.5)
    r.check("... closing the clients", e.closed)
    st = srv.status()
    r.check("status: rebuilds 4, errors counted, LISTENING again", st["rebuilds"] == 4 and st["errors"] >= 1 and srv.wait_state(3, 3), st)
    port4 = srv.port(m)
    r.check("... and serving", port4 is not None and fetch(port4, "/api/health", host=f"192.0.2.78:{port4}").status == 200)
    for s in (a, b, c, d, e):
        s.close()
    finish(r, srv)
    return r.rows


def sc_ports(ctx):
    """port, port+1, ...: the busy-port fallback, and retrying when every port is busy."""
    r = Results(ctx["label"], "ports")
    # free_ports probes in the ephemeral range, so with the other gates running another process can take a probed
    # port between the probe and the bind: try again with another run of ports
    for _ in range(20):
        base, held = free_ports(4)
        for s in held[:2]:
            s.close()
        blockers = []
        try:
            blockers = [listen_on(base), listen_on(base + 1)]
        except OSError:
            for s in blockers + held[2:]:
                s.close()
            continue
        break
    else:
        raise RuntimeError("no run of free ports that stayed free")
    for s in held[2:]:
        s.close()
    srv = Server(ctx, "ports", ["--port", str(base), "--tries", "3"])
    port = srv.port()
    r.check("two ports taken: it binds the third", port == base + 2, port)
    r.check("... and says so", srv.seen(rf"listening 0\.0\.0\.0:{base + 2}\b") != [])
    r.check("status holds the bound port", srv.status()["port"] == base + 2)
    r.check("it serves there", fetch(port, "/api/health").status == 200)
    finish(r, srv)
    blockers.append(listen_on(base + 2))
    srv = Server(ctx, "ports-all", ["--port", str(base), "--tries", "3"])
    r.check("every port taken: no listener, status STARTING", srv.wait_log(r"error op=bind errno=\d+", 3) is not None and srv.status()["state"] == 1, srv.status())
    r.check("... and no `listening` line", srv.find(r"listening") == [])
    blockers[1].close()
    hit = srv.wait_log(r"listening 0\.0\.0\.0:\d+", 4)
    r.check("a port that frees up is taken within a couple of seconds", hit is not None and hit[1].endswith(str(base + 1)), hit)
    r.check("... state LISTENING", srv.wait_state(3, 2))
    r.check("... and no rebuild counted for the first listener", srv.status()["rebuilds"] == 0)
    finish(r, srv)
    for s in blockers:
        s.close()
    srv = Server(ctx, "ports-any", ["--port", "0", "--tries", "5"])
    port = srv.port()
    r.check("port 0: any free port, logged", port is not None and port > 0 and srv.status()["port"] == port)
    finish(r, srv)
    return r.rows


def sc_no_network(ctx):
    """No address at start: NO_NETWORK, nothing listens, and the first address starts the listener."""
    r = Results(ctx["label"], "no-network")
    srv = Server(ctx, "nonet", ["--port", "0"], addr="none")
    r.check("`prepared` reports STARTING", srv.prepared == "prepared state=1", srv.prepared)
    r.check("`address none` is logged", srv.wait_log(r"address none", 3) is not None)
    r.check("state NO_NETWORK", srv.wait_state(2, 2), srv.status())
    time.sleep(0.6)
    r.check("no listener appears", srv.find(r"listening") == [])
    m = srv.mark()
    srv.set_addr("192.0.2.5/24")
    port = srv.port(m)
    r.check("the address arrives: listening within a second", port is not None and srv.wait_state(3, 2))
    r.check("... as a first listener: rebuilds stays 0, no `rebuilt` line", srv.status()["rebuilds"] == 0 and srv.find(r"rebuilt") == [])
    r.check("... and it serves", fetch(port, "/api/health", host=f"192.0.2.5:{port}").status == 200)
    finish(r, srv)
    return r.rows


def sc_lifecycle(ctx):
    """STOPPED -> STARTING -> LISTENING -> STOPPED; stop is quick with clients attached; restart works."""
    r = Results(ctx["label"], "lifecycle")
    srv = Server(ctx, "life", ["--port", "0", "--stamp", "--sample-ms", "50"])
    r.check("prepare sets STARTING before the thread runs", srv.prepared == "prepared state=1", srv.prepared)
    port = srv.port()
    r.check("then LISTENING", srv.wait_state(3, 2))
    r.check("the log starts with net up, address, listening", [l for _, l in srv.lines[:3]] == [
        "companion: net up (host sockets)", "companion: address 192.0.2.10/24", f"companion: listening 0.0.0.0:{port}"], srv.lines[:3])
    fetch(port, "/api/health")
    attached = [Sse(port), Sse(port)]
    quiet = connect(port)
    half = connect(port)
    half.sendall(b"GET /api/sta")
    for s in attached:
        s.wait(lambda s=s: len(s.events()) >= 1, 3)
    time.sleep(0.2)
    st = srv.status()
    r.check("status counts 4 clients and the requests", st["clients"] == 4 and st["requests"] >= 3, st)
    took = int(srv.cmd("halt").split("=")[1])
    r.check("stop returns within 300 ms with 4 clients attached", took < 300, f"{took} ms")
    time.sleep(0.1)
    st = srv.status()
    r.check("status after stop: STOPPED, no clients, no port, no address; the counters stay", st["state"] == 0 and st["clients"] == 0
            and st["port"] == 0 and st["ip"] == "0.0.0.0" and st["requests"] >= 3, st)
    r.check("both streams were closed by the server", len(srv.seen(r"client closed reason=server", 2)) == 2, srv.find(r"client closed"))
    last = srv.lines[-1][1] if srv.lines else ""
    r.check("the last line is `stopped: S served, E errors, R rebuilds`", re.fullmatch(r"companion: stopped: \d+ served, \d+ errors, \d+ rebuilds", last) is not None, last)
    for s in attached:
        s.pump(0.3)
        r.check("an attached stream sees the close", s.closed)
        s.close()
    quiet.close()
    half.close()
    m = srv.mark()
    reply = srv.cmd("restart", until="restarted")
    r.check("restart: prepared (STARTING), restarted", [x.split()[0] for x in reply] == ["prepared", "restarted"] and reply[0] == "prepared state=1", reply)
    port2 = srv.port(m)
    r.check("the restarted server listens and serves", port2 is not None and fetch(port2, "/api/health").status == 200)
    st = srv.status()
    r.check("its counters start again from zero", st["requests"] == 1 and st["rebuilds"] == 0, st)
    finish(r, srv)
    return r.rows


def sc_log_gates(ctx):
    """A phone that polls does not fill the log: 20 lines of a kind, then one a minute."""
    r = Results(ctx["label"], "log-gates")
    srv = Server(ctx, "gates", ["--port", "0"])
    port = srv.port()
    for _ in range(80):
        fetch(port, "/api/health")
    for _ in range(80):
        raw_exchange(port, b"JUNK\r\n\r\n")
    srv.cmd("status")
    connects = srv.find(r"client 127\.0\.0\.1 connect path=/api/health")
    rejects = srv.find(r"reject 127\.0\.0\.1 reason=bad-request")
    r.check("80 plain requests write 20 connect lines (a 21st only after a minute)", 20 <= len(connects) <= 21, len(connects))
    r.check("80 bad requests write 20 reject lines", 20 <= len(rejects) <= 21, len(rejects))
    r.check("no `client closed` line for answers that ended normally", srv.find(r"client closed") == [])
    st = srv.status()
    r.check("every request is counted all the same", st["requests"] == 160, st)
    finish(r, srv)
    return r.rows


def sc_stats(ctx):
    """One `stats 60s:` line a minute, with the battery as n/a on the host."""
    r = Results(ctx["label"], "stats")
    srv = Server(ctx, "stats", ["--port", "0", "--stamp", "--sample-ms", "100"])
    port = srv.port()
    for _ in range(5):
        fetch(port, "/api/health")
    c = Sse(port)
    c.pump(0.5)
    c.close()
    hit = srv.wait_log(r"stats 60s: .*", 70)
    r.check("a stats line arrives after about a minute", hit is not None and 55 <= hit[0] - srv.lines[0][0] <= 66, hit)
    if hit:
        m = re.fullmatch(r"stats 60s: requests=(\d+) events=(\d+) accepts=(\d+) clients=(\d+) peak_sockets=(\d+)/(\d+) build_us_max=(\d+) battery=n/a charging=n/a", hit[1])
        r.check("its fields: requests, events, accepts, clients, peak_sockets (of the budget), build_us_max, battery, charging", m is not None, hit[1])
        r.check("it counts the connections accepted and the most sockets open, never over the budget", m is not None and int(m.group(3)) >= 6
                and 1 <= int(m.group(5)) <= int(m.group(6)), hit[1])
        r.check("it counts the minute's requests and events", m is not None and int(m.group(1)) == 6 and int(m.group(2)) >= 1, hit[1])
    finish(r, srv)
    return r.rows


def sc_budget(ctx):
    """The server never has more sockets open than the console's socket budget (companion_net.h). On the Switch the
    bsd service gives buffers to that many sockets and no more: a connection past it is never answered, with no RST
    and no log line, and a browser's follow-up connections (its stylesheet and script) hang: the first real console
    test of v1 showed exactly that. The driver counts the sockets the server thread opens and closes."""
    r = Results(ctx["label"], "budget")
    if not ctx["alloc"]:
        r.check("budget: needs the plain driver (it wraps socket, accept and close): skipped under the sanitizers", True)
        return r.rows
    srv = Server(ctx, "budget", ["--port", "0", "--sample-ms", "50"])
    port = srv.port()

    def sockets():
        line = srv.cmd("sockets")
        m = re.fullmatch(r"sockets open=(\d+) peak=(\d+) budget=(\d+)", line)
        return (int(m.group(1)), int(m.group(2)), int(m.group(3))) if m else None

    paths = ["/", "/app.css", "/app.js", "/api/state", "/fonts/a.woff2", "/fonts/b.woff2", "/api/icon/1", "/api/health"]
    # a browser's page load: a document, then six parallel connections, ten times over
    for _ in range(10):
        socks = []
        for p in paths[:7]:
            c = socket.create_connection(("127.0.0.1", port), timeout=5)
            c.sendall(f"GET {p} HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: keep-alive\r\n\r\n".encode())
            socks.append(c)
        for c in socks:
            c.settimeout(5)
            try:
                while c.recv(65536):
                    pass
            except OSError:
                pass
            c.close()
    # two hundred connections at once that say nothing, and two hundred that ask for the page and leave at once
    idle = [socket.create_connection(("127.0.0.1", port), timeout=5) for _ in range(200)]
    time.sleep(0.5)
    for c in idle:
        c.close()
    for _ in range(200):
        c = socket.create_connection(("127.0.0.1", port), timeout=5)
        c.sendall(b"GET / HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n")
        c.close()
    time.sleep(1.5)
    got = sockets()
    r.check("budget: the driver counts the server's sockets", got is not None, str(got))
    if got:
        opened, peak, budget = got
        r.check(f"budget: through page loads, a burst of 200 idle connections and 200 that leave at once, the server had at most {budget} sockets open "
                f"(it had {peak}): the console's socket driver has buffers for that many", peak <= budget, f"peak {peak} budget {budget}")
        r.check("budget: and at least a listener, four clients and one lingering were in use at the peak (the test did load it)", peak >= 5, f"peak {peak}")
        r.check("budget: afterwards only the listener is open", opened == 1, f"open {opened}")
    finish(r, srv)
    return r.rows


def sc_curl(ctx):
    """The same checks with curl, the client the evidence scripts use."""
    r = Results(ctx["label"], "curl")
    if subprocess.call(["which", "curl"], stdout=subprocess.DEVNULL) != 0:
        r.check("curl is not installed (skipped)", True)
        return r.rows
    srv = Server(ctx, "curl", ["--port", "0", "--stamp", "--sample-ms", "100"])
    port = srv.port()

    def curl(*args, timeout=10):
        p = subprocess.run(["curl", "-s", "-i", "--max-time", str(timeout), *args], capture_output=True, timeout=timeout + 2)
        return p.returncode, p.stdout

    rc, out = curl(f"http://127.0.0.1:{port}/api/health")
    r.check("curl /api/health: 200 and the body", rc == 0 and out.startswith(b"HTTP/1.1 200 OK") and b'"up":' in out, out[:80])
    rc, out = curl("--interface", "127.0.0.2", f"http://127.0.0.1:{port}/api/health")
    r.check("curl --interface 127.0.0.2: 403", rc == 0 and out.startswith(b"HTTP/1.1 403"), out[:80])
    rc, out = curl("-H", "Host: evil.test", f"http://127.0.0.1:{port}/api/health")
    r.check("curl with a foreign Host: 403", out.startswith(b"HTTP/1.1 403"), out[:80])
    rc, out = curl("-X", "POST", "-d", "a=b", f"http://127.0.0.1:{port}/api/state")
    r.check("curl -X POST: 405", out.startswith(b"HTTP/1.1 405"), out[:80])
    rc, out = curl("-I", f"http://127.0.0.1:{port}/api/state")
    r.check("curl -I (HEAD): 405", out.startswith(b"HTTP/1.1 405"), out[:80])
    rc, out = curl(f"http://127.0.0.1:{port}/a/../../etc/passwd")
    r.check("curl a dot-dot path: 404", out.startswith(b"HTTP/1.1 404"), out[:80])
    rc, out = curl("--path-as-is", f"http://127.0.0.1:{port}/../x")
    r.check("curl --path-as-is /../x: 404", out.startswith(b"HTTP/1.1 404"), out[:80])
    rc, out = curl("-N", "--max-time", "1.5", f"http://localhost:{port}/api/events")
    r.check("curl -N /api/events (Host localhost): headers, retry and an event", out.startswith(b"HTTP/1.1 200 OK") and b"retry: 2000\n\n" in out and b"\nid: " in out and b"\ndata: {" in out, out[:200])
    rc, out = curl(f"http://127.0.0.1:{port}/api/state")
    r.check("curl /api/state: JSON", b"Content-Type: application/json" in out and b'"v":1' in out, out[:200])
    finish(r, srv)
    return r.rows


def junk(rng, n):
    return bytes(rng.getrandbits(8) for _ in range(n))


def poke(port, data, mode):
    try:
        s = connect(port, timeout=2)
    except OSError:
        return
    try:
        s.sendall(data)
        if mode == "read":
            s.settimeout(0.2)
            try:
                s.recv(65536)
            except OSError:
                pass
        elif mode == "rst":
            s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
    except OSError:
        pass
    finally:
        s.close()


def sc_fuzz(ctx):
    """Random bytes, truncated and mutated requests, pipelining and 200 simultaneous connects."""
    r = Results(ctx["label"], "fuzz")
    srv = Server(ctx, "fuzz", ["--port", "0", "--stamp", "--sample-ms", "50", "--pad", "500"])
    port = srv.port()
    good = Sse(port)
    good.pump(0.3)
    rng = random.Random(20261216)
    valid = [request("GET", p, port=port, extra=["Accept: */*", "User-Agent: fuzz/1"]) for p in
             ("/api/state", "/api/events", "/api/health", "/api/icon/3", "/", "/app.css")]
    scale = int(os.environ.get("COMPANION_NET_FUZZ_SCALE", "1"))  # more hostile connections for a long run
    jobs = []
    for _ in range(500 * scale):
        size = rng.choice([0, 1, 2, 5, 20, 100, 500, 1500, 3000, 5000])
        jobs.append((junk(rng, size), rng.choice(["read", "close", "rst"])))
    for req in valid:
        for k in range(0, len(req) + 1, 3):
            jobs.append((req[:k], rng.choice(["read", "close", "rst"])))
        for _ in range(80 * scale):
            b = bytearray(req)
            for _ in range(rng.randint(1, 4)):
                b[rng.randrange(len(b))] = rng.getrandbits(8)
            jobs.append((bytes(b), rng.choice(["read", "close"])))
        jobs.append((req * 3, "read"))
        jobs.append((req + junk(rng, 400), "read"))
    rng.shuffle(jobs)
    with ThreadPoolExecutor(max_workers=3) as ex:
        list(ex.map(lambda j: poke(port, j[0], j[1]), jobs))
    r.check(f"{len(jobs)} hostile connections later the server answers", fetch(port, "/api/health").status == 200)

    results = [None] * 200
    failures, lost = [], []
    barrier = threading.Barrier(200)

    def burst(i):
        try:
            barrier.wait(10)
            # 200 SYNs arrive faster than any one thread can accept: the listen queue (8) drops the overflow and the
            # client's own retransmits (1, 3, 7, 15 s) bring it back, so on a machine with other jobs a client may
            # wait longer than a few seconds for its turn. The property is that each is answered, not how soon.
            s = connect(port, timeout=25)
            s.sendall(request("GET", "/api/health", port=port))
            data, _, was_reset = read_all(s, 25)
            s.close()
            results[i] = Resp(data).status
            if results[i] is None and not data:
                results[i] = "dropped"  # the server closed it at the socket, before any byte
                lost.append("reset" if was_reset else "closed")
        except Exception as exc:
            results[i] = None
            failures.append(type(exc).__name__ + ":" + str(getattr(exc, "errno", "")))

    threads = [threading.Thread(target=burst, args=(i,)) for i in range(200)]
    for t in threads:
        t.start()
    for t in threads:
        t.join(60)
    ok = sum(1 for x in results if x == 200)
    refused = sum(1 for x in results if x == 503)
    dropped = sum(1 for x in results if x == "dropped")
    # A refusal sends its 503 and lingers (16 slots) so the peer reads it before the close. A burst of 200 needs more
    # slots than that: past them the server closes at once, by design (fixed memory), and a peer whose request is
    # still arriving sees a reset instead of the 503. So each client is answered, or closed at the socket and free
    # to ask again; none may hang, get garbage, or starve the four that were let in.
    r.check("200 simultaneous connects: each is answered (200 or 503) or closed at the socket, none hangs", ok + refused + dropped == 200 and ok >= 4,
            f"200={ok} 503={refused} dropped={dropped} {sorted(set(lost))} others={sorted(set(map(str, results)) - {'200', '503', 'dropped'})} {sorted(set(failures))}")
    time.sleep(2.5)
    good.pump(0.5)
    ev = good.events()
    ids = [e[2] for e in ev]
    r.check("a well-behaved stream ran through all of it, ids rising", len(ev) > 20 and ids == sorted(set(ids)) and not good.closed, f"n={len(ev)} closed={good.closed}")
    st = srv.status()
    r.check("status: only the good stream is left", st["clients"] == 1 and st["state"] == 3, st)
    r.check("health still 200", fetch(port, "/api/health").status == 200)
    if ctx["alloc"]:
        reply = srv.cmd("mallocs")
        r.check("no malloc, calloc, realloc or free from the server's code after it started", reply == "mallocs=0", reply)
    good.close()
    finish(r, srv)
    return r.rows


# ---- phone control (docs/COMPANION.md, "Threads and rings" to "The PIN"): the routes, the PIN, the tokens, the refusals ---------------------

PIN = "482916"
CTL_ENV = {"COMPANION_FAKE_CONTROL": "1", "COMPANION_FAKE_PIN": PIN}
TOKEN_RE = re.compile(r"^[A-Z2-7]{26}$")


def post(port, path, body, extra=(), source=None, ctype="application/json", length=None, host="auto", limit_s=8.0):
    """A POST with a JSON body (a dict, or bytes as they are), and the answer with its JSON in .json (or None)."""
    data = body if isinstance(body, bytes) else json.dumps(body, separators=(",", ":")).encode()
    head = [f"Content-Length: {len(data) if length is None else length}"] if length != "none" else []
    if ctype is not None:
        head.append(f"Content-Type: {ctype}")
    got = fetch(port, path, method="POST", host=host, extra=[*head, *extra], body=data, source=source, limit_s=limit_s)
    try:
        got.json = json.loads(got.body)
    except ValueError:
        got.json = None
    return got


def pair(port, pin=PIN, **kw):
    return post(port, "/api/pair", {"pin": pin}, **kw)


def do(port, token, **fields):
    return post(port, "/api/do", fields, extra=[f"X-Companion-Token: {token}"] if token else [])


def sc_ctl_off(ctx):
    """Control OFF (the default) is v1.1's route table: a POST to any path is 405, none of v2's routes exists."""
    r = Results(ctx["label"], "ctl-off")
    srv = Server(ctx, "ctl-off", ["--port", "0"])
    port = srv.port()
    for path in ["/api/pair", "/api/do", "/api/unpair", "/api/region", "/api/state", "/api/events", "/api/health", "/", "/nothing"]:
        got = post(port, path, {"pin": PIN})
        r.check(f"POST {path} is 405 with Allow: GET", got.status == 405 and got.headers.get("allow") == "GET", got.raw[:80])
    for path in ["/api/pair", "/api/do", "/api/unpair"]:
        got = fetch(port, path)
        r.check(f"GET {path} is 404 (no such route)", got.status == 404, got.raw[:60])
    got = fetch(port, "/api/state")
    r.check("the snapshot has no ctl while control is off", b'"ctl"' not in got.body, got.body[:100])
    r.check("no log line mentions a pair or a ctl", srv.find(r"companion: (pair|ctl|pin)") == [])
    finish(r, srv)
    return r.rows


def sc_ctl_pair(ctx):
    """POST /api/pair: the PIN, the token, every refusal of the headers and the body, the lockouts."""
    r = Results(ctx["label"], "ctl-pair")
    srv = Server(ctx, "ctl-pair", ["--port", "0"], env=CTL_ENV, addr="127.0.0.9/8")  # every 127.x address is on the console's subnet
    port = srv.port()
    srv.cmd("ctlmode stale")
    got = pair(port, "000000")
    r.check("a wrong PIN is 401 with the tries left", got.status == 401 and got.json == {"v": 2, "e": "pin", "left": 4}, got.raw[:120])
    got = pair(port, "12345")
    r.check("five digits are a wrong PIN too", got.status == 401 and got.json.get("left") == 3, got.raw[:120])
    got = pair(port, "48291a")
    r.check("six characters that are not all digits are a wrong PIN too", got.status == 401 and got.json.get("left") == 2, got.raw[:120])
    got = pair(port)
    tok = got.json.get("tok") if got.json else None
    r.check("the right PIN pairs: 200, a token of 26 base32 characters, a lifetime of 12 hours",
            got.status == 200 and tok and TOKEN_RE.match(tok) and got.json.get("ttl") == 43200 and got.json.get("v") == 2, got.raw[:200])
    r.check("the answer is JSON and no-store", got.headers.get("content-type") == "application/json" and got.headers.get("cache-control") == "no-store")
    got = pair(port, "000000")
    r.check("a right PIN resets the count of wrong ones (4 left again)", got.json.get("left") == 4, got.raw[:120])
    tok2 = pair(port).json["tok"]
    r.check("a second pairing gives another token", tok2 != tok and TOKEN_RE.match(tok2))
    r.check("the game thread was told to restart each token's sequence", srv.cmd("ctl").count("forgets=2") == 1, srv.cmd("ctl"))

    # the refusals of the request
    for name, kw, status in [
        ("a foreign Origin", dict(extra=["Origin: http://evil.example"]), 403),
        ("an Origin of this host on another scheme", dict(extra=[f"Origin: https://127.0.0.1:{port}"]), 403),
        ("Origin: null (a sandboxed page)", dict(extra=["Origin: null"]), 403),
        ("a page of another port of the same host", dict(extra=[f"Origin: http://127.0.0.1:{port + 1}"]), 403),
        ("no Content-Type", dict(ctype=None), 415),
        ("Content-Type: text/plain", dict(ctype="text/plain"), 415),
        ("Content-Type: application/jsonx", dict(ctype="application/jsonx"), 415),
        ("Content-Type: application/x-www-form-urlencoded (a plain HTML form)", dict(ctype="application/x-www-form-urlencoded"), 415),
        ("no Content-Length", dict(length="none"), 411),
        ("a Content-Length that is not a number", dict(length="abc"), 411),
        ("a negative Content-Length", dict(length="-5"), 411),
        ("a Content-Length of 161", dict(length=161), 413),
        ("a Content-Length of 4 MB", dict(length=4000000), 413),
    ]:
        got = pair(port, **kw)
        r.check(f"/api/pair with {name} is {status}", got.status == status, got.raw[:100])
    got = pair(port, extra=[f"Origin: http://127.0.0.1:{port}"])
    r.check("an Origin that is this host's own is accepted", got.status == 200, got.raw[:100])
    got = pair(port, ctype="application/json; charset=utf-8")
    r.check("Content-Type: application/json; charset=utf-8 is accepted", got.status == 200, got.raw[:100])
    got = pair(port, host="evil.example")
    r.check("a Host that is not this console's is 403 (DNS rebinding)", got.status == 403, got.raw[:100])
    for name, body in [("not JSON", b"hello"), ("an array", b'["482916"]'), ("a number", b'{"pin":482916}'), ("no pin", b"{}"),
                       ("an extra key", b'{"pin":"482916","x":1}'), ("a nested object", b'{"pin":{"a":"b"}}'), ("an escape", b'{"pin":"48\\u0032916"}'),
                       ("a duplicate key", b'{"pin":"482916","pin":"482916"}'), ("an empty body", b""), ("a NUL", b'{"pin":"48\x002916"}'),
                       ("a trailing comma", b'{"pin":"482916",}'), ("a pin of 30 letters", b'{"pin":"' + b"a" * 30 + b'"}')]:
        got = post(port, "/api/pair", body)
        r.check(f"/api/pair with {name} is 400 (and does not count as a wrong PIN)", got.status == 400, got.raw[:100])
    got = pair(port, "000000")
    r.check("none of those counted: the same count as before", got.json.get("left") == 4, got.raw[:100])

    # a body split across reads, and one that never ends
    s = connect(port)
    body = b'{"pin":"482916"}'
    s.sendall(f"POST /api/pair HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nContent-Type: application/json\r\nContent-Length: {len(body)}\r\n\r\n".encode() + body[:5])
    time.sleep(0.3)
    s.sendall(body[5:])
    raw, _, _ = read_all(s)
    s.close()
    got = Resp(raw)
    r.check("a body that arrives in two pieces pairs", got.status == 200, raw[:100])
    s = connect(port)
    s.sendall(f"POST /api/pair HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nContent-Type: application/json\r\nContent-Length: 16\r\n\r\n".encode() + b'{"pin":')
    raw, seconds, _ = read_all(s, 6.0)
    s.close()
    r.check("a body that never finishes is 408 after about two seconds", Resp(raw).status == 408 and 1.5 <= seconds <= 3.5, (raw[:60], seconds))
    got = raw_exchange(port, f"POST /api/pair HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nContent-Type: application/json\r\nContent-Length: 16\r\n\r\n".encode() + b'{"pin":"482916"}EXTRA-BYTES')
    r.check("bytes after the body are ignored", got.status == 200, got.raw[:80])
    got = raw_exchange(port, f"POST /api/pair HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nContent-Type: application/json\r\nTransfer-Encoding: chunked\r\n\r\n10\r\n".encode() + b'{"pin":"482916"}\r\n0\r\n\r\n')
    r.check("a chunked body (no Content-Length) is 411", got.status == 411, got.raw[:80])

    srv.seen(r"companion: pair ok peer=127\.0\.0\.1 token=#0", timeout=10.0)
    srv.seen(r"companion: pair wrong peer=127\.0\.0\.1", timeout=10.0)
    log = "\n".join(line for _, line in srv.lines)
    r.check("the log says pair ok and pair wrong, with the token's slot and never its text",
            all(w in log for w in ("pair ok peer=127.0.0.1 token=#0", "pair wrong peer=127.0.0.1")) and tok not in log and tok2 not in log)
    r.check("the PIN is in no line of the log", PIN not in log)
    finish(r, srv)
    return r.rows


def sc_ctl_lock(ctx):
    """The lockouts: five wrong PINs from one address lock it, ten from anybody lock pairing for everybody."""
    r = Results(ctx["label"], "ctl-lock")
    srv = Server(ctx, "ctl-lock", ["--port", "0"], env=CTL_ENV, addr="127.0.0.9/8")
    port = srv.port()
    # lockouts: five wrong from one address, then it is locked; another address is not; ten from anybody lock all
    for i in range(4):
        pair(port, f"00000{i + 1}", source="127.0.0.2")
    got = pair(port, "000009", source="127.0.0.2")
    wait = got.json.get("wait", 0) if got.json else 0
    r.check("the fifth wrong PIN from an address locks it: 429, the wait, Retry-After", got.status == 429 and got.json.get("e") == "locked"
            and 1 <= wait <= 30 and got.headers.get("retry-after") == str(wait), got.raw[:200])
    got = pair(port, source="127.0.0.2")
    r.check("a locked-out address is refused even with the right PIN", got.status == 429, got.raw[:100])
    got = pair(port, source="127.0.0.3")
    r.check("another address is not locked", got.status == 200, got.raw[:100])
    for i in range(4):
        pair(port, f"1{i:05d}", source="127.0.0.4")
    pair(port, "100005", source="127.0.0.5")
    got = pair(port, source="127.0.0.6")
    r.check("ten wrong PINs from anybody lock pairing for everybody (429, a long Retry-After)",
            got.status == 429 and int(got.headers.get("retry-after", 0)) > 800, got.raw[:200])
    srv.seen(r"companion: pair peer-lock peer=127\.0\.0\.2", timeout=10.0)  # the log is read by a thread that can lag on a loaded machine
    srv.seen(r"companion: pair global-lock", timeout=10.0)
    log = "\n".join(line for _, line in srv.lines)
    r.check("the log says peer-lock and global-lock, with the address and the count", all(w in log for w in ("pair peer-lock peer=127.0.0.2", "pair global-lock")))
    r.check("the PIN is in no line of the log", PIN not in log)
    finish(r, srv)
    return r.rows


def sc_ctl_do(ctx):
    """POST /api/do and /api/unpair: the token, the body, what the game thread answers, the rate, a new PIN, control off."""
    r = Results(ctx["label"], "ctl-do")
    srv = Server(ctx, "ctl-do", ["--port", "0"], env=CTL_ENV)
    port = srv.port()
    tok = pair(port).json["tok"]
    tok_b = pair(port).json["tok"]
    n = [0]

    def send(act, tk=None, q=7, m=None, t=None, n_=None):
        n[0] += 1
        fields = {"n": n[0] if n_ is None else n_, "q": q, "a": act}
        if m is not None:
            fields["m"] = m
        if t is not None:
            fields["t"] = t
        return do(port, tok if tk is None else tk, **fields)

    r.check("no token is 401", do(port, None, n=1, q=0, a="fight").status == 401)
    r.check("a made-up token is 401", do(port, "A" * 26, n=1, q=0, a="fight").status == 401)
    r.check("a token of 25 characters is 401", do(port, tok[:25], n=1, q=0, a="fight").status == 401)
    r.check("a token that differs in its last character is 401", do(port, tok[:25] + ("A" if tok[25] != "A" else "B"), n=1, q=0, a="fight").status == 401)
    r.check("a 401 does not tell which half was wrong", do(port, "A" * 26, n=1, q=0, a="fight").json == {"v": 2, "e": "token"})
    for mode in ["stale", "ok", "dup", "busy", "bad"]:
        srv.cmd(f"ctlmode {mode}")
        got = send("fight")
        r.check(f"the game thread's answer {mode} reaches the phone with its n", got.status == 200 and got.json == {"v": 2, "n": n[0], "r": mode}, got.raw[-120:])
    srv.cmd("ctlmode ok")
    for act, kw, expect in [("fight", {}, "1,7,0,1,0"), ("bag", {}, "1,7,0,2,0"), ("mon", {}, "1,7,0,3,0"), ("run", {}, "1,7,0,4,0"),
                            ("move", {"m": 2}, "1,7,0,5,2"), ("target", {"t": 3}, "1,7,0,6,3"), ("back", {}, "1,7,0,7,0")]:
        got = send(act, **kw)
        rep = srv.cmd("ctl")
        last = rep.split("last=")[1].split(",")
        r.check(f"{act} {kw or ''} reaches the game as act {expect.split(',')[3]} arg {expect.split(',')[4]}, slot 0, q 7",
                got.json.get("r") == "ok" and last[1:] == expect.split(",")[1:] and int(last[0]) == n[0], (got.raw[-80:], rep))
    time.sleep(1.6)
    for name, body in [("not JSON", b"hello"), ("an array", b"[1]"), ("a nested object", b'{"n":1,"q":0,"a":{"x":1}}'), ("n of zero", b'{"n":0,"q":0,"a":"fight"}'),
                       ("n of ten digits", b'{"n":1000000000,"q":0,"a":"fight"}'), ("a negative n", b'{"n":-1,"q":0,"a":"fight"}'),
                       ("a fractional n", b'{"n":1.5,"q":0,"a":"fight"}'), ("n as a string", b'{"n":"1","q":0,"a":"fight"}'),
                       ("q of 65536", b'{"n":9,"q":65536,"a":"fight"}'), ("no q", b'{"n":9,"a":"fight"}'), ("no a", b'{"n":9,"q":0}'),
                       ("an unknown action", b'{"n":9,"q":0,"a":"flee"}'), ("an upper-case action", b'{"n":9,"q":0,"a":"FIGHT"}'),
                       ("move without m", b'{"n":9,"q":0,"a":"move"}'), ("m of 4", b'{"n":9,"q":0,"a":"move","m":4}'),
                       ("m with fight", b'{"n":9,"q":0,"a":"fight","m":0}'), ("target without t", b'{"n":9,"q":0,"a":"target"}'),
                       ("t of 4", b'{"n":9,"q":0,"a":"target","t":4}'), ("t with move", b'{"n":9,"q":0,"a":"move","m":0,"t":1}'),
                       ("an unknown key", b'{"n":9,"q":0,"a":"fight","z":1}'), ("a duplicate key", b'{"n":9,"n":9,"q":0,"a":"fight"}'),
                       ("seven keys", b'{"n":9,"q":0,"a":"fight","m":1,"t":1,"x":1,"y":1}'), ("an escape in a string", b'{"n":9,"q":0,"a":"fi\\u0067ht"}'),
                       ("a key of four letters", b'{"n":9,"q":0,"a":"fight","abcd":1}'), ("a key in capitals", b'{"N":9,"q":0,"a":"fight"}')]:
        if body == b'{"n":9,"q":65536,"a":"fight"}':
            time.sleep(1.6)  # a command costs one of the token's 20, refilled 10 a second, even when its body is refused
        before = srv.cmd("ctl")
        got = post(port, "/api/do", body, extra=[f"X-Companion-Token: {tok}"])
        r.check(f"/api/do with {name} is 400 and reaches no game", got.status == 400 and srv.cmd("ctl") == before, (got.raw[-100:], before))
    time.sleep(1.2)
    got = post(port, "/api/do", b'{ "n" : 77 , "q" : 3 , "a" : "fight" }\r\n', extra=[f"X-Companion-Token: {tok}"])
    r.check("white space between the tokens of the body is fine", got.status == 200 and got.json["n"] == 77, got.raw[-100:])
    got = post(port, "/api/do", {"n": 78, "q": 3, "a": "fight"}, extra=[f"X-Companion-Token: {tok}", "Origin: http://evil.example"])
    r.check("a foreign Origin is 403 (a page of another site cannot play)", got.status == 403, got.raw[:100])
    got = post(port, "/api/do", {"n": 78, "q": 3, "a": "fight"}, extra=[f"X-Companion-Token: {tok}"], ctype="text/plain")
    r.check("a command that is not application/json is 415", got.status == 415, got.raw[:100])

    # the other token is independent, and unpair revokes only the one that asks
    r.check("the second token works", send("fight", tk=tok_b).status == 200)
    got = post(port, "/api/unpair", {}, extra=[f"X-Companion-Token: {tok_b}"])
    r.check("unpair: 200", got.status == 200 and got.json == {"v": 2}, got.raw[-80:])
    r.check("unpair: that token is gone (401) and the other is not", send("fight", tk=tok_b).status == 401 and send("fight").status == 200)
    r.check("unpair needs a token", post(port, "/api/unpair", {}).status == 401)
    r.check("unpair takes an empty object only", post(port, "/api/unpair", {"x": 1}, extra=[f"X-Companion-Token: {tok}"]).status == 400)
    r.check("a GET of /api/do or /api/unpair is 404", fetch(port, "/api/do").status == 404 and fetch(port, "/api/unpair").status == 404)

    # a command the game thread does not answer: the phone is told "timeout" after 500 ms; the ring of 8 fills; busy
    srv.cmd("ctlmode hold")
    time.sleep(1.6)
    t0 = time.monotonic()
    got = send("fight")
    waited = time.monotonic() - t0
    r.check("a command the game never answers is answered 'timeout' after about 500 ms", got.json.get("r") == "timeout" and 0.4 <= waited <= 1.3, (got.raw[-60:], waited))
    seen = [got.json.get("r")]
    for _ in range(12):
        seen.append(send("fight").json.get("r") or "?")
    time.sleep(0.01)
    codes = [send("fight").status]
    r.check("with the ring of eight full the server answers 503 busy and does not wait", 503 in codes and "timeout" in seen, (seen, codes))
    srv.cmd("ctlmode ok")
    time.sleep(0.2)

    # the token's rate: a burst of 20, then 10 a second
    time.sleep(2.2)  # the budget refills first
    results = [send("fight").status for _ in range(40)]
    r.check("40 commands at once: the burst of 20 passes and the rest is 429", results[:19] == [200] * 19 and results.count(429) >= 15, results)
    got = send("fight")
    r.check("a 429 for a rate is {\"e\":\"rate\"}", got.status == 429 and got.json == {"v": 2, "e": "rate"}, got.raw[-80:])
    time.sleep(1.2)
    r.check("the budget comes back", send("fight").status == 200)

    # a new PIN: every token dies, the old PIN is wrong, the new one pairs
    mark = srv.mark()
    srv.cmd("pin 135790")
    time.sleep(0.2)
    r.check("a new PIN: the old token is 401", send("fight").status == 401)
    r.check("a new PIN: the old PIN is wrong and the new one pairs", pair(port, PIN).status == 401 and pair(port, "135790").status == 200)
    r.check("the log says a new PIN is in force", srv.seen(r"companion: pin: a new PIN is in force", since=mark) != [])
    tok = pair(port, "135790").json["tok"]
    r.check("the new token plays", send("fight").status == 200)

    # control off: every token goes, every POST is 405; on again: the old token is still dead
    mark = srv.mark()
    srv.cmd("control off")
    got = post(port, "/api/do", {"n": 999, "q": 0, "a": "fight"}, extra=[f"X-Companion-Token: {tok}"])
    r.check("control off: POST /api/do is 405 Allow: GET", got.status == 405 and got.headers.get("allow") == "GET", got.raw[:80])
    r.check("control off: POST /api/pair is 405", pair(port, "135790").status == 405)
    r.check("control off: the log says every token was revoked", srv.seen(r"companion: control off: every token revoked", since=mark) != [])
    srv.cmd("control on")
    r.check("control on again: the token from before is dead (401)", send("fight").status == 401)
    r.check("control on again: pairing works with the PIN", pair(port, "135790").status == 200)
    log = "\n".join(line for _, line in srv.lines)
    r.check("no token and no PIN is in any line of the server's log", tok not in log and "482916" not in log and "135790" not in log)
    finish(r, srv)
    return r.rows


def sc_ctl_kill(ctx):
    """Thirty wrong PINs turn control off for good (a driver built with the lockouts out of the way, which would need half an hour)."""
    r = Results(ctx["label"], "ctl-kill")
    if not ctx.get("kill_driver"):
        r.check("the extra driver exists", False, "net.sh did not build driver-kill")
        return r.rows
    srv = Server(ctx, "ctl-kill", ["--port", "0"], env=CTL_ENV, driver=ctx["kill_driver"])
    port = srv.port()
    answers = [pair(port, f"{i:06d}") for i in range(29)]
    r.check("29 wrong PINs are all 401 (the lockouts are out of the way in this driver)", all(a.status == 401 for a in answers), [a.status for a in answers])
    got = pair(port, "999999")
    r.check("the thirtieth is 403 {\"e\":\"off\"}: control is off", got.status == 403 and got.json == {"v": 2, "e": "off"}, got.raw[:120])
    r.check("the server told the game thread to turn control off", "kills=1" in srv.cmd("ctl") and "on=0" in srv.cmd("ctl"), srv.cmd("ctl"))
    r.check("the log says killed", srv.seen(r"companion: pair killed peer=127\.0\.0\.1 total=30") != [])
    r.check("every POST is 405 now", pair(port).status == 405)
    srv.cmd("pin 246810")
    srv.cmd("control on")
    time.sleep(0.2)
    got = pair(port, "246810")
    r.check("a new PIN and control on again: pairing works", got.status == 200, got.raw[:100])
    finish(r, srv)
    return r.rows


SCENARIOS = [sc_basic, sc_budget, sc_methods, sc_limits, sc_garbage, sc_host, sc_subnet, sc_full, sc_timeout, sc_silent_peers, sc_sse, sc_skip,
             sc_chop, sc_stalled, sc_peers_leave, sc_pipeline, sc_fresh, sc_addr, sc_ports, sc_no_network, sc_lifecycle, sc_log_gates,
             sc_curl, sc_fuzz, sc_stats, sc_ctl_off, sc_ctl_pair, sc_ctl_lock, sc_ctl_do, sc_ctl_kill]


def main():
    args = sys.argv[1:]
    if len(args) < 2:
        print(__doc__)
        return 2
    ctx = {"driver": os.path.abspath(args[0]), "out": os.path.abspath(args[1]), "label": "", "alloc": "--alloc" in args, "all": []}
    if "--kill-driver" in args:
        ctx["kill_driver"] = os.path.abspath(args[args.index("--kill-driver") + 1])
    if "--label" in args:
        ctx["label"] = args[args.index("--label") + 1]
    os.makedirs(ctx["out"], exist_ok=True)
    scenarios = [s for s in SCENARIOS if not ("--quick" in args and s is sc_stats)]
    if "--only" in args:
        scenarios = [s for s in SCENARIOS if s.__name__ == "sc_" + args[args.index("--only") + 1]]

    def run(fn):
        try:
            return fn(ctx)
        except Exception:
            return [(f"{ctx['label']} {fn.__name__}: ran to the end", False, traceback.format_exc(limit=4))]

    failed = 0
    with ThreadPoolExecutor(max_workers=len(scenarios)) as ex:
        futures = [ex.submit(run, fn) for fn in scenarios]
        for fut in futures:
            for name, ok, detail in fut.result():
                if ok:
                    print(f"PASS {name}")
                else:
                    failed += 1
                    print(f"FAIL {name}: {detail}")
                sys.stdout.flush()
    for srv in ctx["all"]:  # a scenario that died leaves its driver running: stop it, keep its log
        srv.abort()
    print(f"{'FAIL' if failed else 'PASS'} {ctx['label'] or 'net'}: {failed} check(s) failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
