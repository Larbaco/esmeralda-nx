#!/usr/bin/env python3
"""robustness.py [BUILD_DIR]: PROBE checks (docs/COMPANION.md, section 3.1) of the one-thread listener on the host.
Needs ESMERALDA_ROM. Prints one line per check."""
import os, socket, subprocess, sys, tempfile, threading, time, urllib.request

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
build = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, "build", "dev")
tmp = tempfile.mkdtemp()
with socket.socket() as s:
    s.bind(("127.0.0.1", 0)); port = s.getsockname()[1]

def get(path="/", timeout=3):
    t = time.monotonic()
    try:
        body = urllib.request.urlopen(f"http://127.0.0.1:{port}{path}", timeout=timeout).read().decode().strip()
    except Exception as e:
        body = f"ERROR {type(e).__name__}"
    return body, (time.monotonic() - t) * 1000

# 0: the port is taken when the game starts, and is freed 3 s later.
blocker = socket.socket(); blocker.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
blocker.bind(("0.0.0.0", port)); blocker.listen(1)
err = open(os.path.join(tmp, "stderr.log"), "w")
game = subprocess.Popen([os.path.join(build, "esmeralda"), "--headless", "--mute", "--frames", "600000",
                         "--companion-probe", str(port), "--settings", os.path.join(tmp, "s.txt"),
                         "--save", os.path.join(tmp, "p.sav")], stderr=err, stdout=subprocess.DEVNULL)
time.sleep(1.5)
print("port taken at start:", get(timeout=1)[0][:40])
blocker.close(); t0 = time.monotonic()
while get(timeout=1)[0].startswith("ERROR") and time.monotonic() - t0 < 5:
    time.sleep(0.1)
print(f"listener bound {time.monotonic() - t0:.1f} s after the port was freed:", get()[0])

# 1: a client that connects and sends nothing, while another asks.
silent = socket.create_connection(("127.0.0.1", port))
body, ms = get()
print(f"request while a silent client is connected: {body!r} in {ms:.0f} ms")
silent.close()

# 2: garbage and a half request.
for name, data in (("binary garbage", os.urandom(300)), ("half a request line", b"GET /api/sta")):
    c = socket.create_connection(("127.0.0.1", port)); c.sendall(data); c.settimeout(2)
    try: got = c.recv(200)[:30]
    except socket.timeout: got = b"(no reply)"
    c.close(); print(f"{name}: server said {got!r}; next request: {get()[0]!r}")

# 3: connection reset before the request.
c = socket.socket(); c.connect(("127.0.0.1", port))
c.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b"\x01\x00\x00\x00\x00\x00\x00\x00"); c.close()
print("after a reset connection:", get()[0])

# 4: 200 connections at once.
res = []
def one(): res.append(get(timeout=5)[0])
ts = [threading.Thread(target=one) for _ in range(200)]
t = time.monotonic(); [x.start() for x in ts]; [x.join() for x in ts]
print(f"200 simultaneous clients: {sum(r.startswith('ok') for r in res)} answered in {time.monotonic() - t:.2f} s")

# 5: the SSE-style path holds the single thread for about two seconds.
sse = threading.Thread(target=lambda: get("/events", timeout=6)); sse.start(); time.sleep(0.3)
body, ms = get(); print(f"request while /events streams: {body!r} after {ms:.0f} ms")
sse.join()

game.terminate(); game.wait(); err.close()
print("log:", " | ".join(l.strip()[:90] for l in open(os.path.join(tmp, "stderr.log")) if l.startswith("companion:"))[:900])
