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
| **B. Features** | 1. Widescreen battles (done 2026-12-14; the level-up box and banner tested and fixed on 2026-12-15, below; still untested: double, Frontier and Safari battles, move animations with their own background). 2. Controls (done 2026-12-14, see below). 3. QoL W1, with L/R bag pockets. 4. Music at normal speed whatever the game speed (done 2026-12-15, "Music at every speed" below). 5. QoL W2. 6. QoL W3. 7. The map zoom-out, last. |
| **C. Translation** | Waves 1 to 3 of `docs/TRANSLATION.md` are done (2026-12-14, branch `w11-ptbr-waves`): 43,300 words, 25% of the text, and patches 0111 to 0118 for natural Portuguese behind `PortLanguageIsPtBr()`. Patches 0150–0153 add the runtime LANGUAGE setting and the catalog overlay. A native speaker's review comes next, then the art with English words (type chips, `Lv`/`HP`), then wave 4 (127,000 words, after the release or when the owner asks). D3 verified all 5,750 catalog pairs against both host builds. |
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

**Where:** OPTION now shows a small L/R arrow on the first page. L or R
switches between the game and PORT OPTION. With BUTTON MODE L=A, L still
acts as A and R switches pages. B or A on CANCEL leaves either page. Each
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
# esmeralda-nx settings: the OPTION menu, page 2 (L or R). The save is not here.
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
and the visible value (1–8) in the file. The port page now fills the
seven available rows. QoL W1 will need another page or a submenu.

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
on in gdb), the move-learn and nickname YES/NO boxes (BG0, no wrap). Still
untested: double, link, Frontier and Safari battles, and move animations
with their own background beyond the route's.

Gates (NRO rev a2df6bd965): `tools/perf-gates.sh` passed all six groups on
both host builds (compiled in and from the ROM); `tests/translation/run.sh`
passed on both; `tools/dist/leak-check.py` found 0 bytes with all four
`--fail-on` flags, also with `--elf`; `tests/route/run-nx.sh` matched all
390 log lines and 12 screenshots in Ryujinx, 0 LZ77 warnings and 13
level-up boxes logged; `tools/check-saves.sh --nro`, 0 failed;
`tools/evidence/g7.sh` passed every check on both replays, its evidence
unchanged.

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
plays and the waits above follow it. The port page has no free row (QoL W1
needs another page). If the owner wants the old fast-forward back (silent,
no waits), it would be one row on that new page.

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
eight. G2 at 8× in Ryujinx, handheld, interleaved with the NRO before
(`g2-8x-ab.txt`, the clean runs' medians): 0.538 ms of work per game frame
(m4a 0.007 ms, mix 0.029 ms), 4.3 ms of each 16.7 ms display frame, at
7.93×. The NRO before: 1.101 ms (m4a 0.053 ms, mix 0.306 ms), 8.8 ms of
each display frame, at 7.90×. It mixed every frame and dropped what the
device could not take. At 1× G2 passed (`g2-1x.txt`): 59.694 fps, p99
17.169 ms, mean work 0.738 ms (m4a 0.053 ms, mix 0.245 ms), the trace the
same as the host's. Three earlier attempts failed while other agents' gates
loaded the host (54.9 to 58.9 fps, `g2-1x-failed-attempts.txt`). The NRO's
`boot.log` has the seven `audio: tempo locked` lines (`nx-boot-8x.txt`).

**Gates** (NRO rev 4dba742513): `tools/perf-gates.sh` passed all six groups
on both host builds; `tests/translation/run.sh` passed on both;
`tests/dist/songs.py` verified 530 songs, and `fonts.py`, `catalog.py` and
`tables.py` passed; `tools/dist/leak-check.py` found 0 bytes with all
five `--fail-on` flags and `--elf`; `tests/route/run-nx.sh` matched all 390
log lines and 12 screenshots; `tools/check-saves.sh --nro`, 0 failed.

## Still open

- **QoL:** which features to add.

## Later (only after everything above, or when the owner asks)

- **Map zoom-out in the PokeDaisy style:** a wider view of the overworld.
  The reference still needs to be studied when this starts.
