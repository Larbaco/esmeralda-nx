# Next work: the queue, then the goals in detail

The owner set these goals on 2026-12-13 and 2026-12-14. On 2026-12-14 they
asked for the queue to be ordered as judged best; that queue follows. The
goals' details and the owner's decisions are further down. The settings
base and the Switch profiles are built.

## The queue (2026-12-14)

The owner's main goal is a public release (`docs/DISTRIBUTION.md`), so the
distribution phases are the critical path. Features run beside them on a
second track, and translation text on a third, because it touches only
catalog files. At most two code agents run at once, plus the translation
agent. Each code track merges on its own, with the usual gates. Ryujinx is
used by one agent at a time.

| Track | Order |
|---|---|
| **A. Distribution** (critical path) | 1. D0+D1, the binary assets from the ROM (done 2026-12-14; the five Latin fonts with ã/õ are still compiled in, `platform/dist/own_assets.txt`). 2. D2, the songs from the ROM (done 2026-12-14, 530 sequences, 587,068 matching bytes removed, 1,126,181 matching bytes remain). 3. D3, the English text from the ROM beneath the existing runtime LANGUAGE overlay. 4. D4, the owner's decision on the remaining tables. 5. D5, the release: an original icon, a public repo, the tag workflow, and the first public preview. |
| **B. Features** | 1. Widescreen battles (done 2026-12-14; untested: double, Frontier and Safari battles, move animations with their own background, the level-up banner past column 240). 2. Controls: ZL/ZR speed 1–8× with the overlay and sound off above 2×; X map and Y bag; remapping with reset; the page-2 hint on OPTION page 1; a QUIT GAME entry in the START menu (below). 3. QoL W1, with L/R bag pockets. 4. Music at normal speed whatever the game speed (after controls, so fast-forward has sound). 5. QoL W2. 6. QoL W3. 7. The map zoom-out, last. |
| **C. Translation** | Waves 1 to 3 of `docs/TRANSLATION.md` are done (2026-12-14, branch `w11-ptbr-waves`): 43,300 words, 25% of the text, and patches 0111 to 0118 for natural Portuguese behind `PortLanguageIsPtBr()`. Patches 0150–0153 add the runtime LANGUAGE setting and the catalog overlay. A native speaker's review comes next, then the art with English words (type chips, `Lv`/`HP`), then wave 4 (127,000 words, after the release or when the owner asks). The catalog survives D3's change of how it is applied. |
| **Owner** | Test on the OLED: profiles, the forwarder, and the `boot.log` `profile:` lines read over FTP. Before D5: the icon idea, and whether to make this repo public or create a release repo. At D4: the tables decision. |

Why this order:
- **Before the release:** D3 still has to source English text and the five
  Latin fonts from the ROM, then apply the Portuguese overlay and glyphs.
  Controls come before QoL because QoL W1 adds options to the same OPTION page and the bag shortcut
  shares the bag code.
- **Music after controls:** the sound-off-above-2× rule makes fast-forward
  usable meanwhile.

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
  - Speeds below 1× exist only when an option in the menu turns them on.
- **Map (X):** opens only once the player has the map; before that X does
  nothing.
- **Bag (Y):** opens from anywhere. What "anywhere" means in battles,
  cutscenes and other menus is still to be worked out with the owner.
- **Remapping:** every button can be remapped, including the port's
  ZL/ZR/X/Y, and an option resets all of them to the defaults.
- **Speed range:** steps from 1× to 8× (step size is the "speed step"
  option, 1× by default). Speeds below 1× are left out for now.
- **Sound above 2×:** off. Later: a fix that keeps the music at its normal
  speed whatever the game speed is.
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

**Where:** the game's OPTION menu has a second page, PORT OPTION. **L or R
turns the page** and turns it back. A row past FRAME was the other way in;
it would move CANCEL and change the first page, which must stay the game's.
L and R do nothing in the original menu, so the first page keeps its six
options, CANCEL, positions, keys and pixels (the menus replay's screenshots
are unchanged). The first page shows no hint, for the same reason; the port
page's header says `L/R: PAGE`. With BUTTON MODE L=A, L is A, as everywhere
in the game, and R turns the page. B, or A on CANCEL, leaves from either
page. Each page keeps its own cursor.

| Page 2 row | Values | Takes effect |
|---|---|---|
| SCREEN | WIDE (default), GBA | at once: the next frame is 284 or 240 wide (`--narrow` is GBA for one run) |
| FILTER | SHARP (default), NEAREST | at once; Switch only, drawn faded and skipped by the cursor elsewhere (`--filter` for one run) |
| LANGUAGE | ENGLISH (default), PORTUGUÊS | immediately on redraw, saved as `language=en` or `language=pt-BR` |

Screenshots: `docs/evidence/settings/`: both pages in the NRO under
Ryujinx (`nx-option-game.png`, `nx-option-port.png`,
`nx-option-port-changed.png`), the port page on Linux with FILTER faded
(`host-option-port-changed.png`), the field after each change, and a
restart that loaded SCREEN = GBA and NEAREST from the SD
(`nx-restart-screen.png`, 240 x 160 at 4.5x); `runs.txt` has the runs.

**The file:** `settings.txt`, in `sdmc:/switch/esmeralda-nx/` on the Switch
and beside the executable elsewhere, or `--settings PATH`. Text, one setting
a line, the value by name:

```
# esmeralda-nx settings: the OPTION menu, page 2 (L or R). The save is not here.
screen=gba
filter=sharp
language=pt-BR
```

A missing file, a missing key, a value it does not know (`screen=banana`),
binary bytes or a file over 16 KiB give the default. A write keeps every
line that is not one of its settings, comments and keys from a newer build
included, and is the save's write (`host_file_replace`: a temporary, then
remove, then rename; a crash leaves a whole file). The file is written when
a setting changes, never in the save. A replay starts from the defaults in
its output folder, and a `--headless` run keeps the defaults and writes
nothing, unless `--settings` names a file: test runs never read a player's
file.

**The code:**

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

**Adding a setting** is three rows, here the speed step (1x to 8x):

```c
// include/platform/port_settings.h (patch 0100): its number and values
    PORT_SETTING_SPEED_STEP,          // before PORT_SETTING_COUNT
enum { PORT_SPEED_STEP_1, PORT_SPEED_STEP_2, PORT_SPEED_STEP_4, PORT_SPEED_STEP_COUNT };

// platform/settings.c: its key and value names, read where it is used
static const char *const kSpeedStepNames[PORT_SPEED_STEP_COUNT] = {"1", "2", "4"};
    [PORT_SETTING_SPEED_STEP] = {"speed_step", kSpeedStepNames, PORT_SPEED_STEP_COUNT, true, NULL},

// src/option_menu.c (patch 0101): its row on the port page
    {PORT_SETTING_SPEED_STEP, sText_SpeedStep, {...}},
```

The ZL/ZR code then reads `PlatformSettingGet(PORT_SETTING_SPEED_STEP)`.
The port page draws two values a row, as the game's ON/OFF rows; a row of
three (TEXT SPEED's layout) or of more (FRAME's `TYPE n`) adds that drawing
to `DrawPortOptionValues`. A setting with no menu row (a remapped button
until remapping has its screen) needs only the first two. A QoL toggle the
game reads is the same three rows, `PlatformSettingGet` at the place it
changes the game.

## Queued fixes

- **QUIT GAME in the START menu** (owner, 2026-12-14). It sits in track B,
  step 2, because it touches the same menus.
  - It is a START menu entry with a YES/NO confirmation: "Quit the game?
    Progress since your last save will be lost." YES leaves cleanly to the
    loader: the threads closed, the log flushed, `exit: done`.
  - Today the owner closes from HOME, which kills the process, so the log's
    last lines are lost.
  - It goes after the original entries, so `menus.replay`'s cursor indexes
    stay valid.

- **Page 1 of OPTION shows that page 2 exists** (owner, 2026-12-14, not
  urgent). Use a small icon, for example an "L/R" or arrow glyph in the
  header, instead of text. This changes page 1's pixels, so the menus
  replay's OPTION screenshots are regenerated on purpose. It is done with
  step 2 (controls), which adds port options anyway.

## Still open

- **QoL:** which features to add.

## Later (only after everything above, or when the owner asks)

- **Map zoom-out in the PokeDaisy style:** a wider view of the overworld.
  The reference still needs to be studied when this starts.
