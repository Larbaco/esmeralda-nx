#!/usr/bin/env python3
"""sse-capture.py URL [SECONDS]: opens URL (an event stream), prints each line with the
milliseconds since the connection, to show that events arrive as they are sent."""
import socket, sys, time, urllib.parse

u = urllib.parse.urlparse(sys.argv[1])
limit = float(sys.argv[2]) if len(sys.argv) > 2 else 15
s = socket.create_connection((u.hostname, u.port), timeout=5)
t0 = time.monotonic()
s.sendall(f"GET {u.path or '/'} HTTP/1.1\r\nHost: {u.netloc}\r\nAccept: text/event-stream\r\n\r\n".encode())
buf = b""
s.settimeout(limit)
try:
    while time.monotonic() - t0 < limit:
        chunk = s.recv(4096)
        if not chunk:
            print(f"{(time.monotonic() - t0) * 1000:7.0f} ms  <closed by the server>")
            break
        buf += chunk
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1)
            print(f"{(time.monotonic() - t0) * 1000:7.0f} ms  {line.decode(errors='replace').rstrip()}")
except socket.timeout:
    print(f"{limit * 1000:7.0f} ms  <timeout>")
