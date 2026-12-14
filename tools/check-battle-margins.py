#!/usr/bin/env python3
"""Checks esmeralda-nx's widescreen battle frames (docs/WIDESCREEN.md, G7).

    tools/check-battle-margins.py --wide DIR --narrow DIR --trace FILE

The two directories hold the same frame numbers (fNNNNN.png) from two runs
of the same inputs: the default 284-wide run with --wide-debug and a
--narrow run (the GBA's 240-wide frames). The trace is a --trace of the wide
run: which callback ran and which frames were wide.

A battle frame is one whose callback is the battle's (BATTLE_CALLBACKS). A
frame shows the text box when its narrow picture has the box's dark outline:
row 112 and columns 0 and 239 of rows 112-159 all one colour, not black (a
fade keeps the outline one colour; at black the box is not seen).

Checks, each over every frame given:
  center      the wide frame's center 240 columns equal the narrow frame,
              except, in a battle frame, the text box's outer columns
              (rows 112-159, columns 0-15 and 224-239), whose border moved
              out to the frame's edges
  pillarbox   a narrow frame's 22-column bars are black
  wide        a battle frame that shows the text box is wide: the battle is
              never pillarboxed (the Pokedex page after a catch runs in the
              battle's callback and is narrow; it has no text box)
  undrawn     a wide frame's margins have no magenta: a cell of a wide map
              the game never drew (--wide-debug draws those magenta)
  border      in a wide battle frame that shows the text box, the box's
              outermost tile on each side is the GBA's, moved whole to the
              frame's edge: wide columns 0-7 equal narrow columns 0-7 and
              wide columns 276-283 equal narrow columns 232-239, rows
              112-159, so the box is neither cut mid-tile nor misplaced, and
              the GBA's edge columns no longer show it (no second border)
  switch      where the width changes, the last frame of the old width or
              the first of the new one is black, or the wide one's margins
              are: the change is not seen
Exit status 0 when every check passes.
"""
import argparse
import bisect
import os
import sys

from PIL import Image

GBA_WIDTH = 240
HEIGHT = 160
MAGENTA = (248, 0, 248)  # PPU_WIDE_DEBUG_COLOUR 0x7C1F as 8-bit RGB
BOX_TOP = 112  # the text box: rows 14-19 of BG0's map
BOX_EDGE = 16  # its border: two tiles on each side
TILE = 8
BATTLE_CALLBACKS = {
    "CB2_InitBattle", "CB2_HandleStartBattle", "BattleMainCB2", "CB2_SetUpReshowBattleScreenAfterMenu",
    "CB2_SetUpReshowBattleScreenAfterMenu2", "ReshowBattleScreenAfterMenu", "CB2_ReshowBattleScreenAfterMenu",
}


def load(path):
    image = Image.open(path).convert("RGB")
    return image.width, image.tobytes()


def dot(data, width, x, y):
    i = (y * width + x) * 3
    return data[i:i + 3]


def block(data, width, x0, x1, y0, y1):
    return b"".join(data[(y * width + x0) * 3:(y * width + x1) * 3] for y in range(y0, y1))


def gba_part(center, in_battle):
    """A 240-wide frame's dots that are the GBA's: all of them, or in a
    battle all but the text box's outer columns."""
    if not in_battle:
        return center
    keep = [(0, GBA_WIDTH, 0, BOX_TOP), (BOX_EDGE, GBA_WIDTH - BOX_EDGE, BOX_TOP, HEIGHT)]
    return b"".join(block(center, GBA_WIDTH, *r) for r in keep)


def shows_box(narrow):
    outline = dot(narrow, GBA_WIDTH, 0, BOX_TOP)
    return outline != b"\0\0\0" and all(dot(narrow, GBA_WIDTH, x, BOX_TOP) == outline for x in range(GBA_WIDTH)) and \
        all(dot(narrow, GBA_WIDTH, x, y) == outline for y in range(BOX_TOP, HEIGHT) for x in (0, GBA_WIDTH - 1))


class Trace:
    """The callback and wide flag of every frame, from --trace's change lines."""

    def __init__(self, path):
        self.frames, self.callback, self.wide = [], [], []
        with open(path) as f:
            for line in f:
                if line.startswith("#"):
                    continue
                parts = line.split()
                self.frames.append(int(parts[0]))
                self.callback.append(parts[1])
                self.wide.append(parts[-1] == "1")

    def at(self, frame):
        i = bisect.bisect_right(self.frames, frame) - 1
        return (self.callback[i], self.wide[i]) if i >= 0 else ("", False)

    def switches(self):
        return [f for i, f in enumerate(self.frames) if i > 0 and self.wide[i] != self.wide[i - 1]]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--wide", required=True)
    parser.add_argument("--narrow", required=True)
    parser.add_argument("--trace", required=True)
    args = parser.parse_args()

    trace = Trace(args.trace)
    names = sorted(n for n in os.listdir(args.narrow) if n.endswith(".png"))
    frames = {int(n[1:-4]): n for n in names}
    failures = {k: [] for k in ("center", "pillarbox", "wide", "undrawn", "border", "switch")}
    counted = {k: 0 for k in failures}
    black, black_margins = {}, {}
    battle_frames = box_frames = 0

    for frame, name in sorted(frames.items()):
        width, wide = load(os.path.join(args.wide, name))
        _, narrow = load(os.path.join(args.narrow, name))
        margin = (width - GBA_WIDTH) // 2
        black[frame] = not wide.strip(b"\0")
        callback, is_wide = trace.at(frame)
        battle = callback in BATTLE_CALLBACKS
        box = battle and shows_box(narrow)
        battle_frames += battle
        box_frames += box

        counted["center"] += 1
        if gba_part(block(wide, width, margin, margin + GBA_WIDTH, 0, HEIGHT), battle) != gba_part(narrow, battle):
            failures["center"].append(frame)

        if box:
            counted["wide"] += 1
            if not is_wide:
                failures["wide"].append(frame)
        sides = block(wide, width, 0, margin, 0, HEIGHT) + block(wide, width, margin + GBA_WIDTH, width, 0, HEIGHT)
        black_margins[frame] = not sides.strip(b"\0")
        if not is_wide:
            counted["pillarbox"] += 1
            if sides.strip(b"\0"):
                failures["pillarbox"].append(frame)
            continue
        counted["undrawn"] += 1
        if any(sides[i:i + 3] == bytes(MAGENTA) for i in range(0, len(sides), 3)):
            failures["undrawn"].append(frame)
        if box:
            counted["border"] += 1
            left = block(narrow, GBA_WIDTH, 0, TILE, BOX_TOP, HEIGHT)
            right = block(narrow, GBA_WIDTH, GBA_WIDTH - TILE, GBA_WIDTH, BOX_TOP, HEIGHT)
            if block(wide, width, 0, TILE, BOX_TOP, HEIGHT) != left or \
                    block(wide, width, width - TILE, width, BOX_TOP, HEIGHT) != right or \
                    block(wide, width, margin, margin + TILE, BOX_TOP, HEIGHT) == left or \
                    block(wide, width, width - margin - TILE, width - margin, BOX_TOP, HEIGHT) == right:
                failures["border"].append(frame)

    for frame in trace.switches():
        if frame - 1 not in frames or frame not in frames:
            continue
        counted["switch"] += 1
        if not (black[frame - 1] or black[frame] or black_margins[frame - 1] and black_margins[frame]):
            failures["switch"].append(frame)

    print(f"{len(frames)} frames, {battle_frames} in a battle, {box_frames} of them with the text box")
    ok = True
    for key in failures:
        bad = failures[key]
        ok &= not bad
        print(f"{key:10} {counted[key] - len(bad)}/{counted[key]} pass" + (f"; failing: {bad[:10]}" if bad else ""))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
