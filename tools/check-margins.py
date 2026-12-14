#!/usr/bin/env python3
"""Checks esmeralda-nx's widescreen frames (docs/WIDESCREEN.md).

    tools/check-margins.py --wide DIR --check DIR --narrow DIR --trace FILE

The three directories hold the same frame numbers (fNNNNN.png) from three
runs of the same inputs: the default 284-wide run with --wide-debug, the
same with --wide-check (the field redraws its whole wide view from the map
grid every frame: the reference), and --narrow (the GBA's 240-wide frames).
The trace is the wide run's --trace, which says which frames were wide.

Checks, each over every frame given:
  center      the wide frame's center 240 columns equal the narrow frame,
              except, in a battle, the text box's outer columns, whose
              border moved out to the frame's edges (as
              tools/check-battle-margins.py, which checks the battles)
  pillarbox   a narrow frame's 22-column bars are black
  undrawn     a wide frame's margins have no magenta: a cell the field
              never drew (--wide-debug draws those magenta)
  garbage     a wide frame's margins equal the reference run's: every
              margin dot is the map the field shows there, drawn fresh
  switch      where the width changes, the last frame of the old width or
              the first of the new one is black: the change is a cut to or
              from black, never margins appearing beside a picture
  scroll      while the camera walks sideways, what a margin shows is what
              the GBA's own 240 columns show once the camera gets there
              (the frame 32 later or earlier, aligned on the screen), on the
              rows the alignment found static (no NPC or animated tile) below
              the map name popup's band (rows 0-39: a window fixed to the
              screen, which can cover the reference frame's columns)
Exit status 0 when every check passes.
"""
import argparse
import bisect
import importlib.util
import os
import sys

from PIL import Image

GBA_WIDTH = 240
HEIGHT = 160
MAGENTA = (248, 0, 248)  # PPU_WIDE_DEBUG_COLOUR 0x7C1F as 8-bit RGB
SCROLL_FRAMES = 32  # two steps: a margin's dots are well inside the screen
# Between the two frames flowers animate and NPCs walk through a margin on a
# static row: up to 7% of a margin on this route. A ring column left stale
# costs far more (a test build that never drew the new column: down to 71%).
SCROLL_MIN_EQUAL = 0.9
POPUP_ROWS = 40  # the map name popup: BG0 at the top left of the GBA screen
_spec = importlib.util.spec_from_file_location(
    "check_battle_margins", os.path.join(os.path.dirname(os.path.abspath(__file__)), "check-battle-margins.py"))
battle = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(battle)


def load(path):
    image = Image.open(path).convert("RGB")
    return image.width, image.tobytes()


def row(data, width, y, x0, x1):
    return data[(y * width + x0) * 3:(y * width + x1) * 3]


def columns(data, width, x0, x1):
    return b"".join(row(data, width, y, x0, x1) for y in range(HEIGHT))


class Trace:
    """The wide flag of every frame, from --trace's change lines."""

    def __init__(self, path):
        self.frames, self.wide, self.pos, self.callback = [], [], [], []
        with open(path) as f:
            for line in f:
                if line.startswith("#"):
                    continue
                parts = line.split()
                self.frames.append(int(parts[0]))
                self.wide.append(parts[-1] == "1")
                self.pos.append(tuple(parts[2:5]))
                self.callback.append(parts[1])

    def at(self, frame):
        i = bisect.bisect_right(self.frames, frame) - 1
        return (self.wide[i], self.pos[i]) if i >= 0 else (False, None)

    def in_battle(self, frame):
        i = bisect.bisect_right(self.frames, frame) - 1
        return i >= 0 and self.callback[i] in battle.BATTLE_CALLBACKS

    def switches(self):
        return [f for i, f in enumerate(self.frames) if i > 0 and self.wide[i] != self.wide[i - 1]]


def best_shift(a, b, width, margin):
    """The dx for which frame b's screen equals frame a's shifted by dx (a
    dot at x in a is at x - dx in b), and the rows that match: the shift with
    the most identical rows of 112 screen dots."""
    best, best_rows = 0, []
    x0 = margin + 64
    for dx in range(-48, 49):
        rows = [y for y in range(HEIGHT) if row(a, width, y, x0, x0 + 112) == row(b, width, y, x0 - dx, x0 - dx + 112)]
        if len(rows) > len(best_rows):
            best, best_rows = dx, rows
    return best, best_rows


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--wide", required=True)
    parser.add_argument("--check", required=True)
    parser.add_argument("--narrow", required=True)
    parser.add_argument("--trace", required=True)
    args = parser.parse_args()

    trace = Trace(args.trace)
    names = sorted(n for n in os.listdir(args.narrow) if n.endswith(".png"))
    frames = {int(n[1:-4]): n for n in names}
    failures = {k: [] for k in ("center", "pillarbox", "undrawn", "garbage", "switch", "scroll")}
    counted = {k: 0 for k in failures}
    images = {}

    for frame, name in sorted(frames.items()):
        width, wide = load(os.path.join(args.wide, name))
        _, check = load(os.path.join(args.check, name))
        _, narrow = load(os.path.join(args.narrow, name))
        margin = (width - GBA_WIDTH) // 2
        images[frame] = (width, wide)
        counted["center"] += 1
        in_battle = trace.in_battle(frame)
        if battle.gba_part(columns(wide, width, margin, margin + GBA_WIDTH), in_battle) != \
                battle.gba_part(narrow, in_battle) or columns(check, width, margin, margin + GBA_WIDTH) != \
                columns(wide, width, margin, margin + GBA_WIDTH):
            failures["center"].append(frame)
        is_wide, _ = trace.at(frame)
        sides = columns(wide, width, 0, margin) + columns(wide, width, margin + GBA_WIDTH, width)
        if not is_wide:
            counted["pillarbox"] += 1
            if sides.strip(b"\0"):
                failures["pillarbox"].append(frame)
            continue
        counted["undrawn"] += 1
        pixels = [tuple(sides[i:i + 3]) for i in range(0, len(sides), 3)]
        if MAGENTA in pixels:
            failures["undrawn"].append((frame, pixels.count(MAGENTA)))
        counted["garbage"] += 1
        reference = columns(check, width, 0, margin) + columns(check, width, margin + GBA_WIDTH, width)
        if sides != reference:
            differing = sum(sides[i:i + 3] != reference[i:i + 3] for i in range(0, len(sides), 3))
            failures["garbage"].append((frame, differing))

    for frame in trace.switches():
        if frame - 1 not in frames or frame not in frames:
            continue
        counted["switch"] += 1
        if images[frame - 1][1].strip(b"\0") and images[frame][1].strip(b"\0"):
            failures["switch"].append(frame)

    scroll_worst = 1.0
    for frame, (width, data) in sorted(images.items()):
        is_wide, pos = trace.at(frame)
        if not is_wide:
            continue
        margin = (width - GBA_WIDTH) // 2
        for other in (frame + SCROLL_FRAMES, frame - SCROLL_FRAMES):
            if other not in images or not trace.at(other)[0] or trace.at(other)[1][0] != pos[0]:
                continue
            o_width, o_data = images[other]
            dx, rows = best_shift(data, o_data, width, margin)
            if abs(dx) < margin + 1 or len(rows) < HEIGHT // 2:
                continue  # the camera did not move sideways far enough
            # The margin the camera moved towards: at x - dx in the other frame.
            x0, x1 = (margin + GBA_WIDTH, width) if dx > 0 else (0, margin)
            if not (margin <= x0 - dx and x1 - dx <= margin + GBA_WIDTH):
                continue
            counted["scroll"] += 1
            equal = total = 0
            for y in rows:
                if y < POPUP_ROWS:
                    continue
                a = row(data, width, y, x0, x1)
                b = row(o_data, width, y, x0 - dx, x1 - dx)
                equal += sum(a[i:i + 3] == b[i:i + 3] for i in range(0, len(a), 3))
                total += len(a) // 3
            scroll_worst = min(scroll_worst, equal / total)
            if equal / total < SCROLL_MIN_EQUAL:
                failures["scroll"].append((frame, other, round(equal / total, 3)))

    ok = True
    for key in failures:
        bad = failures[key]
        ok &= not bad
        extra = f" (lowest equal fraction {scroll_worst:.3f})" if key == "scroll" and counted[key] else ""
        print(f"{key:10} {counted[key] - len(bad)}/{counted[key]} pass{extra}" + (f"; failing: {bad[:10]}" if bad else ""))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
