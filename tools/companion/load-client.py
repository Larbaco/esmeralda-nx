#!/usr/bin/env python3
"""A phone's load on the companion server, for the frame-cost A/B (tools/nx-g2-ab.sh).

usage: load-client.py [--rate HZ] [--first-port 8765] [--tries 10] [--pin DDDDDD [--commands HZ]] [--region]

Finds the server (a /api/health that answers {"v":1,"up":N} on the first port that does,
tried every half second until it does), then keeps one event stream open and asks for
/api/state HZ times a second (default 10), as a page that polls and streams would, until
it is killed (SIGTERM prints what it did). Standard library only.

v2 (docs/COMPANION.md, "Frame cost"): --pin pairs with phone control first (POST /api/pair, once; a token), and --commands HZ then sends a
command that cannot act, HZ times a second: a `fight` with a question number that is never the open one, so the server parses it, the game
thread judges it (stale, or refused outside a battle) and answers, and nothing is pressed (the A/B's game must stay the one the host's trace
says). --region asks for GET /api/region once, as the Map tab does when it opens.
"""
import argparse
import http.client
import json
import signal
import socket
import sys
import threading
import time

stats = {"state_ok": 0, "state_err": 0, "events": 0, "port": 0, "paired": 0, "commands": 0, "answers": 0, "region_bytes": 0}
stop = threading.Event()


def get(port, path, timeout=5):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout)
    c.request("GET", path)
    r = c.getresponse()
    body = r.read()
    c.close()
    return r.status, body


def post(port, path, body, token=None, timeout=5):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout)
    headers = {"Content-Type": "application/json"}
    if token:
        headers["X-Companion-Token"] = token
    c.request("POST", path, body=json.dumps(body), headers=headers)
    r = c.getresponse()
    data = r.read()
    c.close()
    return r.status, data


def phone(port, pin, hz):
    """Pairs, then sends one never-matching command 1/hz s apart, for ever."""
    token = None
    while not stop.is_set() and token is None:
        try:
            st, body = post(port, "/api/pair", {"pin": pin})
            if st == 200:
                token = json.loads(body)["tok"]
                stats["paired"] = 1
        except (OSError, ValueError, http.client.HTTPException):
            pass
        if token is None:
            time.sleep(1.0)
    n = 0
    nxt = time.monotonic()
    while not stop.is_set() and hz > 0:
        n += 1
        try:
            st, body = post(port, "/api/do", {"n": n, "q": 65535 - (n % 7), "a": "fight"}, token)
            stats["commands"] += 1
            stats["answers"] += st == 200
        except (OSError, http.client.HTTPException):
            pass
        nxt += 1.0 / hz
        time.sleep(max(0.0, nxt - time.monotonic()))


def find(first, tries):
    while not stop.is_set():
        for port in range(first, first + tries):
            try:
                st, body = get(port, "/api/health", timeout=1)
                if st == 200 and json.loads(body).get("v") == 1 and "up" in json.loads(body):
                    return port
            except (OSError, ValueError, http.client.HTTPException):
                pass
        time.sleep(0.5)
    return 0


def stream(port):
    while not stop.is_set():
        try:
            s = socket.create_connection(("127.0.0.1", port), timeout=5)
            s.sendall(b"GET /api/events HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n")
            s.settimeout(1.0)
            while not stop.is_set():
                try:
                    chunk = s.recv(65536)
                except socket.timeout:
                    continue
                if not chunk:
                    break
                stats["events"] += chunk.count(b"\ndata: ") + (1 if chunk.startswith(b"data: ") else 0)
            s.close()
        except OSError:
            time.sleep(0.5)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rate", type=float, default=10.0)
    ap.add_argument("--first-port", type=int, default=8765)
    ap.add_argument("--tries", type=int, default=10)
    ap.add_argument("--pin")
    ap.add_argument("--commands", type=float, default=0.0)
    ap.add_argument("--region", action="store_true")
    a = ap.parse_args()
    signal.signal(signal.SIGTERM, lambda *_: stop.set())
    signal.signal(signal.SIGINT, lambda *_: stop.set())
    port = find(a.first_port, a.tries)
    stats["port"] = port
    if port:
        if a.region:
            try:
                st, body = get(port, "/api/region")
                stats["region_bytes"] = len(body) if st == 200 else -st
            except (OSError, http.client.HTTPException):
                stats["region_bytes"] = -1
        if a.pin:
            threading.Thread(target=phone, args=(port, a.pin, a.commands), daemon=True).start()
        threading.Thread(target=stream, args=(port,), daemon=True).start()
        period = 1.0 / a.rate
        nxt = time.monotonic()
        while not stop.is_set():
            try:
                st, _ = get(port, "/api/state")
                stats["state_ok" if st == 200 else "state_err"] += 1
            except (OSError, http.client.HTTPException):
                stats["state_err"] += 1
            nxt += period
            time.sleep(max(0.0, nxt - time.monotonic()))
    print("load-client:", json.dumps(stats), file=sys.stderr)


main()
