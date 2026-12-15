# Widescreen fixes (2026-12-15)

The owner's OLED run of NRO e06e298 (`logs/20261215-000407/`) showed three
faults. `tools/evidence/widescreen-fixes.sh build/wf BEFORE_BUILD` makes
every file here: each image is the build at a35e4cf (before) beside the fix
(after), from headless host runs. The script's checks fail on the old build
and pass on the new one:

```
before: FAIL levelup 24438: the left margin is the frame before's
before: FAIL levelup 24440: the left margin is the frame before's
before: PASS levelup --narrow: 240 wide
before: FAIL start en: same window before and after the cursor moves
before: FAIL start pt: same window before and after the cursor moves
before: PASS start: the same width in English and Portuguese
before: FAIL lz77: 21 header warning(s) on the menus replay
after: PASS levelup 24438: the left margin is the frame before's
after: PASS levelup 24440: the left margin is the frame before's
after: PASS levelup --narrow: 240 wide
after: PASS start en: same window before and after the cursor moves
after: PASS start pt: same window before and after the cursor moves
after: PASS start: the same width in English and Portuguese
after: PASS lz77: 0 header warning(s) on the menus replay
```

| File | Case |
|---|---|
| `levelup-24438.png`, `levelup-24440.png` | `tests/route/menus.replay`'s first level-up (MUDKIP to Lv. 6), the box's two pages. Before: the box's right border shows again at the frame's left edge (x 0-5). After: the left margin is the frame before the box's. |
| `levelup-narrow-after.png` | The same frame with `--narrow`: the GBA's 240 dots. |
| `banner-after.png` | The level-up banner (BG2), forced on in gdb for the same level-up: sliding in through the right margin, at rest against the GBA's right edge, under the box. No replay levels up a Pokemon that is not sent out. |
| `start-first-en.png`, `start-moved-en.png` | `tools/evidence/start_menu.replay`: START as it opens, at BAG, and after one DOWN. Before: 7 tiles wide without QUIT GAME, then 10 with it. After: 10 with QUIT GAME both times. |
| `start-first-pt.png`, `start-moved-pt.png` | The same with `language=pt-BR` (SAIR DO JOGO). |
| `lz77.txt` | The warning count on the whole menus replay. |

Also regenerated on purpose: `docs/evidence/g3/f28950-start-menu.png`, the G3
route's start menu at POKéMON (the owner's case), now with QUIT GAME.
