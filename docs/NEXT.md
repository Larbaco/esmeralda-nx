# Next work: the queue, then the goals in detail

The owner set these goals on 2026-12-13 and 2026-12-14. On 2026-12-14 they
asked for the queue to be ordered as judged best; that queue follows. The
goals' details and the owner's decisions are further down. The settings
base, Switch profiles and controls are built.

## The queue (2026-12-14)

The owner's main goal is a public release (`docs/DISTRIBUTION.md`), so the
distribution phases are the critical path. Features run beside them on a
second track, and translation text on a third, because it touches only
catalog files. At most two code agents run at once, plus the translation
agent. Each code track merges on its own, with the usual gates. Ryujinx is
used by one agent at a time.

| Track | Order |
|---|---|
| **A. Distribution** (critical path) | D0+D1 (binary assets) and D2 (530 songs) were completed on 2026-12-14. D3 (English text and Latin fonts) was completed on 2026-12-15. It removed 1,013,189 ROM-matching bytes, including all 824,417 bytes of text, and the NRO lost 856,064 bytes. D4 (data tables) was completed on 2026-12-15 under the owner's option C, hybrid: the 112,992 bytes the NRO still held equal to the ROM now load from it (4,067 ranges, 171,145 bytes), and the decompiled structs with native pointers stay code. 192 bytes remain, all budgeted GCC literal pools and newlib's month table (`docs/DISTRIBUTION.md`, D4). D5 was completed on 2026-12-15: the history was audited and rewritten (the Gmail address, the Switch user ID, the LAN address and the machine paths are gone; SHAs from before then map through `docs/evidence/d5/commit-map.txt`), the old Actions runs and artifacts were deleted, the repository is public, and `v0.1.0-preview.1` is released: https://github.com/Larbaco/esmeralda-nx/releases/tag/v0.1.0-preview.1 (`docs/DISTRIBUTION.md`, D5). **Next:** releases from `main` as features land (`docs/RELEASES.md`); keep the leak check at 0 unbudgeted bytes at each pret bump. |
| **B. Features** | 1. Widescreen battles (done 2026-12-14; the level-up box and banner tested and fixed on 2026-12-15; double, Safari, Battle Frontier, partner multi battles, contests and every move background tested and fixed on 2026-12-15, "Wide battles 2" below; untested: link battles, which need a link). 2. Controls (done 2026-12-14, see below). 3. QoL W1 (done 2026-12-15, below): the UI part (the QOL page, L/R bag pockets, the move effectiveness icon) and the field, text and battle part (eight more toggles; the page scrolls). 4. Music at normal speed whatever the game speed (done 2026-12-15, "Music at every speed" below). 5. QoL W2 (done 2026-12-15, below): reusable TMs, trade evolutions without trading, forget HMs. 6. QoL W3 (items 1 to 16 done 2026-12-15, below); INSTANT TEXT no longer waits for fanfares (fixed 2026-12-15, "INSTANT TEXT and the fanfares" below). 7. A web companion app on the LAN, in the style of the 3DS's second screen (owner, 2026-12-15): v1 built 2026-12-16 and shipped to `p1-build` and `main` on 2026-12-18, v1.1 on 2026-12-19 ("The companion app" below); the OLED test is the owner's. **The queue from 2026-12-19, in this order: (1) the companion layout (shipped 2026-12-19), (2) companion v2.0, the Hoenn map and phone control of the battle menus (shipped 2026-12-20, `docs/COMPANION.md` 11.15; the owner's OLED test is next, 9.1), (3) the map zoom-out.** After (3): v2.1 (the party menu from the phone, an A button for known prompts, route names on the map) and the local area map, as v2.2. |
| **C. Translation** | Waves 1 to 3 of `docs/TRANSLATION.md` are done (2026-12-14, branch `w11-ptbr-waves`): 43,300 words, 25% of the text, and patches 0111 to 0118 for natural Portuguese behind `PortLanguageIsPtBr()`. Patches 0150–0153 add the runtime LANGUAGE setting and the catalog overlay. Wave 4 started on 2026-12-15 and was completed on 2026-12-16: the story from Dewford to the Hall of Fame, contests, Secret Bases, the S.S. Tidal, Trainer Hill, Match Call, the Union Room, the TV shows, the apprentices, every Battle Frontier facility, decorations, the credits and the Easy Chat words (170,504 of 170,504 source words, 100% coverage; 14,709 catalog records, 2,362 strings kept on purpose; patches 0164 and 0165; see "PT-BR wave 4 complete" below). The Easy Chat picker orders and groups its words by the Portuguese text (2026-12-16, patch 0262, gate `easychat-sort`; see "The Easy Chat picker's order" in `docs/TRANSLATION.md`). Native-speaker review and artwork with English words remain open. D3 verified all 5,750 catalog pairs against both host builds. |
| **Owner** | Test on the OLED: profiles, the forwarder, and the `boot.log` `profile:` lines read over FTP. D4 decided 2026-12-15 (option C). D5 keeps the box-art icon. Left from D5: turn on "Keep my email address private" and "Block command line pushes that expose my email" (GitHub → Settings → Emails; the `gh` token lacks the `user` scope), and optionally ask GitHub Support to purge the pre-rewrite commits, which GitHub still serves by SHA. |

Why this order:
- **The release is out** (D5, 2026-12-15, `v0.1.0-preview.1`). Features
  and QoL waves now ship as further tags from `main`. D4 left no
  unbudgeted byte equal to the ROM in the NRO; the leak check's limits
  and the D4 budget are in `docs/DISTRIBUTION.md`.
  Controls come before QoL because QoL W1 adds options to the same OPTION page and the bag shortcut
  shares the bag code.
- **Music after controls:** done 2026-12-15; fast-forward keeps its sound
  at normal tempo ("Music at every speed").

## Goals

1. **Button mapping**

   | Button | Action |
   |---|---|
   | ZL | speed down |
   | ZR | speed up (replaces today's hold-ZR fast-forward at 3×) |
   | X | map |
   | Y | bag |

2. **Port settings inside the game's own OPTION menu**, not in a separate
   overlay. The first new options:
   - **Speed step:** how much each ZL/ZR press changes the speed.
   - **Button remapping.**
   - **QoL features:** the owner will choose which ones later.

## Constraints already settled

- Saves stay in the GBA layout (CLAUDE.md rule 5). The port's settings go in
  their own file on the SD, never in `emerald.sav`, so a save still moves to
  mGBA and back (G4).
- pret stays pinned. The OPTION menu changes are patches (`docs/PATCHES.md`).
- The gates still hold: same pixels and logs on the route, the menus replay
  and the saves checks while the new options are at their defaults.

## Decisions (owner, 2026-12-13)

- **Speed:**
  - Every launch starts at 1×; the speed is not kept between sessions.
  - The current speed shows in a small overlay in the top-left corner.
  - Speeds below 1× are deferred. A future option would have to enable them.
- **Map (X):** opens only once the player has the map; before that X does
  nothing.
- **Bag (Y):** opens from anywhere. What "anywhere" means in battles,
  cutscenes and other menus remains open. The initial scope is the
  ordinary overworld with control, as detailed below.
- **Remapping:** every button can be remapped, including the port's
  ZL/ZR/X/Y, and an option resets all of them to the defaults.
- **Speed range:** steps from 1× to 8× (step size is the "speed step"
  option, 1× by default). Speeds below 1× are left out for now.
- **Sound at every speed** (2026-12-15, replaces "off above 2×"): the
  music and the sounds keep their normal tempo and pitch at every speed
  ("Music at every speed").
- **QoL in waves** (all toggles, off = the original game):
  - **W1:** instant text (a 4th speed kept in the port's settings file, not
    the save), HP/EXP bar speed, hold A/B to advance text, run indoors,
    B toggles running, the repel "use another?" prompt, B drops a held
    Pokémon in the PC, the modern Exp. Share, and L/R turn the bag's pocket
    (Items → Poké Balls → TMs & HMs → Berries → Key Items, as LEFT/RIGHT do
    today). L/R pockets were added on 2026-12-14 and placed in W1: they are
    small, touch no save data, and use the same bag code as the Y shortcut.
    With BUTTON MODE L=A, L is A as everywhere else, so only R turns the
    pocket. The pocket keys follow the remapping.
    **Move effectiveness icon** (owner, 2026-12-14, placed in W1). A small
    icon beside each move name in the battle's move menu:
    - a green ▲ for super effective (2× and 4×);
    - a red ▼ for not very effective;
    - a grey dash or dot for neutral;
    - an ✕ for no effect;
    - for status moves, a spiky "attention" burst, a many-pointed star like a
      comic exclamation cloud (owner, 2026-12-14).

    The details:
    - **What it reads:** the target's types only, from the game's own type
      chart. Abilities such as Levitate are not revealed. In double battles,
      it measures against the target the cursor would hit.
    - **Default:** off, so the original game is unchanged until the owner
      turns it on.
    - **Order:** it comes after the widescreen battles merge, because that
      work changes the move menu's layout. The glyphs are drawn in the
      game's style.
  - **W2:** reusable TMs, trade evolutions without trading, forget HMs
    (done 2026-12-15, below)
    anywhere.
  - **W3** (approved 2026-12-14): the 16 features below, from the research.
    Not in W3: the items listed as rejected, and item 14's second
    registered item. Ranked, with how many Emerald QoL hacks have each. The pret
    wiki pages named are under https://github.com/pret/pokeemerald/wiki/.
    1. HMs usable from the bag with the badge, no Pokémon needs to know
       them (many; wiki `Use-HMs-Without-Any-Pokemon-in-your-Party-Knowing-Them`).
    2. Fishing always hooks, no timing game (many; `Fish-Will-Now-Always-Get-on-Hook`).
    3. Summary screen: stats colored by nature, IVs/EVs, Hidden Power type
       (many; `Colored-stats-by-nature-in-summary-screen`, `Show-IVs-EVs-in-Summary-Screen`).
    4. Swap Mach/Acro Bike anywhere (many).
    5. Use Potions, candies, PP Up repeatedly from the party menu (a few;
       `Repeated-Field-Medicine-Use`).
    6. Fast Pokémon Center heal (a few; `Speedy-Nurse-Joy`).
    7. B in a wild battle moves the cursor to Run (a few;
       `Push-B-in-wild-battle-moves-to-Run`).
    8. R throws the last-used Poké Ball (a few; pokeemerald-expansion).
    9. Party/PC shortcuts: Select swaps party slots, nickname from the party
       menu, "Move Pokémon" first in the PC (a few).
    10. Skip the copyright/intro, the second save confirmation, warp fades
        (a few; settings in our file, not a save flag).
    11. Overworld poison stops at 1 HP (a few).
    12. Berries and the blender: fewer messages, throw all berries at once (a few).
    13. Match Call only when a trainer wants a rematch (a few;
        `Get-Match-Calls-Only-If-Caller-Wants-a-Rematch`).
    14. A full bag sends items to the PC (a few). A second registered item
        would need a new save field: rejected (rule 5).
    15. Move Relearner from the party menu, still paying a Heart Scale (a few).
    16. Event tickets without Mystery Gift: sets vanilla flags and items, the
        save stays valid but holds event content (a few).
    Rejected: DexNav (new save data), a bigger bag (changes the save layout),
    EV/IV editors and mints, pocket heal/mart, level caps, type hints
    (difficulty or legality).

## The settings base (built 2026-12-14)

**Where:** OPTION now shows a small L/R arrow on the first page. R turns
to the next page (the game's, PORT OPTION, QOL, and round again) and L to
the one before. With BUTTON MODE L=A, L still acts as A and R turns the
pages. B or A on CANCEL leaves any page. Each
keeps its own cursor. Only the two OPTION headers changed in the menus
replay. Both expected images were regenerated deliberately on 2026-12-14.

| Page 2 row | Values | Takes effect |
|---|---|---|
| SCREEN | WIDE (default), GBA | at once: the next frame is 284 or 240 wide (`--narrow` is GBA for one run) |
| FILTER | SHARP (default), NEAREST | at once; Switch only, drawn faded and skipped by the cursor elsewhere (`--filter` for one run) |
| LANGUAGE | ENGLISH (default), PORTUGUÊS | immediately on redraw, saved as `language=en` or `language=pt-BR` |
| SPEED STEP | 1× (default) to 8× | LEFT/RIGHT change the increment for the next ZL or ZR press |
| REMAP BUTTONS | A opens the swap screen | choose two physical buttons with LEFT/RIGHT, move between rows with UP/DOWN, then A on SWAP exchanges the two displayed actions. B goes back |
| RESET BUTTONS | A restores all 14 assignments | keeps SPEED STEP, SCREEN, FILTER and LANGUAGE |
| COMPANION | OFF (default), ON | starts or stops the LAN companion app at once; saved as `companion=on` |
| ADDRESS | shown only | `192.168.1.5:8765`, STARTING or NO NETWORK; the cursor skips it |

Original settings screenshots: `docs/evidence/settings/`: both pages in the NRO under
Ryujinx (`nx-option-game.png`, `nx-option-port.png`,
`nx-option-port-changed.png`), the port page on Linux with FILTER faded
(`host-option-port-changed.png`), the field after each change, and a
restart that loaded SCREEN = GBA and NEAREST from the SD
(`nx-restart-screen.png`, 240 x 160 at 4.5x); `runs.txt` has the runs.

**The file:** `settings.txt`, in `sdmc:/switch/esmeralda-nx/` on the Switch
and beside the executable elsewhere, or `--settings PATH`. Text, one setting
a line, the value by name:

```
# esmeralda-nx settings: the OPTION menu, pages 2 and 3 (L or R). The save is not here.
screen=gba
filter=sharp
language=pt-BR
speed_step=1
bind_x=y
bind_y=x
```

In this example X and Y are swapped. Each `bind_<button>` names the
action by its default button. The names are `a b select start right left
up down r l x y zl zr`. The left stick shares the D-pad's assignments.
Missing bindings use their original actions. If a hand edit gives two
buttons the same action, all bindings fall back to defaults to keep
navigation and reset reachable.

A missing file, a missing key, a value it does not know (`screen=banana`),
binary bytes or a file over 16 KiB give the default. A write keeps every
line that is not one of its settings, comments and keys from a newer build
included, and is the save's write (`host_file_replace`: a temporary, then
remove, then rename; a crash leaves a whole file). The file is written when
a setting changes, never in the save. A replay starts from the defaults in
its output folder, and a `--headless` run keeps the defaults and writes
nothing, unless `--settings` names a file: test runs never read a player's
file.

### Implementation

- `include/platform/port_settings.h` (patch 0100): the settings and their
  values as numbers, value 0 the default and the original game; the calls
  the game makes (`PlatformSettingGet`, `PlatformSettingSet`, ...).
- `platform/settings.c`: one table row per setting (its key, its values'
  names, whether the host uses it, what changes at once when it is set),
  the file, and the command-line values that last one run.
- `src/option_menu.c` (patch 0101): one row per setting on the port page,
  with the setting's name and its values' text in the game's charmap.
- Replays read them: `setting:PORT_SETTING_SCREEN=PORT_SCREEN_GBA`, and
  `wide` (frames 284 wide).
- `tests/settings/run.sh` (a gate of `tools/perf-gates.sh`): the page, the
  file, a restart, a missing or corrupt file and an interrupted write.

Port settings have a number in the patched header, a row in
`platform/settings.c` and, for visible settings, a row in the OPTION
patch. Zero is the default. SPEED STEP stores an index (0–7) internally,
and the visible value (1–8) in the file. The port page has nine rows
(2026-12-16: COMPANION and its ADDRESS line after RESET BUTTONS, patch 0271)
and scrolls like the QOL page; the QoL toggles have their own page, QOL
(patches 0190, 0193).

### Adding a setting

A QoL toggle (or any port setting) is one number and a row in each of
three tables, and the place it acts:

1. `include/platform/port_settings.h`: a `PORT_SETTING_*` before
   `PORT_BIND_A`: the 14 bindings stay last, because `PORT_BUTTON_COUNT`
   is counted from them. Value 0 is the default and the original game; a
   toggle uses `PORT_QOL_OFF` and `PORT_QOL_ON`, other values get their
   own enum (`PORT_BAR_SPEED_*`).
2. `platform/settings.c`: its row in `kSettings`, the key and its values'
   names in `settings.txt`, value 0 first. A toggle is
   `QOL(ID, "name")`: key `qol_name`, values `off` and `on` (`kQolNames`).
3. `src/option_menu.c`: a row of `sQolOptionRows` (patch 0190; 0193
   adds the scrolling): the setting, its English and Portuguese labels
   (92 dots at most; measure with `tools/translation/textlib.py`), and its
   values. A toggle is `QOL_TOGGLE(PORT_SETTING_QOL_X, sText_QolX)` with
   `sText_QolXPt` beside it, and reuses the game's OFF and ON (Portuguese
   through `PortText`). A setting with more than two values shows the one
   in effect; its names are given in both languages (`sQolBarSpeeds`).
   Seven rows show and the page scrolls, so a row needs nothing else.
4. Where it acts: `PlatformSettingGet(PORT_SETTING_*)` under
   `#ifdef PLATFORM_NATIVE`, and `PlatformQolEvent("what, %d", n)` each
   time it fires (a `qol:` line, `platform/qol.c`; boot.log on the
   Switch). A setting's change is logged as `scene: KEY=VALUE`.
5. New text goes only in the port's own sources (`OWN` in
   `tools/dist/romtext.py`: `option_menu.c`, `start_menu.c`,
   `port_qol.c`), and never as a literal equal to a ROM string: the leak
   check fails on one. Point at the game's symbol instead.
6. A test in `tests/qol/run.sh` or `tests/qol-ui/run.sh`: a replay that
   branches on `setting:PORT_SETTING_*` and asserts the change, played off
   and on, and its `qol:` line in the log.

## Controls and queued fixes (B2, 2026-12-14)

- Each ZR press adds one step and ZL subtracts one. Holding either makes
  a single change. The result is clamped to 1×–8×. Launch always starts
  at 1×. Above 1× SDL draws the multiplier after scaling, outside the GBA
  frame. The sound keeps its normal tempo at every speed ("Music at every
  speed", 2026-12-15). The host keyboard uses C/V for
  X/Y and Q/O for ZL/ZR.
- X opens the field's Hoenn region map once the player has the PokéNav
  (`FLAG_SYS_POKENAV_GET`). Y opens the field bag. Both return directly
  to the field. For now both shortcuts require normal player control at
  a point where START works. Scripts, fades, battles, other menus, forced
  movement, link/Union Room, Safari, Battle Pike, Pyramid and the partner
  room are excluded. The owner can widen these contexts later.
- START always lists QUIT GAME after EXIT, from the first frame it
  opens, in one window 10 tiles wide in both languages ("SAIR DO JOGO"
  needs 66 dots after the cursor). UP from the first entry selects it
  directly. The ninth entry fits by dropping the vertical padding. Until
  2026-12-15 the menu opened in the GBA's 7-tile window at its first
  entry and was rebuilt wider on the first UP or DOWN (the owner's OLED
  report); the G3 start-menu screenshot was regenerated for the fix.
  The prompt reads “Quit the game? Progress since your last save will be
  lost.” It defaults to NO. NO or B returns to START. YES exits
  through the normal shutdown path without an automatic save.
- The port logs control events to `boot.log` on Switch. See
  `docs/evidence/controls/` for Ryujinx captures and the shutdown log.
  The settings gate checks the English and pt-BR prompts, a replay
  without the map, then a disposable copy of its save with the game's
  PokéNav flag set. No fixture is shipped. It also tests
  all 91 two-button swaps, reset, held triggers, limits, and the sound
  at 2×, 3× and 2×, which must be the 1× sound sample for sample.

## Widescreen fixes (2026-12-15)

The owner's OLED run of NRO e06e298 (`logs/20261215-000407/`) found three
faults, fixed on branch `wide-fixes`. Evidence and checks:
`docs/evidence/widescreen-fixes/` (`tools/evidence/widescreen-fixes.sh`).

- **Level-up box at the left edge.** The stat box is on BG1, whose battle
  map is 256 dots across, narrower than the 284-dot frame; the left margin
  read BG1's own map on past the edge and showed the box's right border
  again. Patch 0091: BG1 draws nothing in the margins while the box is up;
  the box stays where the GBA puts it. boot.log:
  `scene: battle: level-up box, BG1 margins empty`.
- **START at two widths.** Patch 0162 opened the GBA's 7-tile window at
  the first entry and rebuilt a 10-tile one with QUIT GAME on the first
  UP/DOWN. Now QUIT GAME is listed and the window 10 tiles wide from the
  first frame, in both languages (`tests/settings/run.sh` checks it).
  boot.log: `scene: start menu: N entries, 10 tiles wide`. Regenerated on
  purpose: `docs/evidence/g3/f28950-start-menu.png`. The menus replay
  takes no start-menu screenshot; none of its files changed.
- **8 LZ77 warnings.** All were `DecompressTrainerBackPic`: pret's trainer
  back pics are not compressed and start with a zero word (size 0), so the
  GBA, mGBA and the port write nothing. Original behavior, harmless; the
  size-0 case no longer warns (57 → 0 on the route, 3 → 0 on G2).

Widescreen battle cases now tested: the level-up box (both replays, 5 and 13
boxes; menus replay frames 24437-24440 checked), the level-up banner (forced
on in gdb), the move-learn and nickname YES/NO boxes (BG0, no wrap). The
rest were tested on 2026-12-15 ("Wide battles 2", below).

Gates (NRO rev a2df6bd965): `tools/perf-gates.sh` passed all six groups on
both host builds (compiled in and from the ROM); `tests/translation/run.sh`
passed on both; `tools/dist/leak-check.py` found 0 bytes with all four
`--fail-on` flags, also with `--elf`; `tests/route/run-nx.sh` matched all
390 log lines and 12 screenshots in Ryujinx, 0 LZ77 warnings and 13
level-up boxes logged; `tools/check-saves.sh --nro`, 0 failed;
`tools/evidence/g7.sh` passed every check on both replays, its evidence
unchanged.

## QoL W1, the UI part (2026-12-15)

OPTION has a third page, QOL (MELHORIAS in Portuguese), with two rows, both
OFF by default. OFF is the original game: every gate's evidence is unchanged.

| QOL row | ON | settings.txt |
|---|---|---|
| L/R BAG POCKET (L/R NA MOCHILA) | L and R turn the bag's pocket as LEFT and RIGHT do, in BUTTON MODE NORMAL (LR already did). With L=A, L stays A and only R turns. The keys are actions, so they follow the remapping (a button bound to R turns) | `qol_bag_pockets_lr=on` |
| EFFECTIVENESS (EFICÁCIA) | an icon after each move name in the battle's move menu | `qol_move_effectiveness=on` |

The icons (patch 0192), drawn in the move name's window after the name:
a green ▲ super effective (2× and 4×), a red ▼ not very effective, a grey
dot neutral, a dark ✕ no effect, and for a status move (power 0) a spiky
yellow burst with a "!". They are 7 dots wide, or 5 when the name leaves no
room (26 of the 355 English names). Their colors are the game's standard
menu greens and the battle text palette's reds and greys, written into
colors 7-10 of the move windows' palette, black and unused there.

- **What it reads:** the target's two types and the game's type chart as
  `Cmd_typecalc` walks it (FORESIGHT included); no ability (LEVITATE,
  WONDER GUARD) is read. HIDDEN POWER uses its real type from the user's
  IVs, WEATHER BALL the type of the weather on the field. Moves whose
  damage the chart does not scale (SEISMIC TOSS, SONICBOOM, SUPER FANG,
  the one-hit KOs, COUNTER...) show only ✕ or the dot.
- **Doubles:** the icons measure against the battler A would aim at (the
  foe on the left, the right one when the left has fainted); while
  choosing a target they follow the highlighted battler, and B brings them
  back. Tested on 2026-12-15 from a generated fixture
  (`tests/wide-battles2/case-double.sh`, "Wide battles 2").
- **boot.log:** each icon logs `qol: effectiveness move=WATER_GUN vs
  types=ROCK,GROUND -> super at frame N`, each L/R turn `qol: bag pocket R
  from pocket 0 at frame N`, and each toggle `scene: qol_move_effectiveness=on`.

`tests/qol-ui/run.sh` (a gate of `tools/perf-gates.sh`): the QOL page and its
file lines; the bag ON, OFF, with L=A and with X bound to R; the first-gym
route with EFFECTIVENESS ON in English wide, English GBA and Portuguese,
whose run log stays the G1 evidence's, with every kind of icon logged and
the move menu shot against a TAILLOW (✕), a LOTAD (▼) and Roxanne's
GEODUDE (▲); and OFF at the same frames, where ON changes only pixels inside
the move names' windows. Evidence: `docs/evidence/qol-w1/`
(`tools/evidence/qol-w1.sh`).

Gates (branch `qol-w1-ui`, 2026-12-15): `tools/perf-gates.sh` passed all
seven groups on both host builds (compiled in and from the ROM; menus 65
screenshots equal, settings 60 checks, saves 0 failed, qol-ui 41 checks);
`tests/translation/run.sh` passed on both; `tests/dist/` catalog (5,750
rows), songs (530), tables (4,067 ranges) and fonts (5) passed;
`tools/dist/leak-check.py` found 0 bytes with all five `--fail-on` flags
and `--elf`; `tests/route/run-nx.sh` matched all 390 log lines and 12
screenshots in Ryujinx; the NRO with both toggles ON played the route to
the same run log and wrote the same 447 `qol:` lines, frame for frame, as
the Linux build (`docs/evidence/qol-w1/nx-boot-qol.txt`);
`tools/check-saves.sh --nro`, 0 failed; `tools/evidence/g7.sh` passed every
check, its evidence unchanged.

## QoL W1: field, text and battle (2026-12-15)

The field, text and battle part of W1: eight more rows of the QOL page,
after the UI part's two. The page now shows seven rows at a time and
scrolls, with arrows at its right edge. All eight are OFF by default, kept
in `settings.txt`, never in the save. Patches 0193-0197; `src/port_qol.c`
holds the Repel prompt and its text.

| Page 3 row (Portuguese) | Values | `settings.txt` | ON |
|---|---|---|---|
| INSTANT TEXT (TEXTO IMEDIATO) | OFF, ON | `qol_instant_text` | a 4th text speed above FAST: each page prints in one frame; `{PAUSE}` codes still wait. The save's TEXT SPEED is untouched, so mGBA shows the save's speed. A message is not held by its fanfare ("INSTANT TEXT and the fanfares", 2026-12-15) |
| BAR SPEED (VEL. DAS BARRAS) | NORMAL, FAST, INSTANT | `qol_bar_speed` | HP and EXP bars take 4 steps a frame, or all of them; the HP number ends on the same value |
| HOLD A/B TEXT (SEGURAR A/B) | OFF, ON | `qol_hold_text` | A or B held turns message pages and closes boxes, at the key repeat's pace: after 40 frames, then every 5, so the press that opens a message does not skip it. B held to run also turns pages (B TOGGLES RUN frees B) |
| RUN INDOORS (CORRER DENTRO) | OFF, ON | `qol_run_indoors` | the map header's no-running flag is lifted; tiles that stop running still do |
| B TOGGLES RUN (B LIGA CORRIDA) | OFF, ON | `qol_b_toggles_run` | on foot with the Running Shoes a B press turns running on or off, for the session; the bikes keep B (the Acro Bike's wheelie), surfing and diving ignore it |
| REPEL PROMPT (OUTRO REPELENTE) | OFF, ON | `qol_repel_prompt` | when a Repel wears off and the bag has one: "REPEL's effect wore off… Use another REPEL?", YES by default (no answer in its first 5 frames, as the game's YES/NO). It offers the Repel used last this session, else REPEL, SUPER REPEL, MAX REPEL. YES shows the game's own "used the REPEL" message |
| PC: B DROPS (PC: B SOLTA) | OFF, ON | `qol_pc_b_drop` | in MOVE POKéMON, B with a Pokémon held on an empty box slot places it, as PLACE does (the game says "You're holding a POKéMON!"). In the party, B still takes the cursor to the box |
| EXP. SHARE ALL (EXP. P/ TODOS) | OFF, ON | `qol_exp_share_all` | every Pokémon not sent in gets half the EXP, held item or not; those sent in get what they would with no Exp. Share held. Lucky Egg, trainer and traded bonuses apply; Eggs and an in-game partner's Pokémon get none. Each prints the game's "gained N EXP." line |

Every change of a row logs a `scene:` line and every action a `qol:` line
(boot.log on the Switch): `scene: qol_instant_text=on`,
`qol: instant text, window 0`,
`qol: HP bar fast, 13 frames`, `qol: hold A/B advanced text`,
`qol: run indoors, map 2052`, `qol: B run on`, `qol: repel prompt, item 86`,
`qol: repel prompt: used, 100 steps` or `: declined`, `qol: pc drop, slot 0`,
`qol: exp share 1 mons`.

Choices the owner may revisit:
- INSTANT TEXT is a row of page 3, not a 4th value of page 1's TEXT
  SPEED, so page 1 stays as the game draws it; ON overrides TEXT SPEED.
- EXP. SHARE ALL keeps Emerald's split among the Pokémon sent in (the 6th
  generation gives each of them the whole) and prints one line per
  Pokémon, as a held Exp. Share does.
- B TOGGLES RUN and the Repel the prompt offers first are remembered for
  the session only: nothing goes in the save or `settings.txt`.

`tests/qol/run.sh` (the `qol` group of `tools/perf-gates.sh`) plays the
page, then each scenario from the menus replay's save in Petalburg with
every toggle off and with its toggle on (63 checks; `tests/qol/bars.replay`
fails without the fix for the HP number found in review). A replay given
`--save` now starts from a copy of it. Evidence:
`docs/evidence/qol-w1-field/` (`tools/evidence/qol-w1-field.sh`), with the
NRO's boot.log lines in `nx-boot-qol.txt`.

Gates (branch `qol-w1-field` merged with the UI part, 2026-12-15):
`tools/perf-gates.sh` passed all eight groups on both host builds
(compiled in and from the ROM; menus 65 screenshots equal, saves 32 passed
and 0 failed, settings 60, qol-ui 41, qol 63 checks, both
`ESMERALDA_PPU_CHECK` runs 0 frames); `tests/translation/run.sh` passed on
both; `tests/dist/` catalog (5,750 rows), fonts (5), songs (530) and
tables (4,067 ranges) passed; `tools/dist/leak-check.py` found 0 bytes
with all five `--fail-on` flags and `--elf`; `tests/route/run-nx.sh`
matched all 390 log lines and 12 screenshots in Ryujinx;
`tools/check-saves.sh --nro`, 23 passed, 0 failed; `tools/evidence/g7.sh`
passed every check, its evidence unchanged. Under Ryujinx the NRO played
`tests/qol/repel.replay` to the host's run log, pictures and `qol:` lines,
and `tests/qol/page.replay` the same up to its host-only LANGUAGE step.

## QoL W3, items 1 to 8 (2026-12-15)

Items 1 to 8 of W3 are eight more rows of the QOL page, after W1's ten
and W2's three, before W3's items 9 to 16.
All are OFF by default, kept in `settings.txt`, never in the save; OFF is
the original game. Patches 0250-0258; two native crashes the tests found
are fixed in 0065 and 0066.

| QOL row (Portuguese) | `settings.txt` | ON |
|---|---|---|
| HMs FROM BAG (MO DA MOCHILA) | `qol_hm_from_bag` | when no Pokemon knows CUT, SURF, STRENGTH, ROCK SMASH, WATERFALL, DIVE, FLY or FLASH and the bag has its HM, a Pokemon that can learn it (else the first that is not an Egg) uses it; FLY and FLASH appear in the party menu. The badges are still required, as the game checks them |
| SURE BITE (PESCA CERTA) | `qol_sure_bite` | every cast bites: A during the dots goes to "Oh! A bite!", the line waits for A with no timeout, one round. The wild Pokemon is the game's roll. A map with no fishing Pokemon still says "Not even a nibble" |
| SUMMARY IV/EV (RESUMO IV/EV) | `qol_summary_ivs` | the skills page colors a stat the nature raises red and one it lowers blue; A cycles STATS, IVs and EVs (the title tab reads POKéMON IVs / EVs, IVs / EVs POKéMON in Portuguese) and the view stays while UP and DOWN change the Pokémon, the page changes and the summary screen closes and opens, until the game is closed (patch 0259); HIDDEN POWER's type icon shows the type its IVs make |
| R SWAPS BIKE (R TROCA BICI.) | `qol_bike_swap` | R while riding swaps the Mach and Acro Bikes at the next step, with a bell: the bag's bike changes in its slot and the registered item follows, as Rydel's swap writes them. Not in an Acro trick, a forced move, on rails or a muddy slope; on foot R does nothing |
| REPEAT MEDICINE (REPETIR REMÉDIO) | `qol_repeat_medicine` | a Potion or other medicine, a Rare Candy (also after its evolution or new move) or a PP item used from the field bag leaves the party menu open while the bag has another; B leaves |
| FAST NURSE (CURA RÁPIDA) | `qol_fast_heal` | the nurse heals without her question (answered YES), her "I'll take your POKéMON", her bow and her farewell: one A, at "We've restored your POKéMON". The heal is the game's script. 410 frames instead of 934 with A mashed |
| B TO RUN (B VAI P/ FUGIR) | `qol_b_to_run` | B in a wild (or Safari) battle's action menu moves the cursor to RUN |
| R: LAST BALL (R: ÚLTIMA BOLA) | `qol_last_ball` | R in a wild battle's action menu throws, without the bag, the ball thrown last this session if the bag has one, else the POKé BALLS pocket's first. One ball is used as from the bag; the box-full message refuses it. Not in trainer, link, Frontier or Pyramid battles. Inside the bag R still turns the pocket (L/R BAG POCKET) |

boot.log: `qol: hm from bag, move 57`, `qol: sure bite, rod 0`,
`qol: summary view 1`, `qol: summary opens on view 2`,
`qol: summary kept view 2 for another Pokemon`,
`qol: summary kept view 2 on the skills page`, `qol: summary hidden power type 8`,
`qol: bike swap to 272`, `qol: repeat medicine, item 13`,
`qol: fast heal, 0`, `qol: b to run, 0`, `qol: last ball, item 4`, and each
toggle's `scene: qol_<key>=on`.

Choices the owner may revisit:
- Which Pokemon uses an HM no one knows: one that can learn it, else the
  first that is not an Egg (the wiki offers either). The auto-Flash of the
  wiki is not done: it sets FLAG_SYS_USE_FLASH, which the game would not.
- SURE BITE keeps the A press at the bite, so an encounter stays a choice.
- R SWAPS BIKE acts only while riding; the bell is the only feedback.
- The last ball is remembered for the session only.
- SUMMARY IV/EV shows IVs and EVs, which the game hides (the owner asked
  for them); it also works on the Battle Factory's rental Pokemon.
- The view is the player's choice for the session: kept across Pokemon,
  pages and screens (not saved, so a new session starts on STATS). The other
  choice was to go back to STATS when the summary screen closes; the title
  tab and the "A SWITCH" prompt say which view is up either way. With the
  toggle off the next screen starts on STATS.

`tests/qol-w3a/run.sh` (the `qol-w3a` group of `tools/perf-gates.sh`) plays
the page, then each scenario from the menus replay's save in Petalburg and
fixtures from it (`tests/qol-w3a/fixture.py`: items, badges, a registered
item, HP), off and on. Untested at runtime: CUT, STRENGTH, ROCK SMASH,
WATERFALL, DIVE and FLASH (the same hook as SURF and FLY), the Gold Card
nurse, double battles, the Battle Pyramid, BUTTON MODE LR. Evidence:
`docs/evidence/qol-w3a/` (`tools/evidence/qol-w3a.sh`).

### SUMMARY IV/EV after the owner's OLED run (2026-12-15)

The owner played NRO 3880fba on the OLED (pt-BR, widescreen, ZR step 3) with
SUMMARY IV/EV turned on in the OPTION menu at frame 3295, and reported two
things.

**1. The view was lost between Pokemon.** 0258 set the view back to STATS in
`Task_ChangeSummaryMon`, `ChangePage` and `ShowPokemonSummaryScreen`. The log
shows it: the A at frame 48784 made the view IVs (`qol: summary view 1`); the
Pokemon was then changed with DOWN, UP, UP, DOWN, DOWN (49071 to 49254) and
the next A, at 49299, logged `view 1` again, where the view kept would have
been 2 (EVs); the same at 51521 after DOWN, UP, DOWN. Patch 0259 keeps the
view: UP and DOWN print the next Pokemon's numbers in it, pages and the
screen keep it, and the toggle off resets it, so turning it on again starts
on STATS. `tests/qol-w3a/summary-keep.replay` fails at its first `expect`
after a DOWN without 0259 (line 43, `sQolSummaryView` is 0) and passes with
it; `summary-skills.replay` and `summary.sh` check the same from the first
Pokemon's IVs to the second's, the moves page and back.

**2. The "crash" on the IV screen was neither a crash nor a hang of the
game.** The run's files are `boot.log`, `stderr.log` and `frames.csv`; there
is no `crash.txt`.

- `frames.csv` has a row for every game frame, 0 to 55317, none missing. The
  1,983 frames after the last key (DOWN, frames 53326-53334, to the next
  Pokemon) are the idle summary screen: `game_ms` 0.017 ms and `work_ms`
  0.4 ms, as in the 2,000 idle frames before the A at 51521. The game was
  waiting in `Task_HandleInput` when the file ends. A hang stops the rows
  while the log's clock goes on (the writer thread flushes every 200 ms).
- The two `pace: N ms behind, resync` lines (frames 46475 and 55142) are one
  frame each with `late_ms` 1,462 and 1,308 and `work_ms` 0.5: the process
  was not running, which is HOME (or the console's capture button)
  suspending it, not the game's work. The log ended 175 frames after the
  second.
- A close from HOME ends a log with no `exit:` line, as the system ends the
  suspended process. Six of the seven earlier runs of the NRO end that way
  (the last line a `pace:` or `ff:` line, and frames.csv goes on for 149 and
  326 frames after the `pace:` line in the two that have one); the one with
  `exit:` lines is QUIT GAME, and the three others are the skeleton. The
  crash handler writes `crash.txt` for a CPU exception only.
- "Y bag pressed" (frame 48110) is `input.c` logging the key on any screen;
  only the field's start menu acts on it (`Y open bag`), and no such line
  follows. The bag was not opened.

On the host, the owner's party (the save only copied to a temporary folder,
never committed), pt-BR, the toggle on and the owner's key runs from
`frames.csv` (each key held and released at its frame) gave the same twelve
`qol: summary view` lines in the same order, and the same last screens: the
IVs of the fourth Pokemon at frame 51527, then DOWN to the fifth, shown as
STATS (the first bug). 166 randomly mashed runs of the summary screen with the
toggle on (A, UP, DOWN, LEFT, RIGHT, L, R, X, Y, ZL and ZR, 0 to 40 frames
apart, closing and opening the screen between bursts) did not hang or crash,
and 100 more on each host build with 0259 and 0260. A UBSAN/ASAN build of
them showed one memory fault on this screen's path: `PutPageWindowTilemaps`
put `WINDOW_NONE`'s tilemap (index 255 of `gWindows[32]`), which in the NRO
is `gMPlayTrack_SE2`'s ninth track (found from `esmeralda.elf`), usually
zero. Patch 0260 skips it. It is not the owner's "crash": the log shows the
game healthy until it was closed. What the owner saw cannot be told from the
files; the first bug is what the IV screen did at 53326. If a freeze or a
black screen comes back, read `frames.csv` (do the rows go on, is `game_ms`
still 0.02 ms) and the last `qol: summary` lines.

Gates for the two fixes (patches 0259 and 0260; NRO 5297b22d built from
729be95, 2026-12-15): `tools/perf-gates.sh` passed all eleven groups on both
host builds (compiled in and from the ROM; menus 65 screenshots equal, saves
32 passed and 0 failed, settings 62, qol-ui 41, qol 63, qol-w2 32, qol-w3b 81,
qol-w3a 159 checks, 21 of them new); `tests/translation/run.sh` passed on
both; `tests/dist/` catalog (5,750 rows), fonts (5), songs (530) and tables
(4,067 ranges, `build/dev-rom` and the NRO's build) passed;
`tools/dist/leak-check.py` found 0 bytes with all five `--fail-on` flags and
`--elf`; `tests/route/run-nx.sh` matched all 390 log lines and 12 screenshots
in Ryujinx; `tools/check-saves.sh --nro`, 23 passed and 0 failed.

Gates (branch `qol-w3a` merged with music at every speed, QoL W3 9-16 and
QoL W2; NRO 145e63cb, 2026-12-15): `tools/perf-gates.sh` passed all eleven
groups on both host builds (compiled in and from the ROM; menus 65
screenshots equal, saves 32 passed and 0 failed, settings 62, qol-ui 41,
qol 63, qol-w2 32, qol-w3b 81, qol-w3a 138 checks);
`tests/translation/run.sh` passed on both; `tests/dist/` catalog (5,750
rows), fonts (5), songs (530) and tables (4,067 ranges, `build/dev-rom` and
the NRO's build) passed; `tools/dist/leak-check.py` found 0 bytes with all
five `--fail-on` flags and `--elf`; `tests/route/run-nx.sh` matched all 390
log lines and 12 screenshots in Ryujinx; `tools/check-saves.sh --nro`, 23
passed and 0 failed; `tools/evidence/g7.sh` passed every check, its
evidence unchanged. Under Ryujinx the NRO played the FAST NURSE, R SWAPS
BIKE and R: LAST BALL scenarios to the host's run logs and `qol:` lines
(`docs/evidence/qol-w3a/nx-boot-qol.txt`).

## INSTANT TEXT and the fanfares (2026-12-15)

The owner's OLED run: with INSTANT TEXT on, some messages could not be
answered for a while after they showed, for example the text after picking
a berry tree.

**Cause.** The scripts wait for the fanfare before they take a button. The
berry tree runs `message` "picked", `playfanfare MUS_OBTAIN_BERRY`,
`waitmessage`, `waitfanfare`, `waitbuttonpress`
(`data/scripts/berry_tree.inc`). INSTANT TEXT prints the text in one frame,
then `waitfanfare` holds the script for the fanfare's 120 frames and A does
nothing. At normal text speed the printing hid most of that wait. Since
"Music at every speed" the fanfare counts in real time, so at 8x the wait
is 960 game frames: two seconds on screen at every speed.

**The waits found** (88 `waitfanfare` in pret's scripts, and the game's C):

| Case | Fanfare | How the game waits |
|---|---|---|
| berry tree (and QUICK BERRIES' script) | MUS_OBTAIN_BERRY | `waitfanfare` before `waitbuttonpress` |
| item ball, hidden item, gift (`giveitem`), key item, decoration, TM | MUS_OBTAIN_ITEM, MUS_OBTAIN_TMHM | "found one" or "obtained" shown, `waitfanfare`, then "put away" replaces it (`obtain_item.inc`) |
| badge | MUS_OBTAIN_BADGE | "received the badge", `Common_EventScript_PlayGymBadgeFanfare` |
| Match Call registration, Pokédex, starter, Frontier symbols | MUS_REGISTER_MATCH_CALL and others | after a `msgbox` the player has answered, or before the next text |
| battle level-up and learned move | MUS_LEVEL_UP | `{WAIT_SE}` in "grew to LV." and "learned", which waits for the fanfare on the SE2 player |
| RARE CANDY, a move learned from the party menu | MUS_LEVEL_UP | the party menu's own `WaitFanfare` (no fanfare task) or `IsFanfareTaskInactive` before A |
| Move Relearner, evolution scene's learned move, Egg hatching | MUS_LEVEL_UP, MUS_EVOLVED | the fanfare before A, or before the next text |
| Pokémon Center | MUS_HEAL | the Poké Ball animation waits for it (`field_effect.c`); no text waits for a press. Unchanged: FAST NURSE shortens the nurse |

`delay`, `waitse` and `waitmoncry` were checked. `delay` times cutscenes
between messages. `waitse` comes before the message (`Std_FindItem` waits
for the A press's sound). `waitmoncry` after a Pokémon's cry and its
`msgbox` (38 scripts) can hold the answered box for the rest of the cry,
under a second; it is left as the game does it. The trade's evolution
scene, the minigames, the contest and Mystery Gift are unchanged.

**Fix** (patch 0261, active only with INSTANT TEXT on). A wait on a
fanfare ends when the player can answer the message. The fanfare plays to
its end and the music resumes after it, as `Task_Fanfare` resumes it:

- `waitfanfare`: after a message the player answered, or before a
  `waitbuttonpress`, it goes on at once. When the script replaces the
  message next ("found one", "obtained", the badge), A or B ends it once
  the text has printed, as for any other page. With no message up (a
  cutscene) it waits as before.
- `{WAIT_SE}` held only by the fanfare goes on; another sound still waits.
- The party menu's level-up stats and learned move, the Move Relearner,
  the evolution scene's learned move and an Egg's hatching take A at once.

The skipped fanfare is counted down every frame from `VBlankIntr`, not by
the task: a screen that resets the tasks (the bag, the party menu, a
battle) would otherwise end `Task_Fanfare` and leave the music paused, and
a RARE CANDY's fanfare has no task. `IsFanfareTaskInactive` stays false
until it ends, so a warp's new music waits for it as it waits for any
fanfare. A second fanfare restarts the one fanfare player: two berry trees
picked in a row play one fanfare at a time, the second from its start.
Each skip logs `qol: fanfare wait skipped (MUS_OBTAIN_BERRY)` (boot.log on
the Switch). A separate QoL row was not added: answering a printed message
at once is what INSTANT TEXT is for, and with the toggle off the game is
unchanged.

Choices the owner may revisit:
- A battle that starts during the fanfare's last second (a trainer's eyes
  or grass) stops it, as a battle stops every sound; the music is the
  battle's.
- A fanfare after an answered message goes on even with the screen faded
  to black (a heal outside a Pokémon Center,
  `Common_EventScript_OutOfCenterPartyHeal`): the screen fades back in
  while the jingle plays. A fanfare with no message up still waits.

`tests/qol-fanfare/run.sh` (the `qol-fanfare` group of
`tools/perf-gates.sh`) plays three scenarios from fixtures of the menus
replay's save, with the toggle off and on, at 1x and at 8x: two berry
trees on Route 104, the second picked during the first fanfare; the POKé
BALL on Route 104 ("found one", then "put away" during the fanfare); a RARE
CANDY on Wurmple (the stats during the fanfare, then the bag's screen
change before it ends). Each asserts that off the player moves after the
fanfare and on before it, and that the music plays again at the end. Then
`first-gym.replay` with the toggle on: it passes, logs 23 skips (16
MUS_LEVEL_UP, 5 MUS_OBTAIN_ITEM, MUS_OBTAIN_TMHM, MUS_OBTAIN_BADGE) and
ends with the music playing. The ON scenarios fail on the build before the
fix at their first `expect` after the message. New replay facts:
`bgm_paused`, `se2_playing`, `u16:VARIABLE`, and `MUS_*` names. Evidence:
`docs/evidence/qol-fanfare/` (`tools/evidence/qol-fanfare.sh`).

Frames from the message to the player's next step, off and on: the berry
tree 228 and 16, the item ball 166 and 12, the RARE CANDY's stats 81 and 1;
at 8x 1044 and 16, 1280 and 12, 635 and 1. The music came back 181, 158 and
79 frames after the message (1013, 1271 and 634 at 8x), when the fanfare
ended (`frames.txt`). With the toggle on, `first-gym.replay` takes 127,974
frames instead of 191,029. At 8x it reached Petalburg Woods and the
fanfares' waits passed (a warp out of Birch's lab waited for the
background fanfare, 1,228 frames), then the party fainted on Route 104 at
5 HP, a route the RNG of the shorter run changed; the 8x scenarios above
pass.

Gates (branch `fix-instant-text-wait` merged with wide battles 2, NRO rev
c23a592, 2026-12-15): `tools/perf-gates.sh` passed all thirteen groups on
both host builds (compiled in and from the ROM; menus 65 screenshots equal,
saves 32 passed and 0 failed, settings 62, qol-ui 41, qol 63, qol-w2 32,
qol-w3b 81, qol-w3a 159, wide-battles2 84, qol-fanfare 37 checks, both
`ESMERALDA_PPU_CHECK` runs 0 frames); `tests/translation/run.sh` passed on both; `tests/dist/` catalog
(10,185 rows), fonts (5), songs (530) and tables (4,067 ranges,
`build/dev-rom` and the NRO's build) passed; `tools/dist/leak-check.py`
found 0 bytes with all five `--fail-on` flags and `--elf`;
`tests/route/run-nx.sh` matched all 390 log lines and 12 screenshots in
Ryujinx; `tools/check-saves.sh --nro`, 23 passed and 0 failed;
`tools/evidence/g7.sh` passed every check, its evidence unchanged. Under
Ryujinx the NRO (rev 9e5338efb4, before the merge) played the three
scenarios with the toggle on to the host's run logs and `qol:` lines
(`docs/evidence/qol-fanfare/nx-boot-qol.txt`).

## Music at every speed (B4, 2026-12-15)

The music, the cries and the sound effects keep the GBA's tempo and pitch
at every speed from 1× to 8×. This replaces "sound off above 2×".

**How.** At speed N the game runs N frames for each one shown. The sound
engine runs in the first of each N: the V-Count handler's `m4aSoundVSync`,
the V-Blank handler's `m4aSoundMain` and the frame's mix
(`PlatformSoundEngineRuns`, the sound clock in `platform/frame.c`; patch
0180). The engine therefore runs 59.7275 times a second of real time,
whatever the speed. A sound the game starts in a frame without the engine
starts at the next engine frame. Two starts on the same player in one
group of N leave the later one, as on the GBA when both land in one frame.
A speed change starts a new group at once. It logs
`audio: tempo locked at speed Nx at frame F` (stderr, `boot.log` on the
Switch) after the `scene: ZR speed Nx` line. At 1× every frame runs the
engine, as before.

**Waits.** The game waits on its sounds in two ways, and each follows the
sound it waits on:

- **Real time:** a cry (`IsCryPlaying`), a sound effect (`IsSEPlaying`,
  battle animations' `waitsound`) or a fanfare. The fanfare counters
  (`Task_Fanfare`, `WaitFanfare`) count engine frames, so the music resumes
  after the fanfare is heard whole. So do the battle animations' and health
  boxes' caps on a sound effect (90 and 30 frames, then the game stops it),
  so an effect is not cut at an eighth of its length at 8×. Fast-forward
  slows to real time during these waits, because on the GBA the game waits
  for the sound to end. A run above 1× therefore takes more game frames
  than at 1×, and what depends on the frame count, such as the random
  numbers, differs. Before, the game ran the same frames at every speed.
- **Game frames:** a music fade. Frames without the engine still step the
  players' fades (`m4aSoundFadesOnly`), so a warp that waits for its music
  to fade out takes as many game frames as at 1×. The fade itself sounds N
  times shorter.

The alternative, waits in game frames with the music in real time, needs a
second sound engine: one at the game's pace that answers the game, and one
in real time that is heard. Fanfares would then be cut short, and the
engine's state would have to be kept twice. It is left for the owner to
ask for, if fast-forward through battles should not wait for the sounds.

**No option.** At 1× nothing changes, byte for byte. Above 1× the sound
plays and the waits above follow it. If the owner wants the old
fast-forward back (silent, no waits), it would be one row on the QOL page.

**Evidence** (`docs/evidence/music-speed/`, `tools/evidence/music-speed.sh`):

- At 1×, the sound is byte for byte the build before's: the title run
  (10,972,544-byte WAV) and the whole first-gym route (838,426,324 bytes,
  191,029 frames), same SHA-256.
- At 2×, 4× and 8× from frame 700, the recorded sound is the 1× run's,
  sample for sample, and one GBA frame of sound per engine frame: 1,600
  frames at 8× (13,500 game frames) give 38.6 s of sound, as at 1×. The
  settings gate checks the same at 2×, 3× and 2× (check 8).
- `first-gym.replay` at 8× (ZR seven times before the title) passes: every
  cry, sound effect, fanfare and fade wait on the way to the Stone Badge
  resolves. It takes 292,649 game frames and 612.6 s of real time (the
  sound recorded). At 1× the route is 191,029 frames, 3,198.3 s. The build
  before at 8× (silent above 2×) took the same 191,029 frames, 399.8 s.
  Waiting for the sounds makes this route 53% longer at 8×, an effective
  5.2× instead of 8×. With the battle sound-effect caps still in game
  frames (the first commit) it took 255,337 frames and 534.5 s (6.0×), but
  an effect was stopped at 90 game frames, 0.19 s at 8×.
- Its 30 fanfares (level-up, item, TM, heal, badge) each resumed the music
  after their length in engine frames (80, 160, 220 or 340; one 160 ended
  at 159), 8 game frames per engine frame. At 1× the same fanfares took
  their length, or 161 for the heal fanfare.

**Cost.** At 8× the sound engine and the mix now run in one game frame of
eight. G2 at 8× in Ryujinx, handheld, on the merged NRO (`g2-8x.txt`, the
trace differs because the game waits for its sounds): 7.97×, 0.519 ms of
work per game frame (m4a 0.007 ms, mix 0.029 ms), 4.2 ms of each 16.7 ms
display frame, 3 underruns over 7 pace resyncs. Interleaved with the NRO
before (`g2-8x-ab.txt`, the clean runs' medians): 0.538 ms at 7.93× against
1.101 ms (m4a 0.053 ms, mix 0.306 ms), 8.8 ms of each display frame, at
7.90×. The NRO before mixed every frame and dropped what the device could
not take. At 1× G2 passed on the merged NRO (`g2-1x.txt`): 59.727 fps, p99
16.760 ms, mean work 0.677 ms (m4a 0.050 ms, mix 0.245 ms), 0 underruns,
the trace the same as the host's. Before the merge three attempts failed
while other agents' gates loaded the host (54.9 to 58.9 fps,
`g2-1x-failed-attempts.txt`), and a fourth passed at 59.694 fps. The NRO's
`boot.log` has the seven `audio: tempo locked` lines (`nx-boot-8x.txt`).

**Gates** (merged with QoL W1, NRO rev 5c49c85ad8): `tools/perf-gates.sh`
passed all eight groups on both host builds; `tests/translation/run.sh`
passed on both; `tests/dist/songs.py` verified 530 songs, and `fonts.py`,
`catalog.py` and `tables.py` passed; `tools/dist/leak-check.py` found 0
bytes with all five `--fail-on` flags and `--elf`; `tests/route/run-nx.sh`
matched all 390 log lines and 12 screenshots; `tools/check-saves.sh
--nro`, 0 failed; `tools/evidence/music-speed.sh` passed, its numbers
unchanged by the merge.

## QoL W3, items 9-16 (2026-12-15)

Items 9 to 16 of W3: nine more rows of the QOL page and an EVENT TICKETS
action, after the earlier rows. All nine toggles are OFF by default and
kept in `settings.txt`, never in the save. Patches 0230-0233;
`src/port_qol_w3b.c` holds the tickets, the full bag's fallback and the
party menu's new words, `data/scripts/port_qol_berry.inc` the berry tree's
short script.

| Item | Page 3 row (Portuguese) | `settings.txt` | ON |
|---|---|---|---|
| 9 | PARTY/PC MENUS (MENUS EQUIPE/PC) | `qol_party_pc_shortcuts` | in the field's party menu SELECT starts SWITCH on the Pokemon under the cursor and a second SELECT swaps; NICKNAME after ITEM for a Pokemon the Name Rater would rename (the player's own, not an Egg); MOVE POKéMON first in the PC's menu |
| 10 | SKIP INTRO (PULAR ABERTURA) | `qol_skip_intro` | the title screen at frame 38 instead of about 3200: the copyright screen's set-up frame, the save loaded, then the intro's end |
| 10 | QUICK SAVE (SALVAR DIRETO) | `qol_quick_save` | saving over the same file does not ask "There is already a saved file"; a different file still asks |
| 10 | FAST WARPS (PASSAGEM RÁPIDA) | `qol_fast_warps` | a warp's fade takes 2 steps each way instead of 8, and the old map's music fades in 16 frames instead of 32 or 64: a door in and a mat out take 222 frames, not 310 |
| 11 | POISON: 1 HP (VENENO: 1 HP) | `qol_poison_survive` | the field poison takes no HP below 1 and does not flash for a Pokemon at 1, which stays poisoned |
| 12 | QUICK BERRIES (FRUTAS RÁPIDAS) | `qol_quick_berries` | a tree's berries are picked with one message and no question; an empty patch opens the bag's BERRIES at once (B plants nothing); with the WAILMER PAIL a growing plant is watered with no message; in the BERRY BLENDER every berry goes in at once (124 frames sooner with three players) |
| 13 | REMATCH CALLS (SÓ REVANCHES) | `qol_rematch_calls_only` | a registered trainer calls only to ask for a rematch (the pret wiki's `Get-Match-Calls-Only-If-Caller-Wants-a-Rematch`) |
| 14 | FULL BAG TO PC (EXCESSO P/ O PC) | `qol_full_bag_to_pc` | an item a script gives or the player finds, with no room in its pocket, goes to the PC's item storage: "The BAG is full, so the POTION went to the PC." Not Key Items, not in the Battle Pyramid, not shop purchases |
| 15 | PARTY RELEARN (RELEMBRAR GOLPE) | `qol_party_relearn` | RELEARN in the field's party menu while the bag has a HEART SCALE and the Pokemon a move to relearn: the Move Relearner, then back to the party; a move learned costs one HEART SCALE |
| 16 | EVENT TICKETS (BILHETES EVENTO) | none: an action | A asks "GET THE EVENT TICKETS?" in the header and NO/YES in the row, NO first; YES gives the EON TICKET, AURORA TICKET, MYSTIC TICKET and OLD SEA MAP with their ship and "received" flags, as the Mystery Gift scripts do. A ticket the player has, was given, or whose Pokemon was met is skipped. Only with a game loaded (OPTION from START); from the title screen the row is faded. The flags and items go in the save when the player saves: the save stays valid and holds event content |

boot.log lines: `scene: qol_skip_intro=on` for each change, and
`qol: party select: switch from slot 0`, `qol: party nickname, slot 0`,
`qol: pc menu: MOVE POKEMON first`, `qol: skip intro`, `qol: quick save`,
`qol: fast warp: fade out` / `fade in`, `qol: poison left slot 0 at 1 HP`,
`qol: quick berries: tree 11`, `qol: quick berries: 3 berries thrown at
once`, `qol: match call skipped, trainer 318` or `rematch`, `qol: full bag:
item 13 sent to the PC`, `qol: party relearn: learned, HEART SCALE paid,
slot 0`, `qol: event tickets: asked`, `declined`, `gave item 275`, `4
given`.

Choices the owner may revisit:
- Item 10 is three rows: skipping the intro, the second save question and
  the warp fades are separate preferences, and SKIP INTRO changes the boot
  frames.
- The party menu's action window holds nine entries. A Pokemon with four
  field moves shows NICKNAME and not RELEARN.
- NICKNAME follows the Name Rater's rule (the player's own Pokemon) but
  airs no Name Rater TV show.
- FULL BAG TO PC covers what scripts give and items found, not shop
  purchases, which still say the bag is full.
- QUICK BERRIES waters at once even a plant already watered at this
  stage, so its growth message shows only without the WAILMER PAIL.
- SKIP INTRO skips only the boot's intro; the title screen's idle replay
  of the intro is unchanged.

`tests/qol-w3b/run.sh` (the `qol-w3b` group of `tools/perf-gates.sh`) plays
the page from START and from the title screen, then each scenario off and
on, from the menus replay's save or a fixture `tests/qol-w3b/fixture.py`
makes from it (a HEART SCALE and a forgotten GROWL, a poisoned Mudkip at 2
HP, berry trees on Route 104, a continue-game warp to Lilycove's Contest
lobby with a POKéBLOCK CASE, CALVIN registered, a full ITEMS pocket), with
every W3 toggle on, and written off. Evidence: `docs/evidence/qol-w3b/`
(`tools/evidence/qol-w3b.sh`).

Gates (branch `qol-w3b` merged with music at every speed, 2026-12-15):
`tools/perf-gates.sh` passed all nine groups on both host builds
(compiled in and from the ROM; menus 65 screenshots equal, saves 32
passed and 0 failed, settings 62, qol-ui 41, qol 63, qol-w3b 81 checks,
both `ESMERALDA_PPU_CHECK` runs 0 frames); `tests/translation/run.sh`
passed on both; `tests/dist/` catalog (5,750 rows), fonts (5), songs (530)
and tables (4,067 ranges) passed; `tools/dist/leak-check.py` found 0 bytes
with all five `--fail-on` flags and `--elf`; `tests/route/run-nx.sh`
matched all 390 log lines and 12 screenshots in Ryujinx;
`tools/check-saves.sh --nro`, 23 passed, 0 failed; `tools/evidence/g7.sh`
passed every check, its evidence unchanged. Under Ryujinx the NRO played
`tests/qol-w3b/party.replay` with every W3 toggle on, `relearn.replay` and
`berries.replay` to the host's run logs, pictures and `qol:` lines
(`docs/evidence/qol-w3b/nx-boot-qol.txt`).

## QoL W2: reusable TMs, trade evolutions, forget HMs (2026-12-15)

Three more rows of the QOL page, after W1's ten and before W3's rows 9-16, OFF by default, kept in
`settings.txt` and never in the save. Patches 0240-0243;
`src/port_qol_moves.c` holds what they share.

| Page 3 row (Portuguese) | `settings.txt` | ON |
|---|---|---|
| REUSABLE TMs (MT REUTILIZÁVEL) | `qol_reusable_tms` | teaching a TM keeps it, as teaching an HM does. The bag shows a TM without its quantity, as it shows an HM. A shop does not buy one ("Oh, no. I can't buy that."), so a TM given once is not lost by a sale; buying is unchanged |
| NO-TRADE EVOS (EVOL. SEM TROCA) | `qol_trade_evolutions` | KADABRA, MACHOKE, GRAVELER and HAUNTER evolve at their next level-up (a battle or a RARE CANDY), as a trade would at any level; B still stops it and an EVERSTONE prevents it. METAL COAT, KING'S ROCK, DRAGON SCALE, UP-GRADE, DEEP SEA TOOTH and DEEP SEA SCALE are used from the bag on the Pokémon as a stone is: the party shows NO USE on the others, the evolution cannot be stopped, and the item is used up, as a trade uses it up |
| FORGET HMs (ESQUECER MO) | `qol_forget_hms` | an HM move can be forgotten for a new one wherever a move is learned: TMs, HMs, tutors and the Move Relearner (the summary screen's choice), a battle's level-up, and the evolution scenes |

How they keep the save and the game valid:
- Nothing new is stored, and no item is added: the save keeps the
  quantities, species and moves the player has, all vanilla values, so
  it still loads in mGBA (where a TM is consumed again).
- The trade-evolution items come from `gEvolutionTable` (`EVO_TRADE_ITEM`),
  so the list is the game's own.
- The trigger follows Emerald Legacy
  (https://mryakobo.github.io/poke-emerald-legacy-docs): a trade's item is
  used from the bag "like a stone", and the item-less trade evolutions
  become level-ups. Emerald Legacy puts those at fixed levels (MACHOKE and
  GRAVELER 38, KADABRA and HAUNTER 42), which also changes difficulty; here
  they happen at the next level-up, as soon as a trade would allow. Emerald
  has no Link Cable item, and a new item would change what the save holds.
- FORGET HMs leaves the Move Deleter as it is: it already deletes HM moves,
  and it still keeps the last Pokémon that knows SURF from forgetting it.
  Elsewhere there is no such guard: HMs stay in the bag, so an HM move can
  be taught again to any Pokémon in the party or the PC that can learn it.

Each action logs a `qol:` line (boot.log on the Switch), naming pret's
constants: `qol: reusable TM TM06 kept`, `qol: reusable TM TM06 not sold`,
`qol: trade evolution ONIX -> STEELIX, item METAL_COAT`,
`qol: trade evolution KADABRA -> ALAKAZAM, level up` (when the evolution
starts; B can still stop it),
`qol: forget HM STRENGTH allowed` (once, at the summary's choice). Each change
of a row logs `scene: qol_reusable_tms=on`.

Choices the owner may revisit:
- A shop refuses to buy a TM while REUSABLE TMs is ON. The other choice,
  the vanilla price, would let a sale lose a one-off TM.
- The item-less trade evolutions happen at the next level-up rather than
  at Emerald Legacy's fixed levels.

`tests/qol-w2/run.sh` (the `qol-w2` group of `tools/perf-gates.sh`) plays
the page, then a fixture made from the menus replay's save
(`tests/qol-w2/w2-save.py`: an ONIX that knows STRENGTH, TACKLE, HARDEN and
BIND, a KADABRA, TM06, a METAL COAT and a RARE CANDY). It plays the Petalburg
Mart's SELL and TM06 taught to ONIX, and the METAL COAT and RARE CANDY.
Each scenario runs with its toggles off and on, then with every toggle
written off and with the other scenario's toggles on, which give the
original run. Replays gain `knows:MOVE_*`. The battle's and the evolution
scenes' HM checks share `QolHmCantBeForgotten` with the summary screen but
no replay reaches them. Evidence: `docs/evidence/qol-w2/`
(`tools/evidence/qol-w2.sh`, with `--nx` the NRO's boot.log lines in
`nx-boot-qol.txt`).

Gates (branch `qol-w2` merged with music at every speed and QoL W3 items
9-16, 2026-12-15, NRO rev d125ce5ec9): `tools/perf-gates.sh` passed all ten
groups on both host builds (compiled in and from the ROM; menus 65
screenshots equal, saves 32 passed and 0 failed, settings 62, qol-ui 41,
qol 63, qol-w2 32, qol-w3b 81 checks, both `ESMERALDA_PPU_CHECK` runs 0
frames); `tests/translation/run.sh` passed on both; `tests/dist/` catalog
(5,750 rows), fonts (5), songs (530) and tables (4,067 ranges, the NRO's and
the from-ROM build's) passed; `tools/dist/leak-check.py` found 0 bytes with
all five `--fail-on` flags and `--elf`; `tests/route/run-nx.sh` matched all
390 log lines and 12 screenshots in Ryujinx; `tools/check-saves.sh --nro`,
23 passed, 0 failed (before the merge a first run timed out in Ryujinx while
the machine ran other agents' gates; its rerun and the merged run passed);
`tools/evidence/g7.sh` passed every check, its evidence unchanged. Under
Ryujinx the NRO played `tests/qol-w2/tm.replay` (REUSABLE TMs and FORGET
HMs on) and `evo.replay` (NO-TRADE EVOS on) to the host's run logs (60 and
37 lines), pictures and `qol:` lines (`docs/evidence/qol-w2/nx-boot-qol.txt`).
The W2 rows sit after W1's and before W3's rows 9-16 and EVENT TICKETS, so
each wave's page replay keeps its path.

## Wide battles 2 (2026-12-15)

The widescreen battle cases the routes never reach, each played from a test
fixture: `tools/save-fixture.py` edits the menus replay's save (built Pokemon
from pret's tables, a continue warp, flags, items, money), at test time;
no save is committed. `tests/wide-battles2/run.sh` (the `wide-battles2`
group of `tools/perf-gates.sh`) plays each case's replay three times
(trace, wide with `--wide-debug`, `--narrow`) and checks the battle frames
with `tools/check-battle-margins.py` (center 240 = `--narrow`, pillarbox,
wide, undrawn, border, switch); non-battle screens get a black-bars check.
Evidence, wide beside GBA: `docs/evidence/wide-battles2/`
(`tools/evidence/wide-battles2.sh`, `checks.txt` has every number).

| Case | Status | Where |
|---|---|---|
| Move animations with their own background | tested, fixed (patch 0093) | `case-anim.sh`: every background a battle loads (PSYCHIC, NIGHT SHADE, THUNDER, SKY ATTACK, GUILLOTINE, FISSURE...), SURF's wave, HYPER BEAM (fixed, patch 0068) |
| Double battle, the effectiveness icon on the target | tested, works | `case-double.sh`: the icons follow the target cursor (foe, partner, other foe, back) |
| Level-up banner past column 240, in a real battle | tested, works | `case-levelup.sh`: an EXP. SHARE holder never sent in; the banner slides in through the right margin |
| Safari Zone battle | tested, works | `case-safari.sh`: entrance, grass, Safari menu, GO NEAR, BALL, RUN |
| Battle Frontier | tested; Arena and Factory fixed (0094, 0095) | `case-frontier.sh`: Tower, Factory (rental, swap), Pike (four rooms, a double), Arena (judging), Palace, Pyramid (floor, bag), Dome (card, tree) |
| Link-style UI | partner multi battle tested, works; link battles not reachable offline | `case-multi.sh`: Steven at the Space Center, the multi party screens |
| Contests | tested, fixed (0069, 0095) | `case-contest.sh`: Lilycove, five rounds, results, ribbon, back to the lobby; the lobby's paintings |

Bugs found and their causes:
- **Move backgrounds (0093).** `LoadMoveBg` replaces the environment in
  BG3's first screen block; read on past the screen, the margins showed the
  second block drawn with the move's tiles (garbage beside PSYCHIC,
  GUILLOTINE, HYPER FANG). The platform now extends the move's picture:
  wrapping at 256 dots when the block repeats, repeating the shown columns'
  pattern when only those repeat (PSYCHIC), else mirroring the screen's
  edges. New PPU margin kinds `PPU_MARGIN_OWN_WRAP` and
  `PPU_MARGIN_OWN_MIRROR`. boot.log: `scene: battle: move background N,
  BG3 margins ...` (N is pret's `BG_*`).
- **Crashes**, each a read the GBA makes through NULL into its BIOS:
  a double battle as the session's first cry (0066, the same file as
  QoL W3a's), running from a Pokemon with a shadow such as WINGULL (0067),
  HYPER BEAM's eighth orb animation, read from the next table in the ROM
  (0068), leaving a contest's results (0069).
- **Battle Arena (0094).** The referee box, drawn over the message box and
  erased back, left the GBA's border beside the moved one; BG2 shares BG1's
  buffer there and its second block showed the Arena's windows in the right
  margin.
- **Screens still wide (0095).** Screens entered from the field without its
  teardown (contest results and paintings, the Factory's rental and swap
  screens) kept the field's wide view: their sprites showed in the bars.
  Resetting the BGs now ends it.

Left: link battles, which need a link cable or a wireless adapter.

Gates (branch `wide-battles2` merged with QoL W2, W3a, W3b and PT-BR wave 4,
NRO 45dbeef5): `tools/perf-gates.sh` passed all twelve groups on both host
builds (compiled in and from the ROM; menus 65 screenshots equal, saves 32
passed and 0 failed, wide-battles2 84 checks over 39,526 frames);
`tests/translation/run.sh` passed on both; `tests/dist/` catalog (10,185
rows), songs (530), tables (4,067 ranges, from-ROM and NRO builds) and fonts
(5) passed; `tools/dist/leak-check.py` found 0 bytes with all five
`--fail-on` flags and `--elf`; `tests/route/run-nx.sh` matched all 390 log
lines and 12 screenshots in Ryujinx; `tools/check-saves.sh --nro`, 23
passed, 0 failed; `tools/evidence/g7.sh` passed every check (menus 21,021
frames, first-gym 21,664), its evidence unchanged; the evidence script
regenerated `docs/evidence/wide-battles2/` byte for byte after the merge.

## The companion app (built 2026-12-16, shipped 2026-12-18; v1.1 shipped 2026-12-19)

The owner's goal: a page on a phone or tablet on the same Wi-Fi, like the 3DS's
lower screen, served by the running game. Built to `docs/COMPANION.md`'s shape B:
the game thread builds a versioned JSON snapshot at the host frame hook (about
10 Hz, only while a client asked, only when the text changed) into a wait-free
mailbox, and one non-blocking server thread only moves bytes (HTTP/1.1, SSE at
`/api/events`, `/api/state` as the first paint and the polling fallback). No
pret code runs off the game thread.

- **What the owner sees:** OPTION, R, PORT OPTION, COMPANION ON (SEGUNDA TELA);
  the ADDRESS line shows `IP:port` (8765, else 8766-8774) or NO NETWORK; the
  header warns that anyone on the Wi-Fi can watch. The page has Party, Battle
  (it opens by itself in a battle), Where, Trainer and Bag, in English or
  Portuguese as the game is, light and dark, phone and tablet.
- **Decisions (each easy to change, `docs/COMPANION.md` 10):** no PIN, read-only,
  only the console's subnet; OFF by default; icons from RAM, none in the web
  bundle; IVs/EVs and the real Hidden Power type only with SUMMARY IV/EV on, foe
  types and move effectiveness only with EFFECTIVENESS on, an Egg is "Egg"; no QR
  code and no input from the phone in v1 (the owner's decisions of 2026-12-18
  about v1.1 and v2 are below).
- **OFF is the original game:** no thread, no socket, no nifm session (tested:
  no socket, one thread, the same pictures, run log and trace as with it ON).
  The only change a player sees is the PORT page's layout (CANCEL is a scroll
  away). Patches 0270 and 0271.
- **Tests:** `tests/companion/run.sh` (the `companion` group of
  `tools/perf-gates.sh`), `tests/companion/run-nx.sh` under Ryujinx, evidence in
  `docs/evidence/companion/` (`tools/evidence/companion.sh`).
- **Frame cost** and the numbers: `docs/COMPANION.md` 7.
- **Shipped 2026-12-18** (merged into `p1-build` and `main`, fast-forward): every gate
  passes on both host builds (`tools/perf-gates.sh` 15 of 15 on `build/dev` and on
  `build/dev-rom`, the `companion` group 748 checks), `tests/translation/run.sh`,
  `tests/dist/*.py`, the leak check (0 bytes), `tests/route/run-nx.sh` (390 lines, 12
  screenshots), `tools/check-saves.sh --nro` (0 failed), `tools/evidence/g7.sh` and
  `tests/companion/run-nx.sh`, which now also drives the real `curl` binary. Evidence:
  the screenshots of every tab in the four themes, phone and tablet, English and
  Portuguese, field and battle, were checked by eye and one fault was fixed (a long
  name was cut with an ellipsis on the tablet in Portuguese; `.l1` now wraps); the
  frame-cost A/B was run again on the shipped NRO (`docs/COMPANION.md` 7: the frame
  rate did not move, p99 +0.2 ms with the server running, a sample 0.104 ms).
  Four of the companion group's own tests were flaky under the parallel gate run
  and were made robust without weakening what they prove (the 200-connect burst, the
  busy-port scenario, log checks that did not wait for their line, a stdin inherited
  as a socket).
- **Owner's decisions of 2026-12-18** (roadmap, not built; `docs/COMPANION.md` 8 and
  10, items 11 and 12):
  - **v2 will have phone control of the game, and a PIN becomes mandatory when
    control exists.** v1 stays read-only with no PIN.
  - **v1.1 will use the game's own window frame**, read from the owner's ROM at
    runtime: no Nintendo art in the repo, the web bundle or the page's source.
- **First console test (owner, 2026-12-19): the page came up without its style.** The phone's
  Chrome showed the text, unstyled and not live; the log had one `connect path=/` per load and
  nothing else. Not reproducible in Ryujinx (a real Chrome loads everything); the cause that fits
  is the socket driver's budget (`sb_efficiency = 1`: one connection's buffers at a time). Fixed
  2026-12-19 (`docs/COMPANION.md` 3.4): buffers for the 8 sockets the server may have open, the
  server keeps under that number (2 lingering connections, not 16), a test that fails without it,
  real-browser tests on the host build and in Ryujinx, and `accepts=`/`peak_sockets=` in the
  minute's `stats` line. Not verified on a console: the owner's next test is the proof.
- **v1.1, shipped 2026-12-19** (`docs/COMPANION.md` 1.2, 8 and 10 items 13 to 19). The page wears the
  game's own window frame (read from the owner's ROM at runtime, a blob image in the page: no Nintendo art in the
  repo, the bundle or the page's source), front pictures (party, battle), 24 px item icons and the trainer's
  picture, all from RAM with `no-store`; the IVs/EVs hexagon (only with SUMMARY IV/EV on, never the foe's) and
  the PokeNav's contest condition graph (a pentagon in the game: five corners and the sparkles); the Area strip
  under Where (only species the Pokedex has seen); stat stages in battle (held until the game's next question);
  a client-side trail of the last six places; the trainer card's tier colour and stars; and a QR code of the
  address in the host overlay (the PORT page's cursor on COMPANION; patch 0272, Nayuki's generator, MIT).
  Nothing of the plan was dropped. The snapshot limit is 12 KiB. A sample costs p50 0.12 ms (v1: 0.10); the
  frame rate did not move and G2's p99 holds (17.0-17.1 ms with the server on). Gates on the merged tree: see below.
  Evidence: the committed screenshots are taken with `?art=off` (placeholders and the page's own bevel, so the
  repo holds none of the game's art); the same ones with the art are in the owner's private folder
  a private folder of the owner's outside the repo. One fault found by the real game and fixed: seven
  species keep a two-frame still picture (the first frame is decoded now).
  Gates (2026-12-19, merged tree, NRO 876e2e9b): `tools/perf-gates.sh` 15 of 15 on `build/dev` and `build/dev-rom`
  (the `companion` group 897 checks), `tests/translation/run.sh` on both, `tests/dist` (catalog 14,709 rows,
  fonts 5, songs 530, tables 4,067 ranges), the leak check 0 bytes, `tests/route/run-nx.sh` (390 lines, 12
  screenshots), `tools/check-saves.sh --nro` 0 failed, `tools/evidence/g7.sh`, and `tests/companion/run-nx.sh`
  (58 checks: the NRO serves the host build's bytes for every picture; a real Chrome loads the page).
  Test harness fixes found on the way: the Ryujinx run read the previous run's log folder when started right after
  another; the hold-3 comparison tripped on a one-second difference of the play clock.
- **Companion v2.0 shipped 2026-12-20** (`main` and `p1-build` at `74d430d`, SD NRO sha1 `d487d241c7c46ce281cf8e76a3bf9f9bf3f021f1`; phone control of the battle menus behind a PIN, and the Hoenn map; `docs/COMPANION.md` 11.15; the design is below).
  What the owner sees: PORT page (R in OPTION): PHONE CONTROL (CONTROLE REMOTO), OFF by default, with a PIN of six digits made by the console and a NEW PIN row; on the phone the Battle tab offers "Play from the phone" (the PIN box), and once paired a touch menu: FIGHT, BAG and POKeMON (those two only open the console's menu), RUN (a second tap), the four moves with type, PP and effectiveness, the target in a double battle, Back; a sixth tab, Map, draws Hoenn from the game's own tables (read from the owner's ROM at runtime, no art in the repo) with the player's dot, the towns that can be flown to, pinch and pan. Control OFF is v1.1 byte for byte.
  Gates (2026-12-20, NRO `d487d241`): `tools/perf-gates.sh` 15 of 15 on `build/dev` and `build/dev-rom` (the `companion` group 1,303 checks, 0 failed, with `layout`: 1,064 cases, 0 problems, and both controls failing as they must), `tests/translation/run.sh` on both, `tests/dist` (catalog 14,709, fonts 5, songs 530, tables 4,067 ranges), the leak check 0 bytes, `tests/route/run-nx.sh` (390 lines, 12 screenshots), `tools/check-saves.sh --nro` 0 failed, `tools/evidence/g7.sh` (border 17764/17764, switch 299/299), `tests/companion/run-nx.sh` (92 checks, 0 failed: a battle won from HTTP in the NRO at 59.727 fps, p99 16.767 ms; the host's key stream as buttons ends in the host's snapshot), `page-test.mjs` 142, `map-test.mjs` 38, `contrast.py`. Frame cost (A/B, 11.15.5): control OFF costs what v1.1 did; with a phone paired the p99 of dt is +0.13 ms (idle) and +0.30 ms (ten commands a second) over v1.1's, under G2's 17.5 ms, and `companion_ms` p99 is 0.84 to 1.04 ms against a budget of 0.45 (Ryujinx; not isolated, the console's `frames.csv` decides). Bundle 221,086 bytes (limit now 224 KiB).
  **Cut or deferred (11.15.3):** an A button on the phone, the party menu (switching), route names on the map (v2.1); the local area map (v2.2); HMAC-signed requests (the PIN and token cross the Wi-Fi in clear); phone commands during G2's key script.
  **Left for the owner:** the OLED test of `docs/COMPANION.md` 9.1 (pairing, a battle from the phone, a double battle, FUGIR's second tap, the Map tab, HOME with a command in flight, NEW PIN). Turn PHONE CONTROL OFF on a Wi-Fi that is not yours alone.
- **v2 designed (2026-12-19, branch `companion-v2`, `docs/COMPANION.md` section 11); the text below is the design as it stood, built as the entry above says.**
  The owner asked for the 3DS's second screen on the phone ("use the attacks straight from the companion") and for a map.
  What the design settles and the prototype proved by running it on the host build:
  - **Input path: the phone's command becomes synthetic A, B and D-pad presses through the port's input layer** (a new
    `input_synthetic()`, added after the button remap, masked to A, B and the D-pad), pressed by the game thread at the
    host frame hook, one tap at a time, closed loop on pret's own cursor variables, only while pret's controller stands at
    `HandleInputChooseAction`, `HandleInputChooseMove` or `HandleInputChooseTarget` and the command named that question (`q`,
    once: `n`, within 1.5 s). No pret patch, no pret rule re-implemented (the other option, calling the controller directly, needs both).
    Proof: a wild battle and a double battle (target choice, B at the target and at the partner's menu) won from HTTP;
    the HTTP run's key log replayed as plain button presses gives the same keys, snapshots, trace and outcome frame for
    frame (the GBA's RNG advances every frame, so a phone's timing changes the luck exactly as a thumb's does).
  - **PIN, mandatory for any input route, a separate toggle (PHONE CONTROL, OFF by default):** 6 digits made by the console,
    shown only on the PORT page, stored in `settings.txt` (never the save); one `POST /api/pair` gives a 128-bit token for a
    header; five wrong PINs lock an address for 30 s (doubling), ten from anyone in 10 minutes stop pairing for 15, thirty turn
    control off; tokens live 2 h idle, 12 h, RAM only. Read-only stays as v1.1, no PIN. With control OFF the route table, the
    snapshot and the original game's gates are the old ones.
  - **Scope v2.0:** FIGHT, RUN (asks twice), the move menu (type, PP, effectiveness icon when that QoL is on), the target
    choice in doubles; BAG and POKEMON only open the console's menu; text that waits for A, the item and party lists and the
    Safari, Wally, link and recorded battles stay on the console. **The Hoenn map** on the phone from the game's own tables
    (read from the owner's ROM at runtime: no Nintendo art in the repo), the player's icon, the towns and landmarks the game marks,
    pan and zoom; rendered through the server and looked at. **The local area map is v2.2**, with a fog of war (it would
    show the whole map, which the player has not seen), after the zoom-out.
  - **Phases:** P0 scaffolding, P1 the settings and the PIN's rows (patches 0273, 0274), P2 auth and POST, P3 the executor, P5
    the map (platform, any time after P0), P4 the phone UI, P5b the map page (P4 and P5b after the layout merge), P6 the
    console (Ryujinx under the lock, the frame A/B, the owner's OLED script); each ends in a gate (`docs/COMPANION.md` 11.12).
  - **Open for the owner (11.13, each with a recommendation):** plain PIN over HTTP or signed requests; the PIN in plain text
    in `settings.txt`; BAG and POKEMON as open-on-the-console buttons; no A button on the phone in v2.0; names of every
    place on the map in v2.1; the local map in v2.2.
- **Layout for every screen shape, shipped 2026-12-19** (`docs/COMPANION.md` 1.3 and 6.1). The owner's first working OLED test of v1.1:
  the page "did not look good on my Galaxy S23 Ultra" (Chrome). The page had been drawn at 390 px and looked at at 390 and 820. A check
  now loads it at 28 screen shapes (the S23 at its two display sizes, portrait and landscape, toolbars shown and hidden, and at Android's
  largest font size; a small Android phone; two iPhones; a foldable's two screens; three tablets; a desktop), every tab, in the field and in
  a battle, in English and in Portuguese: 448 cases, **244 failed on v1.1 and none fails now**; the same check fails on v1.1's page in all 176
  S23 cases (a step of the `companion` group, so it cannot go blind). What the S23 had: the game's pictures at 5.625 device pixels per game
  pixel (uneven), the window frame and the item icons at 2.8125; on its side with Chrome's toolbar shown, two of the five tabs off the screen
  (unreachable); at the largest font size, names and chips cut. What changed: a layout system (fluid type and spacing, `env()` safe areas,
  `dvh`, the game's art snapped to whole device pixels, a bar or a rail for the tabs and one pane or two named once, container queries,
  44 px targets), the page's own icon, and a refused path named in the log. Evidence: `docs/evidence/companion/` regenerated (`?art=off`) with
  `s23-*` and `s23l-*` and the S23 before and after; every screenshot looked at. Gates (2026-12-19, tree on `13d607f`, NRO 7e10ed43): `tools/perf-gates.sh` 15 of 15 on `build/dev` and `build/dev-rom` (the `companion` group 907 checks, 0 failed, with `layout`: 448 cases, 0 with a problem, and its control: the page of v1.1 fails 176 of 176), `tests/translation/run.sh` on both, `tests/dist` (catalog 14,709 rows, fonts 5, songs 530, tables 4,067 ranges on `build/dev-rom` and the NRO's build), the leak check 0 bytes, `tests/route/run-nx.sh` (390 lines, 12 screenshots), `tools/check-saves.sh --nro` 0 failed, `tools/evidence/g7.sh` (border 17764/17764, switch 299/299), `tests/companion/run-nx.sh` (58 checks, 0 failed).
  **Not established:** what the S23's Chrome asked for in the three `reject ... reason=path` lines of the owner's 2026-12-19 `boot.log`
  (headless Chrome asks for nothing but the page's own requests; the phone was in use). The log line names the path from now on.
- **Left for the owner:** the OLED test again with the fixed NRO (`docs/COMPANION.md` 9, with the v1.1 steps 2b and the layout step 2c
  (the S23 in portrait and on its side, toolbar shown and hidden, largest font size): HOME, sleep,
  Wi-Fi off and on are unverified on a console; every transition is a
  `companion:` line in `boot.log`). v2.0 (phone control behind a
  PIN, the Hoenn map) shipped on 2026-12-20; the Pokedex browser is later.

## PT-BR wave 4 complete (2026-12-16)

The last 45,410 source words (3,681 strings) are translated or kept on
purpose, so the catalog covers 170,504 of 170,504 words (100%).

| Area | Strings | Words |
|---|---:|---:|
| TV shows, interviews, Secret Base Secrets, Gabby and Ty | 382 | 9,064 |
| Battle Tower apprentices | 288 | 9,371 |
| Battle Tower lobby, battle rooms, partner candidates | 456 | 5,718 |
| Battle Pyramid and Battle Pike | 305 | 4,559 |
| Battle Palace, Arena, Dome, Factory and the Frontier Brains | 483 | 6,640 |
| Battle Frontier lounges, gates, outside areas, move tutors | 300 | 6,496 |
| Decorations, Exchange Service Corner, credits | 355 | 2,168 |
| Easy Chat words | 999 | 1,154 |

Kept in English: 113 credits lines (240 words), the people's and
organizations' names. The three Union Room dot animations stay as pret wrote
them. Patches 0164 (decorations and credits) and 0165 (Easy Chat) give those
headers their overlay tables; everything else is in asm labels.
The previous agent's note that the extractor "returned zero pending records
with the apprentice, TV and Frontier selectors" had one cause: the selectors
are `file=GLOB` on the path under pret (`file=data/text/tv.inc`) or
`keys=@FILE`, and a `key=` glob does not match a path.

Known limits: native-speaker review is open. The Easy Chat picker listed
words and the by-letter groups in the English order its tables compile in,
so a Portuguese word sat under its English initial; patch 0262 (2026-12-16)
orders both by the Portuguese text, ignoring case and accents.

Gates (branch `ptbr-wave4-int`, NRO 348cef58e69e): `tools/perf-gates.sh`
passed all thirteen groups on both host builds (compiled in and from the ROM);
`tests/translation/run.sh` passed on both; `tests/dist/` catalog (14,709
rows), songs (530), tables (4,067 ranges, from-ROM and NRO builds) and fonts
(5) passed; `tools/dist/leak-check.py` found 0 bytes with all five
`--fail-on` flags and `--elf`; `tests/route/run-nx.sh` matched all 390 log
lines and 12 screenshots in Ryujinx; `tools/check-saves.sh --nro`, 0 failed;
`tools/evidence/g7.sh` passed every check, its evidence unchanged.

### The Easy Chat picker's order (2026-12-16)

Patch 0262 (branch `easychat-sort`) orders the picker's by-letter lists and the
words of each group by the Portuguese text when LANGUAGE is PORTUGUÊS, ignoring
case and accents (`Ç` as C, `Ã` as A); English is pret's. `docs/TRANSLATION.md`
section 10 has the rules. The new gate `easychat-sort` (`tests/easychat-sort/run.sh`)
compares the IDs the game writes for all 27 letters and 21 groups with
`tools/translation/easychat_order.py`, which orders pret's tables and the catalog
independently: 1,708 words, 953 under another letter in Portuguese, the English
lists equal to before, and the profile word saved by its ID in both. Pictures:
`docs/evidence/easychat-sort/` (`tools/evidence/easychat-sort.sh`).

Gates (NRO cf3696e229b5): `tools/perf-gates.sh` passed all fourteen groups on
`build/dev` and `build/dev-rom`; `tests/translation/run.sh` passed on both (the
Portuguese first-gym route at frame 185,911, the menus route at 93,087);
`tests/dist` catalog (14,709 rows), songs (530), fonts (5) and tables (4,067
ranges, from-ROM and NRO builds) passed; `tools/dist/leak-check.py` found 0
bytes with all five `--fail-on` flags and `--elf`; `tests/route/run-nx.sh`
matched all 390 log lines and 12 screenshots in Ryujinx; `tools/check-saves.sh
--nro`, 23 passed, 0 failed; `tools/evidence/g7.sh` passed every check, its
evidence unchanged.

## Still open

- **QoL:** which features to add.

## Later (only after everything above, or when the owner asks)

- **Map zoom-out in the PokeDaisy style:** a wider view of the overworld.
  The reference still needs to be studied when this starts. **Queued (owner, 2026-12-19) after the companion layout and
  companion v2.** The companion's local area map (v2.2, `docs/COMPANION.md` 11.8.5) waits for it: its fog of war follows
  the camera.
- **The companion app on the LAN** (owner, 2026-12-15): built 2026-12-16 and shipped
  2026-12-18, v1 ("The companion app" above). Left: the owner's OLED test, then the
  v1.1 and v2 items there (the owner decided on 2026-12-18 that v2 will have phone
  control behind a mandatory PIN and v1.1 the game's own window frame). v2 (the map and
  phone control) was designed and proved on 2026-12-19: next after the layout, `docs/COMPANION.md` 11.
