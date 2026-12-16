"""A replay that mashes the summary screen (tests/qol-w3a/summary.sh).

  summary-mash.py SEED BURSTS > mash.replay

From the menus replay's save (a Mudkip and a Wurmple) it opens the summary
screen from the start menu and, BURSTS times, taps random keys (A, UP, DOWN,
LEFT, RIGHT, L, R, X, Y, ZL, ZR) 0 to 40 frames apart while the summary
screen is up (every state of it: the scroll between pages, the Pokemon
change, the move selection), waits, shows what it has, closes the screen with
B and opens it again. A hang or a crash of the screen with SUMMARY IV/EV on
fails the run: the closing `press B until` times out. The same seed is the
same replay.
"""
import random
import sys

SCREEN_TASKS = ["Task_HandleInput", "Task_ChangeSummaryMon", "PssScrollRight", "PssScrollLeft",
                "Task_HandleInput_MoveSelect", "Task_HandleInput_MovePositionSwitch"]
KEYS = ["A", "UP", "DOWN", "LEFT", "RIGHT", "L", "R", "X", "Y", "ZL", "ZR"]
WEIGHTS = [4, 1, 2, 1, 2, 1, 1, 1, 1, 1, 1]
GAPS = [0, 0, 1, 2, 3, 5, 8, 12, 20, 40]


def main():
    seed, bursts = int(sys.argv[1]), int(sys.argv[2])
    rnd = random.Random(seed)
    up = " | ".join("task:pokemon_summary_screen.c:" + t for t in SCREEN_TASKS)
    out = [f"# summary-mash.py {seed} {bursts}", """
goto start

label settle
wait 30
wait-until !fade max 600
return
"""]
    for key in KEYS:  # a tap only while the summary screen runs, so A on the info page cannot leave it
        out += [f"label tap-{key}", f"goto tap-{key}-go if {up}", "return",
                f"label tap-{key}-go", f"press {key}", "return"]
    out.append("""
label start
press START until task:title_screen.c:Task_TitleScreenPhase3 max 2000
press START until task:main_menu.c:Task_HandleMainMenuInput max 600
press A until cb2=CB2_Overworld max 2000
wait-until field max 600
press START until task:Task_ShowStartMenu max 300
press UP until u8:start_menu.c:sStartMenuCursorPos=0 max 300
press DOWN until u8:start_menu.c:sStartMenuCursorPos=1 max 300
press A until cb2=CB2_UpdatePartyMenu max 600
call settle
press A until task:party_menu.c:Task_HandleSelectionMenuInput max 300
call settle
press A until task:pokemon_summary_screen.c:Task_HandleInput max 600
call settle
press RIGHT
wait 40""")
    for burst in range(bursts):
        for _ in range(rnd.randint(10, 90)):
            out.append("call tap-" + rnd.choices(KEYS, WEIGHTS)[0])
            gap = rnd.choice(GAPS)
            if gap:
                out.append(f"wait {gap}")
        out += ["wait 120", f"screenshot burst{burst}",
                "press B until cb2=CB2_UpdatePartyMenu max 3000", "call settle",
                "press A until task:party_menu.c:Task_HandleSelectionMenuInput max 300", "call settle",
                "press A until task:pokemon_summary_screen.c:Task_HandleInput max 600", "call settle",
                "press RIGHT", "wait 40"]
    print("\n".join(out))


main()
