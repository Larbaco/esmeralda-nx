#!/usr/bin/env python3
"""The G3 evidence route: a new game to Littleroot, the house, Route 101's
wild battle, Oldale and the start menu, as esmeralda --press arguments.

Frames are native frame numbers (the run is deterministic, and widescreen
changes no game state, so the same presses play the same game at either
width). The frames were found with --trace (each press lands when the trace
shows the field unlocked or the expected screen).

    python3 tools/evidence/g3_route.py          the --press arguments, one per line
    python3 tools/evidence/g3_route.py --end    the last frame
    python3 tools/evidence/g3_route.py --walks  "first last" frames of each walk
    python3 tools/evidence/g3_route.py --checkpoints  "frame name" of each evidence shot
"""
import sys

HOLD = 6  # frames a tap is held (main.c's default)
STEP = 16  # frames one walking step takes

presses = []


def tap(frame, keys="A", hold=HOLD):
    presses.append((frame, keys, hold))


def mash(first, last, keys="A", every=30):
    for frame in range(first, last + 1, every):
        tap(frame, keys)


def steps(frame, direction, count):
    """Exactly `count` steps when already facing `direction`: the key is let
    go halfway through the last step, before the next one would start."""
    presses.append((frame, direction, count * STEP - STEP // 2))
    return frame + count * STEP


def walk(frame, direction, steps, extra=0):
    """Holds a direction for `steps` steps (plus `extra` frames, e.g. to turn
    first). Returns the frame after it."""
    hold = steps * STEP + extra
    presses.append((frame, direction, hold))
    return frame + hold


# The intro: START past the intro and the title, NEW GAME, Birch's speech,
# the gender (boy) and the name (AAAAAAA), the truck (tools/evidence/p1.sh).
tap(600, "START")
tap(1150, "START")
tap(1300)
mash(2140, 5950)
walk(6900, "RIGHT", 2, 8)
walk(7050, "RIGHT", 1, 14)
# Littleroot: Mom, the movers, into the house.
mash(7400, 9170)
# The house: up the stairs to the bedroom.
walk(9200, "UP", 6)
# The bedroom: to the wall clock, set it.
walk(9360, "LEFT", 2, 8)
tap(9405, "UP")
mash(9425, 9630)
tap(9800)  # confirm the time
tap(9860, "UP")  # YES (the prompt starts on NO)
tap(9890)
# Mom comes up; then downstairs, where the TV shows Dad's gym.
mash(9950, 10760)
walk(10790, "RIGHT", 2)
walk(10825, "UP", 2, 8)
# Downstairs: the TV shows the Petalburg Gym, then Mom's lines.
mash(10900, 12340)
# Out of the house into Littleroot.
walk(12360, "RIGHT", 4, 8)
walk(12440, "DOWN", 4, 8)
# Littleroot: down, right, up to the rival's house.
walk(12600, "DOWN", 2, 8)
walk(12650, "RIGHT", 9, 8)
walk(12810, "UP", 4, 8)
walk(12870, "RIGHT", 2, 8)
walk(12915, "UP", 2, 8)
# The rival's house: her mother's lines, then upstairs.
mash(13030, 13930)
walk(13950, "UP", 7, 8)
# Her bedroom: the Poke Ball on the floor brings her in.
walk(14140, "RIGHT", 4, 8)
walk(14220, "DOWN", 1, 8)
mash(14260, 15970)
# Back down and out.
walk(15990, "UP", 1, 8)
walk(16030, "LEFT", 4, 8)
walk(16110, "UP", 2, 8)
walk(16230, "DOWN", 7, 8)
# Littleroot: left, then up to the north exit, where the twin sends us on.
walk(16420, "LEFT", 3, 8)
walk(16490, "UP", 9, 8)
mash(16640, 17180)
# Route 101: Birch is chased by a Zigzagoon.
walk(17200, "UP", 3, 8)
mash(17300, 17840)
steps(17860, "LEFT", 4)
tap(17940, "UP")
# Birch's bag: the middle starter, then the first battle (A through it).
mash(17960, 22670)
# Birch's lab: no nickname, then his lines.
tap(22700, "B")
mash(22730, 23660)
# Out of the lab and north through Littleroot (Mom brings the Running Shoes).
walk(23680, "DOWN", 8, 8)
walk(23950, "RIGHT", 3, 8)
walk(24020, "UP", 8, 8)
# Route 101's tall grass until a wild Pokemon appears.
walk(24170, "UP", 16, 8)
walk(24440, "LEFT", 3, 8)
walk(24510, "UP", 2, 8)
walk(24560, "RIGHT", 5, 8)
walk(24660, "LEFT", 4, 8)
walk(24820, "RIGHT", 4, 8)  # a wild Pokemon at (11, 12)
# The battle: FIGHT, the first move, until it faints.
mash(25010, 27800)
# North to Oldale by the east side (the west has ledges facing south).
steps(27860, "RIGHT", 6)
walk(27970, "UP", 8, 8)
walk(28120, "LEFT", 6, 8)
walk(28240, "UP", 6, 8)
# Oldale: up, left, up, right, down; then the start menu, open and closed.
steps(28360, "UP", 5)
walk(28460, "LEFT", 5, 8)
walk(28560, "UP", 2, 8)
walk(28620, "RIGHT", 10, 8)
walk(28800, "DOWN", 2, 8)
tap(28880, "START")
tap(29000, "B")
walk(29060, "LEFT", 3, 8)
# West along row 11 to Oldale's edge, where the left margin shows Route 102
# beyond the 7 columns of it the map keeps, into Route 102 and back.
walk(29130, "UP", 2, 8)
walk(29200, "LEFT", 16, 8)
walk(29480, "RIGHT", 6, 8)

END = 29600


DIRECTIONS = ("UP", "DOWN", "LEFT", "RIGHT")

# docs/evidence/g3/: frame -> name.
CHECKPOINTS = {
    7850: "littleroot-arrival",
    9190: "house-1f",
    9700: "wall-clock-pillarbox",
    12560: "littleroot-out-of-the-house",
    12620: "littleroot-walking-down",
    12672: "littleroot-npc-in-right-margin",
    12700: "littleroot-walking-right",
    12840: "littleroot-walking-up",
    13100: "rivals-house",
    16450: "littleroot-walking-left",
    17230: "route101-from-littleroot",
    17324: "route101-birch-runs-in-through-left-margin",
    17700: "route101-birch-chased",
    18100: "starter-choice-pillarbox",
    19000: "first-battle-pillarbox",
    20600: "route101-after-first-battle",
    21400: "birchs-lab",
    24380: "route101-npc-in-left-margin",
    24930: "wild-battle-transition",
    25100: "wild-battle-start-pillarbox",
    25600: "wild-battle-pillarbox",
    27830: "route101-after-wild-battle",
    28340: "oldale-arrival",
    28700: "oldale-walking-right",
    28950: "start-menu",
    29400: "oldale-west-edge",
}


def walk_windows():
    """(first, last) frames of each walk, the last step's scroll included."""
    return [(frame, frame + hold + STEP) for frame, keys, hold in sorted(presses) if keys in DIRECTIONS]


def main():
    args = sys.argv[1:]
    if args == ["--end"]:
        print(END)
        return
    if args == ["--walks"]:
        for first, last in walk_windows():
            print(first, last)
        return
    if args == ["--checkpoints"]:
        for frame, name in sorted(CHECKPOINTS.items()):
            print(frame, name)
        return
    for frame, keys, hold in sorted(presses):
        print("--press")
        print(f"{keys}@{frame}:{hold}")


if __name__ == "__main__":
    main()
