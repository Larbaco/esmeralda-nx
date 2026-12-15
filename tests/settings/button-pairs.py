"""Replay the same menu actions with each possible pair of bindings swapped.

Usage: python3 -I tests/settings/button-pairs.py BUILD_DIR (needs ESMERALDA_ROM)
"""
from itertools import combinations
from pathlib import Path
import subprocess
import sys
import tempfile

BUTTONS = "a b select start right left up down r l x y zl zr".split()


def check_pair(game, directory, first, second):
    swapped = {first: second, second: first}

    def press(action):
        return "press " + swapped.get(action, action).upper()

    settings = directory / "settings.txt"
    settings.write_text(f"bind_{first}={second}\nbind_{second}={first}\n")
    script = directory / "buttons.replay"
    script.write_text("\n".join([
        press("start") + " until task:title_screen.c:Task_TitleScreenPhase3 max 2000",
        press("start") + " until task:main_menu.c:Task_HandleMainMenuInput max 600",
        press("down"), press("up"), press("down"),
        press("a") + " until task:option_menu.c:Task_OptionMenuProcessInput max 600",
        press("r"), press("right"), "expect setting:PORT_SETTING_SCREEN=PORT_SCREEN_GBA",
        press("left"), "expect setting:PORT_SETTING_SCREEN=PORT_SCREEN_WIDE", press("l"),
        press("b") + " until task:main_menu.c:Task_HandleMainMenuInput & !fade max 600",
        press("zr"), press("zl"), press("x"), press("y"), press("select"), "wait 4", "",
    ]))
    result = subprocess.run([game, "--headless", "--settings", settings, "--replay", script,
                             "--replay-out", directory], capture_output=True, text=True)
    if result.returncode or " PASS" not in result.stdout:
        raise SystemExit(f"{first}/{second} failed\n{result.stderr}\n{result.stdout}")
    for event in ("port options", "game options", "ZR speed 2x", "ZL speed 1x", "X map pressed", "Y bag pressed"):
        assert result.stderr.count("scene: " + event) == 1, (first, second, event, result.stderr)
    stored = settings.read_text().splitlines()
    for button, action in swapped.items():
        assert f"bind_{button}={action}" in stored, (first, second, stored)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        for count, (a, b) in enumerate(combinations(BUTTONS, 2), 1):
            check_pair(Path(sys.argv[1]) / "esmeralda", Path(tmp), a, b)
        print(f"{count} button pairs, all passed")
