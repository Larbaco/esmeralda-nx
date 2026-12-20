#!/usr/bin/env python3
"""Fake game for developing the companion page without the game.

usage: tools/companion/mock-server.py [--port N] [--bind ADDR]
           [--fixture NAME_OR_PATH] [--select] [--interval SECONDS]
           [--no-sse] [--sse-drop SECONDS] [--max-sse N]
           [--ping SECONDS] [--mute-first SECONDS]

Serves web/companion/ and the game's API (docs/COMPANION.md section 4.3) on
http://127.0.0.1:8765/ :

  GET /, /app.js, ...        every file of web/companion/ (fonts/x.woff2,
                             licenses.txt, keepawake.mp4 too), with the
                             game's Content-Security-Policy
  GET /api/state             the current snapshot, no-store
  GET /api/events            SSE: "retry: 2000", the snapshot, then one
                             "id: SEQ\\ndata: JSON\\n\\n" per change, and every 15 s
                             of silence ": ping\\nevent: hb\\ndata: 1\\n\\n" (a comment
                             plus a named event the page can see)
  GET /api/icon/N            1056 bytes (16 BGR555 colours, two 32x32 4bpp
                             frames of 4x4 tiles) of a MADE-UP picture
  GET /api/frame/N           320 bytes: 16 colours and 9 tiles (a 3x3 window
                             frame) of a MADE-UP bevel
  GET /api/front/N[s]        2080 bytes: 16 colours and 64x64 pixels of a MADE-UP
                             creature ("s": another palette)
  GET /api/item/N            320 bytes: 16 colours and 24x24 pixels of a MADE-UP ball
  GET /api/trainer/N         2080 bytes: 16 colours and 64x64 pixels of a MADE-UP person
  GET /api/health            {"v":1,"up":SECONDS}
  GET /api/region            16,400 bytes: the Hoenn map's answer with a MADE-UP picture (tests/companion/fake_region.py)

--control (v2) turns phone control on, as PHONE CONTROL does on the console: POST /api/pair with the PIN 482916 gives a token, POST
/api/do takes the commands of docs/COMPANION.md 11.4.1 and answers as the game thread would (ok, dup, stale, bad, busy, timeout), POST
/api/unpair forgets a token, five wrong PINs lock the address (--lock-seconds), and GET /__log lists what the mock saw. The snapshots
are then tests/companion/fixtures/control/ (the questions of each touch menu and the map); --advance moves to the next one when a
command is accepted, as the game moves to the next question; --hold-ms delays each answer (the page's "no answer from the console").
Without --control every POST is 405, as the game has it with control off.
--select loads every snapshot of the folder, keeps the first and never rotates; GET /__select/NAME (a file name, its stem or the
part before its first dash: c5) makes that snapshot the current one and sends it to the open streams, as the game moves to its
next question. For tests that drive one page through several screens.

The snapshots are tests/companion/fixtures/*.json (or --fixtures DIR). By
default the server replays them in file-name order, one per --interval
seconds (1), and starts again from the first: the seq then goes backwards, as
when the game restarts. --fixture pins one (a file path, or a name or stem
inside the fixtures folder), so a screenshot is deterministic.

--no-sse answers /api/events with 503 (the page must fall back to polling).
--sse-drop S closes every event stream after S seconds (the page must
reconnect). --max-sse N answers a client over the limit with 503 (the game
allows 4). --max-clients N answers a request that arrives while N are in
flight (event streams count) with 503, as the game does (default 4). --ping S
sets the heartbeat period (default 15). --mute-first S makes the first event
stream go silent after S seconds, connection open (the page's watchdog must
notice and rebuild it). Python standard library only; no path ever reaches
the file system except the bundle's own files.
"""
import argparse
import colorsys
import importlib.util
import random
import json
import pathlib
import select
import socket
import struct
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = pathlib.Path(__file__).resolve().parents[2]
CSP = "default-src 'self'; img-src 'self' data: blob:; frame-ancestors 'none'"
TYPES = {  # as tools/companion/embed.py
    ".html": "text/html; charset=utf-8",
    ".js": "text/javascript; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".svg": "image/svg+xml",
    ".json": "application/json",
    ".webmanifest": "application/manifest+json",
    ".woff2": "font/woff2",
    ".txt": "text/plain; charset=utf-8",
    ".mp4": "video/mp4",
    ".webm": "video/webm",
    ".png": "image/png",
    ".ico": "image/x-icon",
}
JSON_MAX = 12288  # the game's limit on one snapshot (section 4.1)
PING_SECONDS = 15
HEARTBEAT = b": ping\nevent: hb\ndata: 1\n\n"  # what the game sends, platform/companion_net.c


# ---------------------------------------------------------------- snapshots
class Hub:
    """The current snapshot and a counter that moves when it changes."""

    def __init__(self, docs, interval, rotate):
        self.docs = docs  # [(name, seq, compact bytes)]
        self.interval = interval
        self.rotate = rotate and len(docs) > 1
        self.cond = threading.Condition()
        self.index = 0
        self.version = 0
        self.started = time.monotonic()

    def get(self):
        with self.cond:
            return self.docs[self.index], self.version

    def wait(self, seen, timeout):
        with self.cond:
            if self.version == seen:
                self.cond.wait(timeout)
            return self.docs[self.index], self.version

    def select(self, name):
        """Make the snapshot called NAME (file name, stem or the part before the first dash) the current one; its file name, or None."""
        with self.cond:
            for i, (doc, _, _) in enumerate(self.docs):
                if name in (doc, doc.rsplit(".", 1)[0], doc.split("-", 1)[0]):
                    self.index = i
                    self.version += 1
                    self.cond.notify_all()
                    return doc
        return None

    def run(self):
        while self.rotate:
            time.sleep(self.interval)
            with self.cond:
                self.index = (self.index + 1) % len(self.docs)
                self.version += 1
                self.cond.notify_all()
                name, seq, _ = self.docs[self.index]
            log(f"snapshot {name} seq={seq}")


def fake_region():
    spec = importlib.util.spec_from_file_location("fake_region", ROOT / "tests/companion/fake_region.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.make()


PIN = "482916"
ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"


class Control:
    """Phone control as the game has it (platform/companion_net.c, companion_auth.c, companion_control.c), in a few lines."""

    def __init__(self, hub, advance, hold_ms, lock_seconds):
        self.hub, self.advance, self.hold_ms, self.lock_seconds = hub, advance, hold_ms, lock_seconds
        self.lock = threading.Lock()
        self.tokens = {}       # token -> highest n seen
        self.wrong = 0
        self.locked_until = 0.0
        self.log = []          # what the mock saw, for the tests
        self.running = None    # the command being pressed: (n, until) while --hold-ms holds the next ones as "busy"

    def pair(self, pin):
        with self.lock:
            now = time.monotonic()
            if now < self.locked_until:
                return 429, {"v": 2, "e": "locked", "wait": int(self.locked_until - now) + 1}
            if pin == PIN:
                self.wrong = 0
                tok = "".join(random.choice(ALPHABET) for _ in range(26))
                self.tokens[tok] = 0
                self.log.append({"pair": "ok"})
                return 200, {"v": 2, "tok": tok, "ttl": 43200}
            self.wrong += 1
            self.log.append({"pair": "wrong"})
            if self.wrong >= 5:
                self.wrong = 0
                self.locked_until = now + self.lock_seconds
                return 429, {"v": 2, "e": "locked", "wait": int(self.lock_seconds)}
            return 401, {"v": 2, "e": "pin", "left": 5 - self.wrong}

    def do(self, token, cmd):
        with self.lock:
            if token not in self.tokens:
                return 401, {"v": 2, "e": "token"}
            n, q, act = cmd["n"], cmd["q"], cmd["a"]
            if n <= self.tokens[token]:
                self.log.append({"n": n, "r": "dup"})
                return 200, {"v": 2, "n": n, "r": "dup"}
            self.tokens[token] = n
            (name, seq, data), _ = self.hub.get()
            ctl = json.loads(data).get("ctl") or {}
            kind = ctl.get("k")
            if kind is None or ctl.get("q") != q:
                r = "stale"
            elif act in ("fight", "bag", "mon", "run"):
                r = "ok" if kind == "action" else "bad"
            elif act == "move":
                r = "ok" if kind == "move" and cmd.get("m", 9) < ctl.get("mv", 0) else "bad"
            elif act == "target":
                r = "ok" if kind == "target" and cmd.get("t") in ctl.get("tg", []) else "bad"
            elif act == "back":
                r = "ok" if ctl.get("back") else "bad"
            else:
                r = "bad"
            self.log.append({"n": n, "q": q, "a": act, "m": cmd.get("m"), "t": cmd.get("t"), "r": r, "at": name})
        if self.hold_ms:
            time.sleep(self.hold_ms / 1000.0)
            if self.hold_ms >= 500:
                return 200, {"v": 2, "n": n, "r": "timeout"}
        if r == "ok" and self.advance:
            with self.hub.cond:
                self.hub.index = (self.hub.index + 1) % len(self.hub.docs)
                self.hub.version += 1
                self.hub.cond.notify_all()
        return 200, {"v": 2, "n": n, "r": r}


def parse_flat(body):
    """The game's flat JSON: an object of keys of 1-3 lower-case letters, whole numbers (9 digits) and alphanumeric strings."""
    try:
        obj = json.loads(body)
    except ValueError:
        return None
    if not isinstance(obj, dict) or len(obj) > 6:
        return None
    for k, v in obj.items():
        if not (1 <= len(k) <= 3 and k.isalpha() and k.islower()):
            return None
        if isinstance(v, bool) or not (isinstance(v, int) and 0 <= v < 10 ** 9 or isinstance(v, str) and v.isalnum() and len(v) <= 18):
            return None
    return obj


def load_docs(folder, pin):
    files = sorted(folder.glob("*.json"))
    if pin:
        wanted = pathlib.Path(pin)
        if not wanted.is_file():
            wanted = next((f for f in files if pin in (f.name, f.stem)), None)
            if wanted is None:
                sys.exit(f"mock-server: no fixture {pin!r} in {folder}")
        files = [wanted]
    if not files:
        sys.exit(f"mock-server: no *.json in {folder}")
    docs = []
    for f in files:
        obj = json.loads(f.read_text(encoding="utf-8"))
        data = json.dumps(obj, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        if len(data) > JSON_MAX:
            log(f"warning: {f.name} is {len(data)} bytes, the game's limit is {JSON_MAX}")
        docs.append((f.name, obj.get("seq", 0), data))
    return docs


# -------------------------------------------------------------------- icons
def _ellipse(g, cx, cy, rx, ry, value):
    for y in range(32):
        for x in range(32):
            if ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1.0:
                g[y][x] = value


def _outline(g, edge):
    out = [row[:] for row in g]
    for y in range(32):
        for x in range(32):
            if g[y][x]:
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + dx, y + dy
                    if not (0 <= nx < 32 and 0 <= ny < 32) or not g[ny][nx]:
                        out[y][x] = edge
    return out


def _shift(g, dx, dy):
    out = [[0] * 32 for _ in range(32)]
    for y in range(32):
        for x in range(32):
            if 0 <= x - dx < 32 and 0 <= y - dy < 32:
                out[y][x] = g[y - dy][x - dx]
    return out


def _bgr555(colors):
    colors = list(colors) + [(0, 0, 0)] * (16 - len(colors))
    return b"".join(struct.pack("<H", ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3)) for r, g, b in colors)


def _tiles(grid, tw, th):
    """4bpp tiles in row-major order from a grid[y][x] of colour indexes: what the GBA's VRAM holds."""
    out = bytearray()
    for ty in range(th):
        for tx in range(tw):
            for y in range(8):
                for x in range(0, 8, 2):
                    lo, hi = grid[ty * 8 + y][tx * 8 + x], grid[ty * 8 + y][tx * 8 + x + 1]
                    out.append(lo | (hi << 4))
    return bytes(out)


def make_frame(n):
    """A made-up window frame (3x3 tiles of 8x8): a bevel of three rings whose colour follows n. Not game art."""
    hue = (n * 53) % 360 / 360.0
    rgb = lambda s, v: tuple(int(c * 255) for c in colorsys.hsv_to_rgb(hue, s, v))
    pal = _bgr555([(0, 0, 0), rgb(.35, .25), rgb(.30, .55), rgb(.18, .85)])
    grid = [[0] * 24 for _ in range(24)]
    for y in range(24):
        for x in range(24):
            ring = min(x, y, 23 - x, 23 - y)
            grid[y][x] = (1, 2, 3, 0, 0, 0, 0, 0)[ring] if ring < 8 else 0
    return pal + _tiles(grid, 3, 3)


def _untile(data, tw, th):
    grid = [[0] * (tw * 8) for _ in range(th * 8)]
    i = 0
    for ty in range(th):
        for tx in range(tw):
            for y in range(8):
                for x in range(0, 8, 2):
                    grid[ty * 8 + y][tx * 8 + x] = data[i] & 15
                    grid[ty * 8 + y][tx * 8 + x + 1] = data[i] >> 4
                    i += 1
    return grid


def make_front(n, shiny=False):
    """A made-up creature at 64x64: the made-up icon's first frame doubled. Not game art."""
    icon = make_icon(n)
    pal = bytearray(icon[:32])
    if shiny:  # another palette: swap the blue and green fields of every colour
        for i in range(0, 32, 2):
            c = pal[i] | pal[i + 1] << 8
            r, g, b = c & 31, c >> 5 & 31, c >> 10 & 31
            pal[i], pal[i + 1] = ((b << 10 | r << 5 | g) & 0xFF, (b << 10 | r << 5 | g) >> 8)
    small = _untile(icon[32:32 + 512], 4, 4)
    grid = [[small[y // 2][x // 2] for x in range(64)] for y in range(64)]
    return bytes(pal) + _tiles(grid, 8, 8)


def make_item(n):
    """A made-up ball, 24x24, its colours following n. Not game art."""
    hue = (n * 61) % 360 / 360.0
    rgb = lambda s, v: tuple(int(c * 255) for c in colorsys.hsv_to_rgb(hue, s, v))
    pal = _bgr555([(0, 0, 0), rgb(.8, .85), rgb(.7, .55), (250, 250, 250), (30, 30, 40)])
    g = [[0] * 24 for _ in range(24)]
    for y in range(24):
        for x in range(24):
            d = ((x - 11.5) ** 2 + (y - 11.5) ** 2) ** .5
            if d <= 9.5:
                g[y][x] = 4 if d > 8.5 else (3 if y > 12 else 1)
            if abs(y - 12) < 1.2 and d <= 9.5:
                g[y][x] = 4
            if ((x - 8) ** 2 + (y - 7) ** 2) ** .5 < 2 and g[y][x] == 1:
                g[y][x] = 2
    return pal + _tiles(g, 3, 3)


def make_trainer(n):
    """A made-up person at 64x64 (a head, a body and a cap). Not game art."""
    hue = (n * 29) % 360 / 360.0
    rgb = lambda s, v: tuple(int(c * 255) for c in colorsys.hsv_to_rgb(hue, s, v))
    pal = _bgr555([(0, 0, 0), (240, 205, 170), rgb(.65, .75), rgb(.5, .45), (30, 30, 40), (255, 255, 255)])
    g = [[0] * 64 for _ in range(64)]
    for y in range(64):
        for x in range(64):
            if ((x - 32) / 11) ** 2 + ((y - 20) / 12) ** 2 <= 1:
                g[y][x] = 1
            if 36 <= y < 62 and abs(x - 32) <= 12 + (y - 36) // 4:
                g[y][x] = 2 if (x + y) % 9 else 3
            if y < 16 and ((x - 32) / 13) ** 2 + ((y - 16) / 11) ** 2 <= 1:
                g[y][x] = 3
    for ex in (27, 37):
        for dy in (0, 1):
            for dx in (0, 1):
                g[21 + dy][ex + dx] = 4
    return bytes(pal) + _tiles(g, 8, 8)


def make_icon(n):
    """A made-up creature (or egg) as 1056 bytes. Not game art."""
    egg = n == 412
    hue = (n * 47) % 360 / 360.0
    colors = [(0, 0, 0)]  # 0: transparent
    if egg:
        colors += [(240, 230, 200), (208, 190, 150), (90, 70, 50), (255, 255, 255), (30, 30, 40), (120, 170, 110)]
    else:
        def hsv(s, v):
            return tuple(int(c * 255) for c in colorsys.hsv_to_rgb(hue, s, v))
        colors += [hsv(.55, .90), hsv(.65, .65), hsv(.70, .25), (255, 255, 255), (30, 30, 40), hsv(.25, 1.0)]
    colors += [(0, 0, 0)] * (16 - len(colors))
    pal = b"".join(struct.pack("<H", ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3)) for r, g, b in colors)

    frames = []
    for f in range(2):
        g = [[0] * 32 for _ in range(32)]
        if egg:
            _ellipse(g, 16, 17, 8, 11, 1)
            g = _outline(g, 3)
            for sx, sy in ((13, 12), (19, 17), (14, 21)):
                for dx in (0, 1):
                    for dy in (0, 1):
                        g[sy + dy][sx + dx] = 6
            g = _shift(g, f, 0)
        else:
            style = n % 3
            _ellipse(g, 16, 19, 10, 9, 1)
            if style == 0:  # pointed ears
                for k in range(6):
                    for w in range(k // 2 + 1):
                        g[5 + k][8 + w] = 1
                        g[5 + k][23 - w] = 1
            elif style == 1:  # round ears
                _ellipse(g, 9, 9, 3.5, 3.5, 1)
                _ellipse(g, 23, 9, 3.5, 3.5, 1)
            else:  # a tuft
                for k in range(7):
                    g[3 + k][16 + (k % 2) - 1] = 1
                    g[3 + k][16 + (k % 2)] = 1
            g = _outline(g, 3)
            _ellipse(g, 16, 23, 5, 3.5, 6)
            for ex in (11, 19):
                for dx in (0, 1):
                    for dy in (0, 1):
                        g[16 + dy][ex + dx] = 4
                g[17][ex + 1] = 5
            g = _shift(g, 0, -f)
        frames.append(g)

    out = bytearray(pal)
    for g in frames:
        for ty in range(4):
            for tx in range(4):
                for y in range(8):
                    for x in range(0, 8, 2):
                        lo = g[ty * 8 + y][tx * 8 + x]
                        hi = g[ty * 8 + y][tx * 8 + x + 1]
                        out.append(lo | (hi << 4))
    assert len(out) == 1056
    return bytes(out)


# --------------------------------------------------------------------- http
def log(msg):
    print(f"mock: {msg}", file=sys.stderr, flush=True)


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    server_version = "companion-mock"

    def log_message(self, fmt, *args):  # one line per request, to stderr
        log(f"{self.address_string()} {fmt % args}")

    def reply(self, code, body=b"", ctype="text/plain; charset=utf-8", extra=()):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        for k, v in extra:
            self.send_header(k, v)
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(body)
        self.close_connection = True

    def do_GET(self):
        # the game serves four clients at once, whatever they ask for; the fifth gets 503
        cfg = self.server.cfg
        with cfg.lock:
            full = bool(cfg.max_clients) and cfg.clients >= cfg.max_clients
            if not full:
                cfg.clients += 1
        if full:
            return self.reply(503, b"too many clients\n")
        try:
            self.route()
        finally:
            with cfg.lock:
                cfg.clients -= 1

    def route(self):
        path = self.path.split("?", 1)[0]
        cfg = self.server.cfg
        if path == "/api/state":
            (_, _, data), _ = cfg.hub.get()
            return self.reply(200, data, "application/json", [("Cache-Control", "no-store")])
        if path == "/api/health":
            up = int(time.monotonic() - cfg.hub.started)
            return self.reply(200, f'{{"v":1,"up":{up}}}'.encode(), "application/json",
                              [("Cache-Control", "no-store")])
        if path == "/api/events":
            return self.events()
        if path == "/__log" and cfg.control is not None:
            with cfg.control.lock:
                return self.reply(200, json.dumps(cfg.control.log).encode(), "application/json", [("Cache-Control", "no-store")])
        if path.startswith("/__select/") and cfg.select:
            doc = cfg.hub.select(path[len("/__select/"):])
            return self.reply(200 if doc else 404, (doc or "no such snapshot").encode(), "text/plain; charset=utf-8", [("Cache-Control", "no-store")])
        if path == "/api/region":
            return self.reply(200, fake_region(), "application/octet-stream", [("Cache-Control", "no-store")])
        if path.startswith("/api/icon/"):
            n = path[len("/api/icon/"):]
            if not (n.isdigit() and int(n) < 1024):
                return self.reply(404, b"not found\n")
            return self.reply(200, make_icon(int(n)), "application/octet-stream",
                              [("Cache-Control", "no-store")])
        if path.startswith("/api/frame/"):
            n = path[len("/api/frame/"):]
            if not (n.isdigit() and int(n) < 20):
                return self.reply(404, b"not found\n")
            return self.reply(200, make_frame(int(n)), "application/octet-stream",
                              [("Cache-Control", "no-store")])
        for name, make, limit in (("front", None, 1024), ("item", make_item, 400), ("trainer", make_trainer, 93)):
            prefix = f"/api/{name}/"
            if path.startswith(prefix):
                n = path[len(prefix):]
                shiny = name == "front" and n.endswith("s")
                n = n[:-1] if shiny else n
                if not (n.isdigit() and int(n) < limit):
                    return self.reply(404, b"not found\n")
                body = make_front(int(n), shiny) if name == "front" else make(int(n))
                return self.reply(200, body, "application/octet-stream", [("Cache-Control", "no-store")])
        rel = "index.html" if path == "/" else path[1:]
        web = (cfg.web / rel).resolve()
        inside = web.is_relative_to(cfg.web.resolve()) and not any(part.startswith(".") for part in pathlib.PurePosixPath(rel).parts)
        if path != "/index.html" and inside and web.is_file():
            ctype = TYPES.get(web.suffix, "application/octet-stream")
            return self.reply(200, web.read_bytes(), ctype,
                              [("Content-Security-Policy", CSP), ("Cache-Control", "no-cache")])
        self.reply(404, b"not found\n")

    def other(self):
        self.reply(405, b"read-only\n", extra=[("Allow", "GET")])

    do_PUT = do_DELETE = do_PATCH = do_HEAD = do_OPTIONS = other

    def do_POST(self):
        cfg = self.server.cfg
        path = self.path.split("?", 1)[0]
        if cfg.control is None or path not in ("/api/pair", "/api/do", "/api/unpair"):
            return self.other()
        host = self.headers.get("Host", "")
        origin = self.headers.get("Origin")
        if origin is not None and origin != "http://" + host:
            return self.reply(403, b"403 Forbidden\n")
        if not self.headers.get("Content-Type", "").lower().startswith("application/json"):
            return self.reply(415, b"415 Unsupported Media Type\n")
        length = self.headers.get("Content-Length")
        if length is None or not length.isdigit():
            return self.reply(411, b"411 Length Required\n")
        if int(length) > 160:
            return self.reply(413, b"413 Payload Too Large\n")
        body = self.rfile.read(int(length))
        obj = parse_flat(body)
        no = lambda e: self.json(400, {"v": 2, "e": e})  # noqa: E731
        if path == "/api/pair":
            if obj is None or set(obj) != {"pin"} or not isinstance(obj["pin"], str):
                return no("json")
            code, out = cfg.control.pair(obj["pin"])
            return self.json(code, out, [("Retry-After", str(out["wait"]))] if code == 429 else ())
        token = self.headers.get("X-Companion-Token", "")
        if path == "/api/unpair":
            if token not in cfg.control.tokens:
                return self.json(401, {"v": 2, "e": "token"})
            if obj != {}:
                return no("json")
            with cfg.control.lock:
                del cfg.control.tokens[token]
                cfg.control.log.append({"unpair": "ok"})
            return self.json(200, {"v": 2})
        if obj is None or not {"n", "q", "a"} <= set(obj) or set(obj) - {"n", "q", "a", "m", "t"} or not isinstance(obj["a"], str) \
                or not isinstance(obj["n"], int) or not isinstance(obj["q"], int) or obj["n"] < 1 or obj["q"] > 65535 \
                or obj["a"] not in ("fight", "bag", "mon", "run", "move", "target", "back") \
                or ("m" in obj) != (obj["a"] == "move") or ("t" in obj) != (obj["a"] == "target") \
                or obj.get("m", 0) > 3 or obj.get("t", 0) > 3:
            return no("json") if token in cfg.control.tokens else self.json(401, {"v": 2, "e": "token"})
        code, out = cfg.control.do(token, obj)
        self.json(code, out)

    def json(self, code, obj, extra=()):
        self.reply(code, json.dumps(obj, separators=(",", ":")).encode(), "application/json", [("Cache-Control", "no-store"), *extra])

    def client_gone(self):
        """True when the peer closed its end (a reload or a closed tab), so the stream's slot is freed."""
        if not select.select([self.connection], [], [], 0)[0]:
            return False
        try:
            return self.connection.recv(1, socket.MSG_PEEK) == b""
        except OSError:
            return True

    def events(self):
        cfg = self.server.cfg
        if cfg.no_sse:
            return self.reply(503, b"events are off (--no-sse)\n")
        with cfg.lock:
            if cfg.streams >= cfg.max_sse:
                busy = True
            else:
                busy = False
                cfg.streams += 1
                cfg.opened += 1
                first = cfg.opened == 1
        if busy:
            return self.reply(503, b"too many clients\n")
        try:
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(b"retry: 2000\n\n")
            self.wfile.flush()
            started = time.monotonic()
            next_ping = started + cfg.ping
            seen = -1
            mute = bool(cfg.mute_first) and first
            while True:
                (name, seq, data), version = cfg.hub.wait(seen, 0.25)
                now = time.monotonic()
                if mute and now - started >= cfg.mute_first:
                    if self.client_gone():
                        return
                    continue  # silent: no snapshot, no heartbeat, the socket stays open
                if version != seen:
                    seen = version
                    self.wfile.write(b"id: %d\ndata: " % seq + data + b"\n\n")
                    self.wfile.flush()
                    next_ping = now + cfg.ping
                elif now >= next_ping:
                    self.wfile.write(HEARTBEAT)
                    self.wfile.flush()
                    next_ping = now + cfg.ping
                if cfg.sse_drop and now - started >= cfg.sse_drop:
                    return
                if self.client_gone():
                    return
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            pass
        finally:
            with cfg.lock:
                cfg.streams -= 1
            self.close_connection = True


class Server(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def main():
    ap = argparse.ArgumentParser(description="Fake game server for web/companion/.")
    ap.add_argument("--port", type=int, default=8765, help="0 picks a free port (default 8765)")
    ap.add_argument("--bind", default="127.0.0.1", help="address to listen on (default 127.0.0.1)")
    ap.add_argument("--web", type=pathlib.Path, default=ROOT / "web/companion")
    ap.add_argument("--fixtures", type=pathlib.Path, default=ROOT / "tests/companion/fixtures")
    ap.add_argument("--fixture", help="serve only this snapshot (a path, or a name or stem in --fixtures)")
    ap.add_argument("--interval", type=float, default=1.0, help="seconds per snapshot when replaying")
    ap.add_argument("--select", action="store_true", help="every snapshot loaded, none rotates; GET /__select/NAME makes one current (for tests)")
    ap.add_argument("--no-sse", action="store_true", help="answer /api/events with 503")
    ap.add_argument("--sse-drop", type=float, default=0, help="close each event stream after this many seconds")
    ap.add_argument("--max-sse", type=int, default=4, help="event streams allowed at once (default 4)")
    ap.add_argument("--max-clients", type=int, default=4, help="requests in flight at once, event streams included (default 4, the game's; 0 = no limit)")
    ap.add_argument("--ping", type=float, default=PING_SECONDS, help="heartbeat period in seconds (default 15)")
    ap.add_argument("--mute-first", type=float, default=0, help="the first event stream goes silent after this many seconds")
    ap.add_argument("--control", action="store_true", help="phone control on: the POST routes of v2, and the fixtures of fixtures/control")
    ap.add_argument("--advance", action="store_true", help="with --control: an accepted command moves to the next snapshot")
    ap.add_argument("--hold-ms", type=int, default=0, help="with --control: each answer waits this long (500 or more: 'timeout')")
    ap.add_argument("--lock-seconds", type=float, default=30, help="with --control: how long five wrong PINs lock the address")
    a = ap.parse_args()
    if a.control and a.fixtures == ROOT / "tests/companion/fixtures":
        a.fixtures = a.fixtures / "control"

    hub = Hub(load_docs(a.fixtures, a.fixture), a.interval, rotate=not a.fixture and not a.select)
    control = Control(hub, a.advance, a.hold_ms, a.lock_seconds) if a.control else None
    srv = Server((a.bind, a.port), Handler)
    srv.cfg = argparse.Namespace(hub=hub, web=a.web, no_sse=a.no_sse, sse_drop=a.sse_drop, max_sse=a.max_sse,
                                 streams=0, clients=0, opened=0, max_clients=a.max_clients, lock=threading.Lock(), ping=a.ping, mute_first=a.mute_first, control=control, select=a.select)
    threading.Thread(target=hub.run, daemon=True).start()
    host, port = srv.server_address[:2]
    log(f"listening on http://{host}:{port}/ with {len(hub.docs)} snapshot(s)"
        + (" (replaying)" if hub.rotate else ""))
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
