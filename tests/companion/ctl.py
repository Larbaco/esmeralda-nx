#!/usr/bin/env python3
"""Phone control (docs/COMPANION.md, "The input path", "The judgement of a command"): wild and double battles won from HTTP on the host build, and the proof
that the game cannot tell the phone's taps from button presses.

usage: ctl.py BUILD_DIR BASE_SAVE OUT_DIR [single|double|all]     (tests/companion/ctl.sh runs it)
       BASE_SAVE is tests/companion/make-field-save.sh's base.sav; this script makes its own fixtures from it.
       PHONE CONTROL and its PIN are lines of each run's settings.txt, as the console keeps them.

single: a MUDKIP L5 with four moves against a wild LOTAD on Route 102.
  1. BASELINE: tests/companion/ctl-base.replay wins it with BUTTON PRESSES (three turns by hand, then the automatic player).
  2. HTTP: tests/companion/ctl.replay is the same game up to the first menu; from there the console's side presses A
     through the messages ("messages until !in_battle") and THIS SCRIPT plays the menus: it pairs with the PIN and,
     for every question the snapshot's "ctl" names, POSTs the same three turns and then TACKLE.
  3. THE GAME CANNOT TELL: ESM_KEYLOG records the keys the game was given at every frame. The HTTP run's key log is
     turned into a replay of plain button presses; played with no phone and no control it must give the same game:
     the same key log, snapshots (but ctl), trace and outcome. (The RNG advances every frame, as on the GBA: the same
     taps a frame later give another battle, as a person's timing does, so the equivalence is frame for frame.)
  4. SAFETY in the same run: a command outside a battle, with no token, a wrong one, a foreign Origin, a duplicate, a
     stale question, a wrong-state action, a flood, wrong PINs to the lockout; every one is a line in the game's log.
     At the end, the PIN and the token are in no line of any log, and the PIN's digits are in no file of the run but
     settings.txt; every snapshot of the run passes the schema with phone control on.
double: COMBUSKEN and MARSHTOMP against the twins GINA & MIA (tests/wide-battles2/double.replay's battle): the action,
  move and target menus of both battlers, B at a target choice and at the partner's menu, then the same proof 3.
"""
import http.client
import json
import os
import pathlib
import re
import subprocess
import sys
import time

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PIN = "482916"
BUILD = BASE_SAVE = OUT = None  # set by main(); tests/companion/ctl-nx.py (the NRO under Ryujinx) imports the phone's side of this file
sys.path.insert(0, str(HERE))
import harness  # noqa: E402
from harness import check  # noqa: E402


def fixture(name, *args):
    path = OUT / f"{name}.sav"
    subprocess.run([sys.executable, "-I", str(ROOT / "tools/save-fixture.py"), str(BASE_SAVE), str(path), *args], check=True, capture_output=True)
    return path


class Game:
    def __init__(self, name, save, replay, extra, env=None, control=False):
        self.dir = OUT / name
        self.dir.mkdir(parents=True, exist_ok=True)
        # PHONE CONTROL and its PIN are lines of settings.txt (docs/COMPANION.md, "The PIN"); a plain-button run has neither
        (self.dir / "settings.txt").write_text(f"companion_control=on\ncompanion_pin={PIN}\n" if control else "")
        self.save = save
        args = [str(BUILD / "esmeralda"), "--headless", "--mute", "--save", str(save), "--settings", str(self.dir / "settings.txt"),
                "--replay", str(replay), "--replay-out", str(self.dir), "--companion-log", str(self.dir / "snap.log"),
                "--trace", str(self.dir / "trace.txt"), *extra]
        self.out = open(self.dir / "stdout.log", "w")
        self.err = open(self.dir / "stderr.log", "w")
        self.proc = subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=self.out, stderr=self.err,
                                     env={**os.environ, "ESM_KEYLOG": str(self.dir / "keys.log"), **(env or {})})

    def text(self, which):
        return (self.dir / f"{which}.log").read_text(errors="replace")

    def wait_line(self, which, pattern, timeout=120):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            m = re.search(pattern, self.text(which))
            if m:
                return m
            if self.proc.poll() is not None:
                time.sleep(0.2)
                return re.search(pattern, self.text(which))
            time.sleep(0.02)
        return None

    def finish(self, timeout=240):
        try:
            rc = self.proc.wait(timeout)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            rc = -9
        self.out.close()
        self.err.close()
        return rc


def trajectory(snap_log):
    """The battle as the snapshots tell it, squeezed: (your hp, foe bar, your PPs) each time one changed."""
    out = []
    for line in pathlib.Path(snap_log).read_text().splitlines():
        b = json.loads(line).get("battle")
        if not b or not b["you"] or not b["foe"]:
            continue
        y, f = b["you"][0], b["foe"][0]
        row = (y["hp"], f["bar"], tuple(m["pp"] for m in y["moves"]))
        if not out or out[-1] != row:
            out.append(row)
    return out


def plan_of(traj):
    """Which move slot each turn used, read off the PP that went down."""
    return [i for a, b in zip(traj, traj[1:]) for i, (x, y) in enumerate(zip(a[2], b[2])) if y < x]


KEY_NAMES = [(0x001, "A"), (0x002, "B"), (0x004, "SELECT"), (0x008, "START"), (0x010, "RIGHT"), (0x020, "LEFT"), (0x040, "UP"),
             (0x080, "DOWN"), (0x100, "R"), (0x200, "L")]


def keys_to_replay(key_log, last_frame, path):
    """A replay script that presses, as plain buttons, exactly the keys of a key log ("frame keys synthetic", one line
    for each frame the keys changed), so that frame N reads what frame N read in the run that made the log,
    and the replay ends at last_frame too."""
    name = lambda k: "+".join(n for b, n in KEY_NAMES if k & b)  # noqa: E731
    events = [(int(f), int(k, 16)) for f, k, _ in (line.split() for line in pathlib.Path(key_log).read_text().splitlines())]
    segs, t, state = [], 1, 0
    for f, k in events:
        if f > t:
            segs.append((state, f - t))
        t, state = f, k
    if last_frame > t:
        segs.append((state, last_frame - t))
    out = ["# every frame's keys of a run, as taps and holds (made by tests/companion/ctl.py from ESM_KEYLOG)"]
    i = 0
    while i < len(segs):
        k, n = segs[i]
        j, taps = i, 0
        while k and j + 1 < len(segs) and segs[j] == (k, 1) and segs[j + 1] == (0, 1):
            taps, j = taps + 1, j + 2
        if taps:
            out.append(f"press {name(k)} {taps}")
            i = j
            continue
        out.append(f"hold {name(k)} {n}" if k else f"wait {n}")
        i += 1
    pathlib.Path(path).write_text("\n".join(out) + "\n")
    return len(out)


def snapshots_without_control(snap_log):
    """The run's snapshots as text, with what only phone control adds taken out (ctl, the battler ids b) and the counter
    seq, one row for each change."""
    rows = []
    for line in pathlib.Path(snap_log).read_text().splitlines():
        d = json.loads(line)
        d.pop("seq", None)
        d.pop("ctl", None)
        for side in ("you", "foe"):
            for e in (d.get("battle") or {}).get(side, []):
                e.pop("b", None)
        row = json.dumps(d, sort_keys=True)
        if not rows or rows[-1] != row:
            rows.append(row)
    return rows


def state(port):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    c.request("GET", "/api/state")
    d = json.loads(c.getresponse().read())
    c.close()
    return d


def post(port, path, body, headers=None, raw=None):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    c.request("POST", path, body=raw if raw is not None else json.dumps(body, separators=(",", ":")),
              headers={"Content-Type": "application/json", **(headers or {})})
    r = c.getresponse()
    data = r.read()
    c.close()
    try:
        return r.status, json.loads(data)
    except ValueError:
        return r.status, data.decode("latin-1")


class Phone:
    """The page's side: a token, a sequence number, and commands."""

    def __init__(self, port):
        self.port, self.n, self.tok = port, 0, None

    def pair(self, pin=PIN):
        st, body = post(self.port, "/api/pair", {"pin": pin})
        if st == 200:
            self.tok = body["tok"]
        return st, body

    def send(self, act, q, n=None, **arg):
        """n=None: a new sequence number; n=K: the same one again (a retry after a timeout)."""
        if n is None:
            self.n += 1
            n = self.n
        st, body = post(self.port, "/api/do", {"n": n, "q": q, "a": act, **arg}, headers={"X-Companion-Token": self.tok})
        return n, st, body


def auth_and_protocol_checks(port, phone):
    """What needs no battle: the refusals of the two routes, before and after pairing."""
    st, body = post(port, "/api/do", {"n": 1, "q": 0, "a": "fight"})
    check("3 a command without a token is 401", st == 401 and body.get("e") == "token", f"{st} {body}")
    st, body = post(port, "/api/do", {"n": 1, "q": 0, "a": "fight"}, headers={"X-Companion-Token": "A" * 26})
    check("3 a command with a made-up token is 401", st == 401, f"{st} {body}")
    st, body = post(port, "/api/pair", {"pin": PIN}, headers={"Origin": "http://evil.example"})
    check("3 a pairing from another origin is 403", st == 403, f"{st} {body}")
    st, body = post(port, "/api/pair", None, raw='{"pin":"%s"}' % PIN, headers={"Content-Type": "text/plain"})
    check("3 a pairing that is not application/json is 415", st == 415, f"{st} {body}")
    st, body = post(port, "/api/pair", None, raw="x" * 500)
    check("3 a body over 160 bytes is 413", st == 413, f"{st}")
    st, body = post(port, "/api/pair", None, raw='{"pin":"%s","x":1}' % PIN)
    check("3 a pairing body with an extra key is 400", st == 400, f"{st} {body}")
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    c.putrequest("POST", "/api/pair")
    c.putheader("Content-Type", "application/json")
    c.endheaders()
    check("3 a POST with no Content-Length is 411", c.getresponse().status == 411)
    c.close()
    st, body = post(port, "/api/pair", {"pin": "000000"})
    check("3 a wrong PIN is 401 and says how many tries are left", st == 401 and body.get("left") == 4, f"{st} {body}")
    st, body = phone.pair()
    check("3 the right PIN pairs: 200, a 26-character token, a lifetime", st == 200 and len(body.get("tok", "")) == 26 and body.get("ttl") == 43200, f"{st} {body}")
    d = state(port)
    check("3 control is on: the snapshot has ctl, and no question outside a battle", d.get("ctl", {}).get("k") is None and d["scene"] != "battle", json.dumps(d.get("ctl")))
    _, st, body = phone.send("fight", d["ctl"]["q"])
    check("3 a command outside a battle is stale (nothing pressed)", st == 200 and body["r"] == "stale", f"{st} {body}")


def wrong_state_matrix(phone, ctl, kind_label):
    """At a question: every action that does not belong to it, with the right q, and a stale q: all refused."""
    q = ctl["q"]
    wrong = {"action": [("move", {"m": 0}), ("target", {"t": 1})], "move": [("fight", {}), ("run", {}), ("target", {"t": 1})],
             "target": [("fight", {}), ("move", {"m": 0})]}[kind_label]
    if kind_label == "action" and not ctl.get("back"):
        wrong.append(("back", {}))
    answers = []
    for act, arg in wrong:
        _, st, body = phone.send(act, q, **arg)
        answers.append((act, body.get("r")))
    _, st, body = phone.send("fight" if kind_label == "action" else "back", (q - 1) & 0xFFFF)
    answers.append(("stale q", body.get("r")))
    ok = all(r in ("bad", "stale") for _, r in answers)
    check(f"3 at a {kind_label} question every action that does not belong to it, and a stale q, is bad or stale (nothing pressed)", ok, str(answers))


def play(phone, policy, label, limit=150, wait_s=0.0):
    """The phone's loop: read the snapshot, answer each new question by the policy. Returns the answers and the wall time.
    wait_s: a pause between two reads while nothing asks (the NRO's tests, where each read is a connection through Ryujinx)."""
    last_q, results, t0, seen_battle, tries = None, [], time.monotonic(), False, {}
    deadline = time.monotonic() + limit
    while time.monotonic() < deadline:
        d = state(phone.port)
        if d["scene"] != "battle":
            if seen_battle:
                break
            time.sleep(wait_s)
            continue
        seen_battle = True
        ctl = d["ctl"]
        if ctl["k"] is None or ctl["q"] == last_q:
            time.sleep(max(0.002, wait_s))
            continue
        act, arg = policy(d, ctl)
        if act is None:
            last_q = ctl["q"]
            continue
        n, st, body = phone.send(act, ctl["q"], **arg)
        results.append((ctl["k"], act, body.get("r")))
        tries[ctl["q"]] = tries.get(ctl["q"], 0) + 1
        if body.get("r") == "timeout" and tries[ctl["q"]] < 4:
            time.sleep(2.2)  # the console did not answer in 500 ms (here: held for 2 s): when it is back, the same n again
            n, st, body = phone.send(act, ctl["q"], n=n, **arg)
            results.append((ctl["k"], act, body.get("r")))
        if body.get("r") == "stale" and tries[ctl["q"]] < 4:
            continue  # the question may still be open: ask the game again, with a new n
        last_q = ctl["q"]
        if body.get("r") != "ok":
            print(f"   {label}: answer {body} for {act} {arg}")
    return results, time.monotonic() - t0


def equivalence(game, label, name):
    """3. the HTTP run's keys, replayed as plain buttons: the same game."""
    end_of = lambda g: int((re.findall(r"^\s*(\d+)  PASS", g.text("stdout"), re.M) or [-1])[-1])  # noqa: E731
    end_frame = end_of(game)
    n_lines = keys_to_replay(game.dir / "keys.log", end_frame, OUT / f"{name}-keys.replay")
    print(f"   {label}: the key log of the HTTP run ({len((game.dir / 'keys.log').read_text().splitlines())} frames of change) is a replay of {n_lines} lines")
    btn = Game(f"{name}-buttons", game.save, OUT / f"{name}-keys.replay", [])
    rc = btn.finish()
    check(f"5 {label}: the replay of the HTTP run's keys, as plain buttons with no phone and no control, passes", rc == 0 and "PASS" in btn.text("stdout"), f"rc={rc}")
    check(f"5 {label}: both runs end at the same frame", end_of(btn) == end_frame, f"{end_frame} vs {end_of(btn)}")
    check(f"5 {label}: no listener, no pairing, no ctl line in that run", not re.search(r"companion: (listening|pair|ctl)", btn.text("stderr")))
    keys_of = lambda p: [" ".join(line.split()[:2]) for line in pathlib.Path(p).read_text().splitlines()]  # noqa: E731 (the third column is the phone's)
    check(f"5 {label}: the game was given the same keys at every frame", keys_of(game.dir / "keys.log") == keys_of(btn.dir / "keys.log"))
    a, b = snapshots_without_control(game.dir / "snap.log"), snapshots_without_control(btn.dir / "snap.log")
    check(f"5 {label}: the same snapshots, one for one, from the first frame to the last", a == b and len(a) > 50, f"{len(a)} vs {len(b)}")
    check(f"5 {label}: the same trace of callbacks, maps and positions", (game.dir / "trace.txt").read_text() == (btn.dir / "trace.txt").read_text())
    over_h, over_b = (re.search(r"battle over: (.*)", g.text("stdout")) for g in (game, btn))
    check(f"5 {label}: the same battle outcome and party", over_b is not None and over_h is not None and over_b.group(1) == over_h.group(1))


def logs_checks(game, label):
    err = game.text("stderr")
    accepts = re.findall(r"companion: ctl accept n=(\d+) q=(\d+) act=(\w+) arg=(\d+) at kind=(\d) q=(\d+) -> ok", err)
    drops = re.findall(r"companion: ctl drop n=(\d+) q=(\d+) act=(\w+) arg=(\d+) at kind=(\d) q=(\d+) -> (\w+)", err)
    ends = re.findall(r"companion: ctl end n=(\d+) act=(\w+) r=([\w-]+) frames=(\d+)", err)
    print(f"   {label}: the game's log: {len(accepts)} accepted, {len(drops)} dropped ({sorted(set(d[6] for d in drops))}), ends {sorted(set(e[2] for e in ends))}")
    check(f"4 {label}: every accepted command named the question that was waiting (q equal)", bool(accepts) and all(a[1] == a[5] for a in accepts))
    check(f"4 {label}: every command ended 'done' (the menu was left by the press)", bool(ends) and all(e[2] == "done" for e in ends), str(sorted(set(e[2] for e in ends))))
    keys = [line.split() for line in (game.dir / "keys.log").read_text().splitlines()]
    synth = [k for k in keys if int(k[2], 16) != 0]
    check(f"4 {label}: the game saw only A, B and the D-pad from the phone (never START, SELECT, L, R)", all(int(k[2], 16) & ~0x0F3 == 0 for k in synth))
    key_lines = re.findall(r"companion: ctl key (\w+) frame=(\d+) kind=(\d) q=(\d+)", err)
    check(f"4 {label}: every key the phone pressed was pressed while a question (action, move, target) waited: kind 1-3, never 0",
          bool(key_lines) and all(k[2] in "123" for k in key_lines), str(key_lines[:5]))
    check(f"4 {label}: the key log and the ctl key lines are the same frames (nothing pressed that the log does not say)",
          sorted(int(k[0]) for k in synth) == sorted(int(k[1]) for k in key_lines))
    cost = re.search(r"ctl cost: (\d+) frames with no question mean (\d+) ns, (\d+) with one mean (\d+) ns, max (\d+) ns", err)
    if cost:
        print(f"   {label}: cost of companion_control_frame: no question mean {cost.group(2)} ns over {cost.group(1)} frames; with a question "
              f"{cost.group(4)} ns over {cost.group(3)}; max {cost.group(5)} ns")
    check(f"4 {label}: the PIN is never logged", PIN not in err)
    snaps = subprocess.run([sys.executable, "-I", str(ROOT / "tools/companion/check-schema.py"), "--control", "on", "--lang", "en", str(game.dir / "snap.log")],
                           capture_output=True, text=True)
    check(f"4 {label}: every snapshot of the run (ctl in every scene, the battler ids in the battle) passes the schema with phone control on",
          snaps.returncode == 0, snaps.stdout[-300:])
    leaks = [str(p.relative_to(game.dir)) for p in game.dir.rglob("*") if p.is_file() and p.name != "settings.txt" and PIN.encode() in p.read_bytes()]
    check(f"4 {label}: the PIN's digits are in no file of the run but settings.txt", not leaks, str(leaks))


# ======================================================================================================================
def single():
    save = fixture("ctl", "party:0", "mon:0:SPECIES_MUDKIP:5:MOVE_MUD_SLAP/MOVE_GROWL/MOVE_WATER_GUN/MOVE_TACKLE",
                   "mon:1:SPECIES_RALTS:8:MOVE_GROWL/MOVE_CONFUSION", "item:ITEM_POTION:5", "money:3200")
    base = Game("single-base", save, HERE / "ctl-base.replay", [])
    rc = base.finish()
    check("1 the baseline replay passes (a wild battle won with button presses)", rc == 0 and "PASS" in base.text("stdout"), f"rc={rc}")
    base_over = re.search(r"battle over: (.*)", base.text("stdout"))
    hand = plan_of(trajectory(base.dir / "snap.log"))
    print(f"   baseline: {base_over.group(1) if base_over else None}; moves by turn {hand}")
    check("1 the baseline won in more than three turns", base_over is not None and base_over.group(1).startswith("WON") and len(hand) > 3, str(hand))
    plan = hand[:3] + [3] * 40  # slots 2, 0, 1 as by hand, then TACKLE (slot 3) as the automatic player chose

    game = Game("single-http", save, HERE / "ctl.replay", ["--companion-port", "0", "--companion-pace-us", "1000", "--companion-hold", "6"],
                control=True)
    m = game.wait_line("stderr", r"companion: listening 0\.0\.0\.0:(\d+)")
    check("2 the server listens with control on", m is not None)
    if m is None:
        game.proc.kill()
        return
    port = int(m.group(1))
    phone = Phone(port)
    auth_and_protocol_checks(port, phone)
    check("2 the replay reached the first menu", game.wait_line("stdout", r"# CTL-BATTLE-OPEN", timeout=120) is not None)
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    c.request("GET", "/api/region")
    region = c.getresponse()
    blob = region.read()
    c.close()
    check("2 GET /api/region (the Hoenn map, read from the ROM) is 16,400 bytes, no-store and needs no token", region.status == 200
          and len(blob) == 16400 and blob[:4] == b"HRM1" and region.getheader("Cache-Control") == "no-store", f"{region.status} {len(blob)}")
    (OUT / "region.bin").write_bytes(blob)

    flags = {"action": False, "move": False}
    turn = [0]

    def policy(d, ctl):
        if ctl["k"] == "action":
            if not flags["action"]:
                flags["action"] = True
                wrong_state_matrix(phone, ctl, "action")
                flood = [(lambda r: (r[1], r[2].get("r") or r[2].get("e")))(phone.send("back", ctl["q"])) for _ in range(40)]
                check("3 a flood of commands is cut by the token's rate limit (429) after its burst of 20",
                      any(s == 429 for s, _ in flood) and sum(1 for s, _ in flood if s == 200) <= 21, str(flood[:25]))
                time.sleep(2.0)  # the token's budget refills at 10 a second
            return "fight", {}
        if ctl["k"] == "move":
            if not flags["move"]:
                flags["move"] = True
                wrong_state_matrix(phone, ctl, "move")
            slot = plan[turn[0]]
            turn[0] += 1
            return "move", {"m": slot}
        return None, {}

    results, wall = play(phone, policy, "single")
    st, body = post(port, "/api/do", {"n": phone.n, "q": 0, "a": "fight"}, headers={"X-Companion-Token": phone.tok})
    check("3 the same n sent again is dup (nothing pressed twice)", body.get("r") == "dup", f"{st} {body}")
    check("2 the battle was won from HTTP: the replay saw the battle close", game.wait_line("stdout", r"# CTL-BATTLE-CLOSED", timeout=60) is not None)
    over = re.search(r"battle over: (.*)", game.text("stdout"))
    check("2 every command that was answered was ok", all(r[2] == "ok" for r in results), str(results))
    check("2 the battle is WON", over is not None and over.group(1).startswith("WON"), over and over.group(1))
    print(f"   http: {over.group(1) if over else None}; {turn[0]} turns in {wall:.2f} s of wall time")
    fails = []
    for i in range(6):  # the lockout, with the game still holding the server up
        st, body = post(port, "/api/pair", {"pin": "00000%d" % (i + 1)})
        fails.append((st, body.get("e")))
    check("3 five wrong PINs from one address lock it out: 429 and the wait", fails[-1][0] == 429 and fails[-1][1] == "locked" and fails[0][0] == 401, str(fails))
    st, body = post(port, "/api/pair", {"pin": PIN})
    check("3 while locked out even the right PIN is refused (429)", st == 429, f"{st} {body}")
    rc = game.finish()
    check("2 the game ended cleanly", rc == 0, f"rc={rc}")
    err = game.text("stderr")
    check("4 pair, wrong-PIN and lockout lines are in the game's log, and the token is not", all(s in err for s in ("pair ok", "pair wrong", "pair peer-lock")) and phone.tok not in err)
    logs_checks(game, "single")
    equivalence(game, "single", "single")


def double():
    save = fixture("ctl-double", "party:0", "mon:0:SPECIES_COMBUSKEN:20:MOVE_EMBER/MOVE_SCRATCH/MOVE_DOUBLE_KICK/MOVE_GROWL",
                   "mon:1:SPECIES_MARSHTOMP:20:MOVE_WATER_GUN/MOVE_TACKLE/MOVE_MUD_SHOT/MOVE_GROWL", "warp:MAP_ROUTE104:25:16")
    base = Game("double-base", save, HERE / "ctl-double-base.replay", [])
    rc = base.finish()
    base_over = re.search(r"battle over: (.*)", base.text("stdout"))
    check("1 double: the baseline replay (button presses) passes and wins", rc == 0 and base_over is not None and base_over.group(1).startswith("WON"), f"rc={rc}")
    print(f"   double baseline: {base_over.group(1) if base_over else None}")
    game = Game("double-http", save, HERE / "ctl-double.replay", ["--companion-port", "0", "--companion-pace-us", "1000", "--companion-hold", "3",
                                                               "--companion-stall-ms", "2000"], control=True)
    m = game.wait_line("stderr", r"companion: listening 0\.0\.0\.0:(\d+)")
    if m is None:
        game.proc.kill()
        check("2 double: the server listens", False)
        return
    port = int(m.group(1))
    phone = Phone(port)
    st, body = phone.pair()
    check("2 double: paired", st == 200, f"{st} {body}")
    check("2 double: the replay reached the first menu", game.wait_line("stdout", r"# CTL-BATTLE-OPEN", timeout=120) is not None)
    seen = {"targets": [], "partner_back": False, "target_back": False, "matrix_target": False, "kinds": [], "chosen": []}

    def policy(d, ctl):
        seen["kinds"].append((ctl["k"], ctl["b"]))
        foes = {e["b"] for e in d["battle"]["foe"]}
        if ctl["k"] == "action":
            if ctl["b"] == 2 and not seen["partner_back"]:
                seen["partner_back"] = True
                check("3 double: the partner's action menu offers back (B cancels to the first battler's menu)", ctl.get("back") is True)
                return "back", {}
            return "fight", {}
        if ctl["k"] == "move":
            return "move", {"m": 0}
        if ctl["k"] == "target":
            seen["targets"].append(list(ctl["tg"]))
            if not seen["matrix_target"]:
                seen["matrix_target"] = True
                wrong_state_matrix(phone, ctl, "target")
                time.sleep(1.5)
            if not seen["target_back"]:
                seen["target_back"] = True
                return "back", {}
            choices = [t for t in ctl["tg"] if t in foes]
            seen["chosen"].append(choices[-1])
            return "target", {"t": choices[-1]}  # the last foe in the list: the cursor starts on the first and must travel
        return None, {}

    results, wall = play(phone, policy, "double")
    check("2 double: the battle was won from HTTP", game.wait_line("stdout", r"# CTL-BATTLE-CLOSED", timeout=120) is not None)
    over = re.search(r"battle over: (.*)", game.text("stdout"))
    check("2 double: WON", over is not None and over.group(1).startswith("WON"), over and over.group(1))
    err = game.text("stderr")
    check("3 double: the command the game held for two seconds (a HOME or a sleep in miniature) was answered 'timeout' to the phone ...",
          results[0][2] == "timeout", str(results[:3]))
    check("3 double: ... the game dropped it as stale and pressed nothing for it (its log line comes before the accepted n=1)",
          bool(re.search(r"ctl drop n=1 q=\d+ act=fight arg=0 at kind=1 q=\d+ -> stale", err)) and err.index("ctl drop n=1 ") < err.index("ctl accept n=1 "))
    check("3 double: ... a late command uses its n up for nothing: the same n sent again was accepted, and everything else was ok",
          results[1][2] == "ok" and all(r[2] == "ok" for r in results[1:]), str(results[:4]))
    print(f"   double: {over.group(1) if over else None}; {len(results)} commands in {wall:.2f} s, targets offered {seen['targets'][:3]}, chosen {seen['chosen'][:4]}")
    print(f"   double: questions in order {seen['kinds'][:14]}")
    check("3 double: both battlers were asked (battler ids 0 and 2)", {b for k, b in seen["kinds"]} >= {0, 2})
    check("3 double: B at a target choice went back to the move menu and B at the partner's menu back to the first battler's",
          seen["target_back"] and seen["partner_back"])
    check("3 double: the target choice offered the foes and the partner, never the user", bool(seen["targets"]) and all(1 in t and 3 in t and 2 in t and 0 not in t for t in seen["targets"][:1]), str(seen["targets"][:3]))
    rc = game.finish()
    check("2 double: the game ended cleanly", rc == 0, f"rc={rc}")
    logs_checks(game, "double")
    equivalence(game, "double", "double")


def main():
    global BUILD, BASE_SAVE, OUT
    BUILD = pathlib.Path(sys.argv[1]).resolve()
    BASE_SAVE = pathlib.Path(sys.argv[2]).resolve()
    OUT = pathlib.Path(sys.argv[3]).resolve()
    which = sys.argv[4] if len(sys.argv) > 4 else "all"
    OUT.mkdir(parents=True, exist_ok=True)
    if which in ("single", "all"):
        single()
    if which in ("double", "all"):
        double()
    return harness.failed


if __name__ == "__main__":
    sys.exit(main())
