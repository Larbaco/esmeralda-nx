"""What the companion's end-to-end scripts (e2e.py, e2e-nx.py, ctl.py, browser-nx.py) share: the PASS/FAIL line,
one HTTP request, an /api/events client, and the port's folder on the emulated SD card (RYU_ROOT as tools/ryu-run.sh).
`failed` is the scripts' exit status: read it as harness.failed."""
import http.client
import json
import os
import pathlib
import socket
import threading
import time

failed = 0
SD = pathlib.Path(os.environ.get("RYU_ROOT") or (os.environ.get("TMPDIR") or "/tmp") + "/esmeralda-ryu") / "sdcard/switch/esmeralda-nx"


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


class Stream(threading.Thread):
    """An /api/events client that records (seconds, seq, snapshot) per event."""

    def __init__(self, port):
        super().__init__(daemon=True)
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
