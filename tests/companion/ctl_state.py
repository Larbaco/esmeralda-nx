#!/usr/bin/env python3
"""The executor's view of the battle controller, against pret's own globals (docs/COMPANION.md, "Tests and evidence", tests/companion/ctl-state.sh).

  ctl_state.py check GDB_OUT

GDB_OUT is the output of tests/companion/ctl-state.gdb on the host build. At every host frame hook it printed what the
executor's view (companion_control_view) said (V) and what pret's own variables said (S); the view at the hook of frame N
is what the executor saw at the hook before it, so each V line is held against the S line of the hook before. Checked:
  - at each of the three controller states (HandleInputChooseAction, HandleInputChooseMove, HandleInputChooseTarget) the view's
    kind, battler and cursor are the ones pret's functions and cursors name, and nowhere else is there a question;
  - the three states of the first battler all occurred (the replay walked through them);
  - the battle type flags: at the same state with LINK, SAFARI, WALLY_TUTORIAL, RECORDED or RECORDED_LINK set the view has no
    question (the check calls the executor on a real menu with the flag set, in gdb);
  - the targets: for each of the first battler's four moves, and for a move whose flags let the user be chosen, the set of
    battlers the view offers is the set the game's own HandleInputChooseTarget visits when RIGHT is pressed until the cursor
    comes back (the game's loop, called in gdb).
Prints one line per mismatch and exits 1 if there is any.
"""
import re
import sys
from pathlib import Path

SEL_STATES = {1: "action", 2: "move", 3: "target"}
LINK, SAFARI, WALLY, RECORDED, RECORDED_LINK = 0x2, 0x80, 0x200, 0x1000000, 0x2000000


def parse(line):
    return {k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", line)}


def expected_kind(s):
    """(kind, battler, cursor) the executor must see, from the S line of the hook before."""
    ours = s["in"] and not s["type"] & (LINK | SAFARI | WALLY | RECORDED | RECORDED_LINK)
    if not (ours and s["sel"]):
        return 0, 0, 0
    for battler, f, ca, cm in ((0, s["f0"], s["ca0"], s["cm0"]), (2, s["f2"], s["ca2"], s["cm2"])):
        if battler >= s["count"] or (s["pos0"] if battler == 0 else s["pos2"]) & 1:
            continue
        if f in SEL_STATES:
            return f, battler, {1: ca, 2: cm, 3: s["ct"]}[f]
    return 0, 0, 0


def check(path):
    text = Path(path).read_text(errors="replace")
    errors, seen_kinds, hooks = [], set(), 0
    prev = None
    for line in text.splitlines():
        if line.startswith("V "):
            v = parse(line)
        elif line.startswith("S "):
            s = parse(line)
            if prev is not None:
                kind, battler, cursor = expected_kind(prev)
                hooks += 1
                if (v["k"], v["b"], v["cur"]) != (kind, battler, cursor):
                    errors.append(f"frame {v['frame']}: the view says kind {v['k']} battler {v['b']} cursor {v['cur']}, "
                                  f"pret's variables at the hook before say kind {kind} battler {battler} cursor {cursor}")
                if kind:
                    seen_kinds.add(kind)
                if v["on"] != 1:
                    errors.append(f"frame {v['frame']}: control is not on")
            prev = s
        elif line.startswith("C "):
            c = parse(line)
            if c["view_tg"] != c["game_tg"]:
                errors.append(f"slot {c['slot']} (move {c['move']}, flags {c['flags']}): the view offers battlers {c['view_tg']:04b} "
                              f"but the game's cursor visits {c['game_tg']:04b}")
        elif line.startswith("F "):
            f = parse(line)
            if f["k"] != 0:
                errors.append(f"battle type flag {f['flag']:#x}: the view still has a question (kind {f['k']})")
    wanted = {1, 2, 3}
    for kind in sorted(wanted - seen_kinds):
        errors.append(f"the {SEL_STATES[kind]} state never occurred in the run")
    n_targets = text.count("\nC ") + (1 if text.startswith("C ") else 0)
    n_flags = text.count("\nF ") + (1 if text.startswith("F ") else 0)
    if n_targets != 5:
        errors.append(f"{n_targets} target experiments, want 5")
    if n_flags != 5:
        errors.append(f"{n_flags} battle type flag experiments, want 5")
    for e in errors[:30]:
        print(e)
    print(("FAIL" if errors else "ok") + f": {hooks} frame hooks held against pret's controller states and cursors, "
          f"{n_flags} battle types without a question, {n_targets} target sets against the game's own cursor, {len(errors)} mismatches")
    return 1 if errors else 0


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "check":
        sys.exit(check(sys.argv[2]))
    sys.exit(__doc__)
