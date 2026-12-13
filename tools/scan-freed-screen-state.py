#!/usr/bin/env python3
"""Finds pret's screens whose per-frame callbacks read state the screen frees.

A screen keeps its state behind a static pointer (sFoo) and frees it with
FREE_AND_SET_NULL when it leaves. Its V-Blank callback, its sprite callbacks
and the rest of its CB2 after RunTasks run once more after a task frees the
state in that frame or while the callback stays installed. The GBA reads its
BIOS through the NULL pointer there (on a faded screen); natively the read
crashes (patches 0008, 0030, 0034, 0061, 0063).

A site is a FREE_AND_SET_NULL(p) where p is read, directly or one call away,
by a function the same file installs as a V-Blank callback
(SetVBlankCallback), a sprite callback (.callback = / ->callback =), or a
CB2 that runs RunTasks before reading it. It is guarded when a CB2 that reads
p tests `p == NULL` after RunTasks, or when the freeing function stops every
kind of reader: SetVBlankCallback for a V-Blank callback, DestroySprite,
ResetSpriteData or FieldEffectStop for a sprite callback.

  tools/scan-freed-screen-state.py [PRET_SRC_DIR]   (default build/dev/pret/src)

Prints one line per site: file:line freeing-function p guarded|REVIEWED|UNGUARDED
readers. REVIEWED sites are listed in REVIEWED below with the reason they
are left. Exits 1 when a site is unguarded.
"""
import importlib.util
import os
import re
import sys

_spec = importlib.util.spec_from_file_location(
    "loops", os.path.join(os.path.dirname(os.path.abspath(__file__)), "scan-vblank-loops.py"))
loops = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(loops)

# file:freeing function -> why the site is left unpatched. The heuristic
# over-reports (a sprite destroyed by an earlier step still counts), so a
# site is reviewed by hand once and listed here.
REVIEWED = {
    # Reached only after the first gym (the goal's scope), left as they are.
    "battle_dome.c:Task_HandleInfoCardInput": "Battle Frontier",
    "battle_factory_screen.c:Select_Task_Exit": "Battle Frontier",
    "battle_factory_screen.c:Swap_Task_Exit": "Battle Frontier",
    "battle_main.c:CB2_PreInitMultiBattle": "link and partner multi battles (Mossdeep's Space Center)",
    "battle_main.c:CB2_PreInitIngamePlayerPartnerBattle": "partner multi battles (Mossdeep's Space Center)",
    "berry_blender.c:CB2_CheckPlayAgainLink": "Lilycove; also reads the freed data in its own CB2 (0034)",
    "berry_blender.c:CB2_CheckPlayAgainLocal": "Lilycove; also reads the freed data in its own CB2 (0034)",
    "cable_car.c:CB2_EndCableCar": "Mt. Chimney; 0034 clears its V-Blank callback",
    "contest_util.c:FreeContestResults": "contests (Verdanturf, Lilycove)",
    "frontier_pass.c:FreeFrontierPassData": "Battle Frontier",
    "frontier_pass.c:FreeFrontierPassGfx": "Battle Frontier",
    "hall_of_fame.c:Task_Hof_TrySaveData": "the Elite Four",
    "hall_of_fame.c:Task_Hof_HandleExit": "the Elite Four",
    "hall_of_fame.c:Task_HofPC_HandleExit": "the Hall of Fame PC, after the Elite Four",
    "mail.c:CB2_ExitMailReadFreeVars": "mail (no mail before the first gym); the readers are its own CB2s",
    "slot_machine.c:SlotTask_FreeDataStructures": "Mauville's Game Corner; 0034 clears its V-Blank callback",
    "union_room_chat.c:FreeDisplay": "the Union Room (link)",
    "use_pokeblock.c:FeedPokeblockToMon": "the Pokeblock case (Lilycove)",
}

POINTER = re.compile(
    r"^(?:EWRAM_DATA\s+)?(?:static\s+)?(?:EWRAM_DATA\s+)?(?:const\s+)?(?:struct\s+)?\w+\s*\*\s*(\w+)\s*(?:=[^;]*)?;", re.M)


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else "build/dev/pret/src"
    unguarded = 0
    for name in sorted(os.listdir(src)):
        if not name.endswith(".c"):
            continue
        path = os.path.join(src, name)
        text = "\n".join(loops.native_only(loops.strip_comments(open(path, encoding="latin-1").read()).split("\n")))
        defs = loops.functions(path)
        bodies = {fn: body for fn, _, body in defs}
        lines = {fn: line for fn, line, _ in defs}
        freed = {m.group(1) for m in re.finditer(r"FREE_AND_SET_NULL\((\w+)\)", text)}
        ptrs = freed & set(POINTER.findall(text))
        if not ptrs:
            continue

        def reads(fn, depth=1):
            body = bodies.get(fn, "")
            found = {p for p in ptrs if re.search(r"\b%s\b" % p, body)}
            if depth:
                for c in loops.calls(body):
                    if c in bodies and c != fn:
                        found |= reads(c, depth - 1)
            return found

        readers = {}  # pointer -> [(kind, fn)]
        for v in set(re.findall(r"SetVBlankCallback\((\w+)\)", text)) - {"NULL"}:
            for p in reads(v):
                readers.setdefault(p, []).append(("vblank", v))
        for cb in set(re.findall(r"(?:\.|->)callback\s*=\s*(\w+)", text)):
            for p in reads(cb):
                readers.setdefault(p, []).append(("sprite", cb))
        cb2_guards = set()
        for fn, body in bodies.items():
            k = body.find("RunTasks()")
            if k < 0:
                continue
            after = body[k:]
            for p in ptrs:
                if re.search(r"\b%s\s*==\s*NULL" % p, after):
                    cb2_guards.add(p)
                elif re.search(r"\b%s\b" % p, after) or any(
                        p in reads(c, 0) for c in loops.calls(after) if c in bodies):
                    readers.setdefault(p, []).append(("cb2", fn))

        for fn, body in bodies.items():
            for m in re.finditer(r"FREE_AND_SET_NULL\((\w+)\)", body):
                p = m.group(1)
                if p not in readers:
                    continue
                # Each kind of reader is stopped its own way.
                stops = {
                    "vblank": re.search(r"\bSetVBlankCallback\(", body),
                    "sprite": re.search(r"\b(ResetSpriteData|DestroySprite\w*|FieldEffectStop)\(", body),
                    "cb2": False,
                }
                open_kinds = {k for k, _ in readers[p]} if p not in cb2_guards else set()
                guarded = not {k for k in open_kinds if not stops[k]}
                key = f"{name}:{fn}"
                status = "guarded" if guarded else "REVIEWED" if key in REVIEWED else "UNGUARDED"
                unguarded += status == "UNGUARDED"
                who = ",".join(sorted({f"{k}:{r}" for k, r in readers[p]}))
                note = f"  ({REVIEWED[key]})" if status == "REVIEWED" else ""
                print(f"{name}:{lines[fn] + body[:m.start()].count(chr(10))} {fn} {p} {status} {who}{note}")
    return 1 if unguarded else 0


if __name__ == "__main__":
    sys.exit(main())
