# Features

What the port adds to the game, by feature. Every row of the QOL page is OFF
by default, and OFF is the original game: the route, menus and save gates
play the same game with every toggle off. Settings live in `settings.txt`,
never in the save, so a save still moves to mGBA and back (G4). The companion
app has its own document, `docs/COMPANION.md`.

Each action logs a `qol:` line (stderr on the host, `boot.log` on the Switch),
and each change of a setting logs `scene: KEY=VALUE`. The names below are the
English labels; the Portuguese label is in the QOL table.

## The settings base

OPTION has three pages. R turns to the next page (the game's, PORT OPTION,
QOL, and round again) and L to the one before. With BUTTON MODE L=A, L still
acts as A and R turns the pages. B or A on CANCEL leaves any page. Each page
keeps its own cursor.

| PORT page row | Values | Takes effect |
|---|---|---|
| SCREEN | WIDE (default), GBA | at once: the next frame is 284 or 240 wide (`--narrow` is GBA for one run) |
| FILTER | SHARP (default), NEAREST | at once; Switch only, drawn faded and skipped by the cursor elsewhere (`--filter` for one run) |
| LANGUAGE | ENGLISH (default), PORTUGUÊS | at once, saved as `language=en` or `language=pt-BR` |
| SPEED STEP | 1× (default) to 8× | the increment of the next ZL or ZR press |
| REMAP BUTTONS | A opens the swap screen | choose two physical buttons with LEFT/RIGHT, move between rows with UP/DOWN, A on SWAP exchanges the two displayed actions, B goes back |
| RESET BUTTONS | A restores all 14 assignments | keeps the other settings |
| COMPANION | OFF (default), ON | starts or stops the LAN companion app at once |
| ADDRESS | shown only | `192.168.1.5:8765`, STARTING or NO NETWORK; the cursor skips it |
| PHONE CONTROL, PIN, NEW PIN | OFF (default), ON | `docs/COMPANION.md`, "Phone control" |

The PORT page has 12 rows and scrolls in a window of seven, like the QOL page.

**The file.** `settings.txt` is in `sdmc:/switch/esmeralda-nx/` on the Switch
and beside the executable elsewhere, or `--settings PATH`. Text, one setting a
line, the value by name:

```
screen=gba
language=pt-BR
speed_step=1
bind_x=y
bind_y=x
```

Here X and Y are swapped. Each `bind_<button>` names the action by its
default button: `a b select start right left up down r l x y zl zr`. The left
stick shares the D-pad's assignments. A missing binding keeps its original
action. If a hand edit gives two buttons the same action, all bindings fall
back to the defaults so navigation and reset stay reachable.

A missing file, a missing key, a value it does not know (`screen=banana`),
binary bytes or a file over 16 KiB give the default. A write keeps every line
that is not one of its settings (comments and keys from a newer build
included) and survives an interruption, like the save (`host_file_replace`: a
temporary, then remove, then rename; `host_file_recover` finishes the rename at
the next start). The file is written when a setting changes. A replay
starts from the defaults in its output folder, and a `--headless` run keeps
the defaults and writes nothing unless `--settings` names a file: test runs
never read a player's file.

**Code.**
- `include/platform/port_settings.h` (patch 0100): the settings and their
  values as numbers, value 0 the default and the original game, and the calls
  the game makes (`PlatformSettingGet`, `PlatformSettingSet`).
- `platform/settings.c`: one table row per setting (key, value names, whether
  the host uses it, what changes at once), the file, and the command-line
  values that last one run. SPEED STEP stores an index (0 to 7) and shows 1 to 8.
- `src/option_menu.c` (patches 0101, 0190, 0193, 0271): one row per setting,
  with its name and values in the game's charmap.
- Replays read settings: `setting:PORT_SETTING_SCREEN=PORT_SCREEN_GBA`, and
  the fact `wide` (frames 284 wide).
- `tests/settings/run.sh` (the `settings` gate): the pages, the file, a
  restart, a missing or corrupt file, an interrupted write, the QUIT prompt,
  all 91 two-button swaps, reset, held triggers and limits, and the sound at
  2×, 3× and 2× (must equal the 1× sound sample for sample). The PORT page's
  pictures in `docs/evidence/settings/` (`host-port-*.png`) are compared.

### Adding a setting

A QoL toggle (or any port setting) is one number, a row in each of three
tables, and the place it acts:

1. `include/platform/port_settings.h`: a `PORT_SETTING_*` before `PORT_BIND_A`.
   The 14 bindings stay last, because `PORT_BUTTON_COUNT` is counted from
   them. Value 0 is the default and the original game; a toggle uses
   `PORT_QOL_OFF` and `PORT_QOL_ON`, other values get their own enum.
2. `platform/settings.c`: its row in `kSettings`, the key and the value names
   in `settings.txt`, value 0 first. A toggle is `QOL(ID, "name")`: key
   `qol_name`, values `off` and `on`.
3. `src/option_menu.c`: a row of `sQolOptionRows`: the setting, its English
   and Portuguese labels (92 dots at most; measure with
   `tools/translation/textlib.py`), and its values. A toggle is
   `QOL_TOGGLE(PORT_SETTING_QOL_X, sText_QolX)` with `sText_QolXPt` beside it.
   A setting with more than two values shows the one in effect and names them
   in both languages (`sQolBarSpeeds`). Seven rows show and the page scrolls.
4. Where it acts: `PlatformSettingGet(PORT_SETTING_*)` under
   `#ifdef PLATFORM_NATIVE`, and `PlatformQolEvent("what, %d", n)` each time
   it fires (`platform/qol.c`).
5. New text goes only in the port's own sources (`OWN` in
   `tools/dist/romtext.py`: `option_menu.c`, `start_menu.c`, `port_qol.c`, `port_qol_w3b.c`; text in
   another file needs its name there), never as a literal equal to a ROM string: the leak check fails on one.
   Point at the game's symbol instead.
6. A test in `tests/qol*/run.sh`: a replay that branches on
   `setting:PORT_SETTING_*`, asserts the change played off and on, and the
   `qol:` line in the log.

New rows go after the earlier ones and before the bindings, so each wave's
page replay keeps its path.

## Controls

- ZR adds one speed step and ZL subtracts one; holding either makes a single
  change. The result is clamped to 1× to 8×. Every launch starts at 1×; the
  speed is not kept. Above 1× the host draws the multiplier in the top-left
  corner, outside the GBA frame. Speeds below 1× are not offered.
- X opens the field's Hoenn region map once the player has the PokéNav
  (`FLAG_SYS_POKENAV_GET`); before that X does nothing. Y opens the field bag.
  Both return directly to the field. Both need normal player control at a
  point where START works. Scripts, fades, battles, other menus, forced
  movement, link and Union Room, Safari, Battle Pike, Pyramid and the partner
  room are excluded.
- Every button can be remapped, including the port's ZL/ZR/X/Y. The host
  keyboard uses C/V for X/Y and Q/O for ZL/ZR.
- START lists QUIT GAME after EXIT from the first frame it opens, in one
  window 10 tiles wide in both languages ("SAIR DO JOGO" needs 66 dots after
  the cursor). UP from the first entry selects it. The ninth entry fits by
  dropping the vertical padding. The prompt "Quit the game? Progress since
  your last save will be lost." defaults to NO. YES exits through the normal
  shutdown path with no automatic save. boot.log: `scene: start menu: N
  entries, 10 tiles wide`.
- With the speed above 1× the game's sound keeps its tempo (next section).

## Sound at every speed

The music, cries and sound effects keep the GBA's tempo and pitch at every
speed from 1× to 8× (patch 0180).

At speed N the game runs N frames for each one shown. The sound engine runs in
the first of each N: the V-Count handler's `m4aSoundVSync`, the V-Blank
handler's `m4aSoundMain` and the frame's mix (`PlatformSoundEngineRuns`, the
sound clock in `platform/frame.c`). It therefore runs 59.7275 times a second
of real time whatever the speed. A sound the game starts in a frame without
the engine starts at the next engine frame; two starts on the same player in
one group of N leave the later one, as on the GBA when both land in one
frame. A speed change starts a new group at once and logs `audio: tempo
locked at speed Nx at frame F`. At 1× every frame runs the engine, byte for
byte as before.

The game waits on its sounds in two ways, and each follows the sound it
waits on:

- **Real time:** a cry (`IsCryPlaying`), a sound effect (`IsSEPlaying`,
  battle animations' `waitsound`) or a fanfare. The fanfare counters
  (`Task_Fanfare`, `WaitFanfare`) and the battle animations' and health
  boxes' caps on a sound effect (90 and 30 frames) count engine frames.
  Fast-forward slows to real time during these waits, as the GBA waits for
  the sound to end. A run above 1× therefore takes more game frames than at
  1×, and what depends on the frame count, such as the random numbers,
  differs. The first-gym route at 8× takes 53% more game frames than at 1×.
- **Game frames:** a music fade. Frames without the engine still step the
  players' fades (`m4aSoundFadesOnly`), so a warp that waits for its music to
  fade out takes as many game frames as at 1×.

The alternative, waits in game frames with the music in real time, needs a
second sound engine (one at the game's pace, one heard) and cuts fanfares
short. It is not built; one QOL row could turn the old silent fast-forward
back on if the owner asks.

## The QOL page

OPTION's third page (MELHORIAS in Portuguese). Seven rows show; the page
scrolls with arrows at its right edge. Grouped by subject here,
not in page order (`sQolOptionRows` has that); the `settings.txt` key is `qol_` plus the name in the second column.

### Interface and text

| Row (Portuguese) | Key | What ON does, and its limits |
|---|---|---|
| L/R BAG POCKET (L/R NA MOCHILA) | `bag_pockets_lr` | L and R turn the bag's pocket as LEFT and RIGHT do (Items, Poké Balls, TMs & HMs, Berries, Key Items). With BUTTON MODE L=A, L stays A and only R turns. The keys are actions, so they follow the remapping |
| EFFECTIVENESS (EFICÁCIA) | `move_effectiveness` | an icon after each move name in the battle's move menu: green ▲ super effective (2× and 4×), red ▼ not very effective, grey dot neutral, dark ✕ no effect, a yellow burst for a status move (power 0). 7 dots wide, 5 when the name leaves no room (26 of 355 English names); colors written into colors 7 to 10 of the move windows' palette (patch 0192). Reads the target's two types and the type chart as `Cmd_typecalc` walks it (FORESIGHT included), never an ability. HIDDEN POWER uses its real type from the IVs, WEATHER BALL the weather's. Moves whose damage the chart does not scale (SEISMIC TOSS, SONICBOOM, SUPER FANG, one-hit KOs, COUNTER) show only ✕ or the dot. In doubles it measures against the battler A would aim at and follows the highlighted target while choosing; B brings it back |
| INSTANT TEXT (TEXTO IMEDIATO) | `instant_text` | a 4th text speed above FAST: each page prints in one frame; `{PAUSE}` codes still wait. The save's TEXT SPEED is untouched. It is a QOL row, not a value of page 1's TEXT SPEED, so page 1 stays as the game draws it; ON overrides TEXT SPEED. A message is not held by its fanfare (below) |
| BAR SPEED (VEL. DAS BARRAS) | `bar_speed` | NORMAL (default), FAST or INSTANT: HP and EXP bars take 4 steps a frame, or all of them; the HP number ends on the same value |
| HOLD A/B TEXT (SEGURAR A/B) | `hold_text` | A or B held turns message pages and closes boxes at the key repeat's pace (after 40 frames, then every 5), so the press that opens a message does not skip it. B held to run also turns pages (B TOGGLES RUN frees B) |
| SUMMARY IV/EV (RESUMO IV/EV) | `summary_ivs` | the skills page colors a stat the nature raises red and one it lowers blue; A cycles STATS, IVs and EVs (title tab POKéMON IVs / EVs); the view is kept while UP and DOWN change the Pokémon, the page changes and the screen closes and opens, until the game is closed (patch 0259; toggling off resets it, so a new session starts on STATS). HIDDEN POWER's type icon shows the type its IVs make. Also works on the Battle Factory's rental Pokémon. The companion shows IVs, EVs and Hidden Power's real type only with this on |
| PARTY/PC MENUS (MENUS EQUIPE/PC) | `party_pc_shortcuts` | in the field's party menu SELECT starts SWITCH on the Pokémon under the cursor and a second SELECT swaps; NICKNAME after ITEM for a Pokémon the Name Rater would rename (the player's own, not an Egg; no Name Rater TV show); MOVE POKéMON first in the PC's menu. The action window holds nine entries, so a Pokémon with four field moves shows NICKNAME and not RELEARN |
| PC: B DROPS (PC: B SOLTA) | `pc_b_drop` | in MOVE POKéMON, B with a Pokémon held on an empty box slot places it, as PLACE does. In the party, B still takes the cursor to the box |

### Movement and the field

| Row (Portuguese) | Key | What ON does, and its limits |
|---|---|---|
| RUN INDOORS (CORRER DENTRO) | `run_indoors` | the map header's no-running flag is lifted; tiles that stop running still do |
| B TOGGLES RUN (B LIGA CORRIDA) | `b_toggles_run` | on foot with the Running Shoes a B press turns running on or off, for the session only. The bikes keep B (the Acro Bike's wheelie); surfing and diving ignore it |
| R SWAPS BIKE (R TROCA BICI.) | `bike_swap` | R while riding swaps the Mach and Acro Bikes at the next step, with a bell: the bag's bike changes in its slot and the registered item follows, as Rydel's swap writes them. Not in an Acro trick, a forced move, on rails or a muddy slope; on foot R does nothing |
| HMs FROM BAG (MO DA MOCHILA) | `hm_from_bag` | when no Pokémon knows CUT, SURF, STRENGTH, ROCK SMASH, WATERFALL, DIVE, FLY or FLASH and the bag has its HM, a Pokémon that can learn it (else the first that is not an Egg) uses it; FLY and FLASH appear in the party menu. The badges are still required. No auto-Flash: it would set `FLAG_SYS_USE_FLASH`, which the game would not |
| SURE BITE (PESCA CERTA) | `sure_bite` | every cast bites: A during the dots goes to "Oh! A bite!", the line waits for A with no timeout. The wild Pokémon is the game's roll; a map with no fishing Pokémon still says "Not even a nibble" |
| REPEAT MEDICINE (REPETIR REMÉDIO) | `repeat_medicine` | a Potion or other medicine, a Rare Candy (also after its evolution or new move) or a PP item used from the field bag leaves the party menu open while the bag has another; B leaves |
| FAST NURSE (CURA RÁPIDA) | `fast_heal` | the nurse heals without her question (answered YES), her "I'll take your POKéMON", bow and farewell: one A, at "We've restored your POKéMON". The heal is the game's script (410 frames instead of 934 with A mashed). Untested: the Gold Card nurse |
| FAST WARPS (PASSAGEM RÁPIDA) | `fast_warps` | a warp's fade takes 2 steps each way instead of 8, and the old map's music fades in 16 frames instead of 32 or 64 |
| SKIP INTRO (PULAR ABERTURA) | `skip_intro` | the title screen at frame 38 instead of about 3200: the copyright screen's set-up frame, the save loaded, then the intro's end. Only the boot's intro; the title screen's idle replay of the intro is unchanged. It changes the boot frames |
| POISON: 1 HP (VENENO: 1 HP) | `poison_survive` | the field poison takes no HP below 1 and does not flash for a Pokémon at 1, which stays poisoned |
| QUICK BERRIES (FRUTAS RÁPIDAS) | `quick_berries` | a tree's berries are picked with one message and no question (`data/scripts/port_qol_berry.inc`); an empty patch opens the bag's BERRIES at once (B plants nothing); with the WAILMER PAIL a growing plant is watered with no message, even one already watered at this stage; in the BERRY BLENDER every berry goes in at once |
| REMATCH CALLS (SÓ REVANCHES) | `rematch_calls_only` | a registered trainer calls only to ask for a rematch |
| QUICK SAVE (SALVAR DIRETO) | `quick_save` | saving over the same file does not ask "There is already a saved file"; a different file still asks |
| FULL BAG TO PC (EXCESSO P/ O PC) | `full_bag_to_pc` | an item a script gives or the player finds, with no room in its pocket, goes to the PC's item storage: "The BAG is full, so the POTION went to the PC." Not Key Items, not in the Battle Pyramid, not shop purchases (which still say the bag is full) |
| EVENT TICKETS (BILHETES EVENTO) | an action | A asks "GET THE EVENT TICKETS?" in the header, NO first; YES gives the EON TICKET, AURORA TICKET, MYSTIC TICKET and OLD SEA MAP with their ship and "received" flags, as the Mystery Gift scripts do. A ticket the player has, was given, or whose Pokémon was met is skipped. Only with a game loaded; from the title screen the row is faded. The flags and items go in the save when the player saves: the save stays valid and holds event content |

### Battle and Pokémon

| Row (Portuguese) | Key | What ON does, and its limits |
|---|---|---|
| B TO RUN (B VAI P/ FUGIR) | `b_to_run` | B in a wild (or Safari) battle's action menu moves the cursor to RUN |
| R: LAST BALL (R: ÚLTIMA BOLA) | `last_ball` | R in a wild battle's action menu throws, without the bag, the ball thrown last this session if the bag has one, else the POKé BALLS pocket's first. One ball is used as from the bag; the box-full message refuses it. Not in trainer, link, Frontier or Pyramid battles. In the bag R still turns the pocket |
| EXP. SHARE ALL (EXP. P/ TODOS) | `exp_share_all` | every Pokémon not sent in gets half the EXP, held item or not; those sent in get what they would with no Exp. Share held (Emerald's split; the 6th generation gives each the whole). Lucky Egg, trainer and traded bonuses apply; Eggs and an in-game partner's Pokémon get none. Each prints the game's "gained N EXP." line |
| REPEL PROMPT (OUTRO REPELENTE) | `repel_prompt` | when a Repel wears off and the bag has one: "Use another REPEL?", YES by default (no answer in its first 5 frames). Offers the Repel used last this session, else REPEL, SUPER REPEL, MAX REPEL. Text in `src/port_qol.c` |
| REUSABLE TMs (MT REUTILIZÁVEL) | `reusable_tms` | teaching a TM keeps it, as an HM. The bag shows a TM without its quantity. A shop does not buy one ("Oh, no. I can't buy that."), so a one-off TM is not lost by a sale; buying is unchanged |
| NO-TRADE EVOS (EVOL. SEM TROCA) | `trade_evolutions` | KADABRA, MACHOKE, GRAVELER and HAUNTER evolve at their next level-up (a battle or a RARE CANDY); B still stops it and an EVERSTONE prevents it. METAL COAT, KING'S ROCK, DRAGON SCALE, UP-GRADE, DEEP SEA TOOTH and DEEP SEA SCALE are used from the bag on the Pokémon as a stone is (the party shows NO USE on the others); the evolution cannot be stopped and the item is used up. The list is `gEvolutionTable`'s `EVO_TRADE_ITEM`. Emerald Legacy fixes the levels (MACHOKE and GRAVELER 38, KADABRA and HAUNTER 42); here it is the next level-up |
| FORGET HMs (ESQUECER MO) | `forget_hms` | an HM move can be forgotten for a new one wherever a move is learned: TMs, HMs, tutors, the Move Relearner, a battle's level-up and the evolution scenes. The Move Deleter is unchanged (it already deletes HM moves and keeps the last SURF user). HMs stay in the bag, so the move can be taught again |
| PARTY RELEARN (RELEMBRAR GOLPE) | `party_relearn` | RELEARN in the field's party menu while the bag has a HEART SCALE and the Pokémon a move to relearn: the Move Relearner, then back to the party; a move learned costs one HEART SCALE |

The reusable-TM, trade-evolution and forget-HM rows store nothing new and add
no item: the save keeps the vanilla quantities, species and moves, so it still
loads in mGBA (where a TM is consumed again). `src/port_qol_moves.c` holds what
they share; `src/port_qol_w3b.c` holds the tickets, the full bag's fallback
and the party menu's new words.

Rejected: DexNav and a bigger bag (they change the save), a second registered
item (a new save field), EV/IV editors and mints, pocket heal and mart, level
caps and type hints (difficulty or legality).

### INSTANT TEXT and the fanfares

The scripts wait for a fanfare before they take a button (`waitfanfare`; 88
sites in pret). INSTANT TEXT prints the text in one frame, so with no fix a
message could not be answered for the fanfare's 120 frames (a berry tree, an
item ball, a level-up), and since the fanfares count in real time, at 8× the
wait was 960 game frames. Patch 0261, active only with INSTANT TEXT on: a wait
on a fanfare ends when the player can answer the message. The fanfare plays to
its end in the background and the music resumes after it.

- `waitfanfare` after a message the player answered, or before a
  `waitbuttonpress`, goes on at once. When the script replaces the message
  next ("found one", "obtained", the badge), A or B ends it once the text has
  printed. With no message up (a cutscene) it waits as before.
- `{WAIT_SE}` held only by the fanfare goes on; another sound still waits.
- The party menu's level-up stats and learned move, the Move Relearner, the
  evolution scene's learned move and an Egg's hatching take A at once.
- The skipped fanfare is counted down every frame from `VBlankIntr`, not by
  the task: a screen that resets the tasks would otherwise end `Task_Fanfare`
  and leave the music paused. `IsFanfareTaskInactive` stays false until it
  ends, so a warp's new music waits for it. A second fanfare restarts the one
  fanfare player. Each skip logs `qol: fanfare wait skipped (MUS_...)`.
- Left as the game does it: `delay`, `waitse`, `waitmoncry` (a cry holds the
  answered box for under a second), the Pokémon Center's heal jingle (FAST
  NURSE shortens the nurse), the trade evolution scene, minigames, contests and
  Mystery Gift. A battle that starts during the fanfare's last second stops
  it. A fanfare after an answered message goes on with the screen faded to
  black (a heal outside a Center): the screen fades back in while it plays.

### Tests

| Feature | Gate | What it plays |
|---|---|---|
| bag L/R, EFFECTIVENESS | `tests/qol-ui/run.sh` | the page and its file lines; the bag ON, OFF, with L=A and X bound to R; the first-gym route with the icons ON in English wide, English GBA and Portuguese (run log equal to G1's), the move menu shot against a TAILLOW (✕), a LOTAD (▼) and Roxanne's GEODUDE (▲); OFF at the same frames, where ON changes only pixels inside the move names' windows |
| text, field and battle rows | `tests/qol/run.sh` | the page, then each scenario from the menus replay's save in Petalburg with its toggle off and on. `bars.replay` fails without the fix for the HP number |
| REUSABLE TMs, evolutions, forget HMs | `tests/qol-w2/run.sh` | a fixture save (`w2-save.py`: an ONIX that knows STRENGTH, a KADABRA, TM06, a METAL COAT, a RARE CANDY); the Petalburg Mart's SELL, TM06 taught, the METAL COAT and RARE CANDY, each off, on, written off, and with the other scenario's toggles on. The battle's and evolution scenes' HM checks share `QolHmCantBeForgotten` but no replay reaches them |
| HMs FROM BAG, SURE BITE, SUMMARY IV/EV, R SWAPS BIKE, REPEAT MEDICINE, FAST NURSE, B TO RUN, R: LAST BALL | `tests/qol-w3a/run.sh` | fixtures from `fixture.py` (items, badges, a registered item, HP), off and on; `summary-keep.replay` fails without patch 0259. Untested at runtime: CUT, STRENGTH, ROCK SMASH, WATERFALL, DIVE and FLASH from the bag (the same hook as SURF and FLY), the Gold Card nurse, double battles, the Battle Pyramid, BUTTON MODE LR |
| PARTY/PC MENUS, PC: B DROPS, PARTY RELEARN, SKIP INTRO, QUICK SAVE, POISON: 1 HP, QUICK BERRIES, REMATCH CALLS, FULL BAG TO PC, EVENT TICKETS | `tests/qol-w3b/run.sh` | the page from START and from the title screen; fixtures from `fixture.py` (a HEART SCALE and a forgotten GROWL, a poisoned Mudkip at 2 HP, berry trees on Route 104, a continue-game warp to Lilycove's lobby with a POKéBLOCK CASE, CALVIN registered, a full ITEMS pocket) |
| INSTANT TEXT and fanfares | `tests/qol-fanfare/run.sh` | two berry trees on Route 104 (the second picked during the first fanfare), the POKé BALL on Route 104, a RARE CANDY on Wurmple, off and on at 1× and 8×: off the player moves after the fanfare, on before it, and the music plays again at the end. Then `first-gym.replay` with the toggle on. Replay facts: `bgm_paused`, `se2_playing`, `u16:VARIABLE`, `MUS_*` names |
| sound at every speed | `tests/settings/run.sh` check 8 | the sound at 2×, 3× and 2× equals the 1× sound sample for sample |

The fixtures are made at test time from the menus replay's save
(`tools/save-fixture.py`); no save is committed. The QoL rows' scenarios
also run in the NRO under Ryujinx and must give the host's run logs, pictures
and `qol:` lines.

## Easy Chat order in Portuguese

With LANGUAGE = PORTUGUÊS the Easy Chat picker's by-letter lists and each
group's words are ordered by the Portuguese text, ignoring case and accents
(`Ç` as C, `Ã` as A); English is pret's order (patch 0262; rules in
`docs/TRANSLATION.md`). The save holds word IDs, so it is unaffected. Gate:
`tests/easychat-sort/run.sh` against `tools/translation/easychat_order.py`,
which orders pret's tables and the catalog independently.

## Wide battles

Battles fill the 284-wide frame; design and checks in `docs/WIDESCREEN.md`.
