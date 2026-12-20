# Companion app on the LAN (v1 built 2026-12-16, shipped 2026-12-18; v1.1 built 2026-12-19; layout for every screen shape 2026-12-19)

Owner's request (2026-12-15, `docs/NEXT.md` "Later"): a web page, served by
the running game to a phone or tablet on the same Wi-Fi, in the style of the
3DS's second screen. This file began as phase 1 (the trace of what the feature
touches, a feasibility run of a socket listener, two designs and a
recommendation) and now also records phase 2: shape B was built (section 1.1),
with its measurements (7), its tests and evidence (6) and the owner's test on
the OLED (9). The phase 1 listener (`platform/companion_probe.c`) and its scripts
are gone; its measurements stay in section 3 as history (the scripts are in
`git show 0fd2efa`).

v1.1 (section 1.2) added the game's own window frame, the front pictures, item icons and
trainer picture, the stat hexagon and the contest condition graph, the Area strip, stat stages,
the trail of recent places, the address as a QR code and the trainer card's tier colour; each
is read from the game's RAM at runtime, so none of the game's art is in this repo.

After the first working console test of v1.1 the owner said the page "did not look good on my Galaxy S23 Ultra"
(Chrome on Android). Section 1.3 is the layout pass that answered it: a layout system for every screen shape, and a
test that fails when a shape breaks (section 6.1).

Citations: `platform/...` and `docs/...` are this repo at `8629ce7`
(`p1-build`) unless a line says otherwise; `pret/...` is the patched pret copy
(`build/*/pret`, pin `c2dcc629` plus patches 0001-0271). "Measured" is a run
in this session, "inferred" is read from code, "UNVERIFIED" was not checked.

## 1. Verdict

- A listening socket in the NRO works under Ryujinx and is reachable from the
  Linux host (section 3). The design needs no new library: libnx BSD sockets,
  nifm for the address, one thread, one atomic mailbox.
- The server is cheap for the game: the game thread only builds one JSON text
  at about 10 Hz and stores it; it never waits for the network.
- Real-hardware behaviour across HOME, sleep and Wi-Fi loss is UNVERIFIED (no
  emulator models it). The design treats any socket error or address change
  as "rebuild the listener", logs every transition, and section 9 gives the
  owner a test script for the OLED.
- Everything is OFF by default; with the toggle off no thread, no socket and
  no nifm session exists, so every existing gate stays byte for byte.

### 1.1 As built (v1)

How the owner uses it: START, OPTION, R to PORT OPTION, scroll down to
COMPANION (SEGUNDA TELA in Portuguese), RIGHT sets it ON. The ADDRESS line under
it shows `192.168.x.y:8765` (or STARTING, or NO NETWORK); while the cursor is on
COMPANION the header warns that anyone on the Wi-Fi can watch. On a phone or
tablet on the same Wi-Fi, open `http://ADDRESS/`. The setting is `companion` in
`settings.txt`, OFF by default, remembered.

| Part | Files |
|---|---|
| Glue: lifecycle, 10 Hz sampling, the host options | `platform/companion.c`, `companion.h`, `main.c` (`--companion-port`, `--companion-log`, `--companion-hold`) |
| The mailbox (a wait-free triple buffer, the only shared object) | `platform/companion_mailbox.c` |
| Server thread: HTTP/1.1 + SSE, non-blocking, no pret | `platform/companion_net.c`, `companion_net.h` |
| OS layers: sockets, address, thread, applet, battery | `platform/companion_os_host.c`, `platform/switch/companion_os_nx.c` |
| Snapshot builder (game thread, the only part with pret headers), JSON writer, charmap | `platform/companion_state.c`, `companion_json.c`, `companion_text.c`, `tools/companion/gen_charmap.py` |
| The page (HTML, CSS, JS; no game art, no game text) | `web/companion/`, embedded by `tools/companion/embed.py` |
| The setting and the OPTION rows | patches 0270 and 0271, `platform/settings.c` |
| Contract and checks | `docs/companion.schema.json`, `tools/companion/check-schema.py` |
| Tests and evidence | `tests/companion/`, `tools/evidence/companion.sh`, `tools/companion/{shots.mjs,mock-server.py,load-client.py}` |

What differs from the phase 1 text (each is easy to change where it says):

- The page's `ivs` and `evs` keys replace the `stats` key the first draft of 5.2
  named; `stats` is the five stats the summary shows, always sent.
- `scene` is `title` until a game starts, not only until the save blocks exist:
  the save is already in RAM at the copyright screen (`LoadGameSave`), so the
  builder also checks that the play-time counter is running and that the main
  callback is not in `intro.c`, `title_screen.c` or `main_menu.c`
  (`no_game_yet` in `companion_state.c`).
- The foe is listed while its health box sprite is in use and visible (found
  with a replay and a screenshot of every frame: it appears one sample before
  the box's first pixel, never before the slide-in starts). A status the game
  animates later is held back while the battle script is between its
  `statusanimation` command and the end of `statusAnimActive` (reproduced with
  THUNDER WAVE: PAR was published only after the animation in all six sampling
  phases); the message "is paralyzed!" still prints after the icon.
- `trainer.play` has seconds, so a snapshot differs every second while a client
  watches: one event a second even when nothing else changes.
- The PORT page has nine rows in a window of seven and scrolls as the QOL page
  does (patch 0271). At scroll 0 only the seventh line changes against the old
  page (CANCEL became COMPANION); the header, lines 0-5, the game's page and
  the QOL page are pixel-identical (`docs/evidence/settings/`).
- The server samples only while a client asked in the last 5 s, and holds an
  `/api/state` or a new stream until the game has sampled after the request
  (at most 400 ms), so the first paint is never stale. Host tests force
  sampling with `--companion-log`.
- Connect, reject and error log lines are rate-limited per kind (the first 20,
  then one a minute) so a phone polling every second cannot fill the SD card;
  `client closed` is logged for event streams and abnormal ends.
- The tests have a replay verb `pause-ms N` (a wall-clock pause, the only verb
  that reads the host's clock, off the frame watchdog) so a client outside the
  game can look at a held state.

### 1.2 As built (v1.1)

What the owner sees: the panels wear the frame of the FRAME TYPE chosen in OPTION; the Party's open
card and the Battle plates show the front picture of the Pokemon, the held item and the bag show
their 24 px icons, the Trainer card has its picture and a band and stars for its tier; an open
card has the IVs/EVs hexagon (only with QoL SUMMARY IVS on) and, once the PokeNav is the player's,
the contest condition graph; the Battle plates show stat stage chips; Where has the trail of the
last places and the Area strip; and on the console, with the cursor on COMPANION in OPTION, a QR code
of the address appears at the right of the picture.

| Part | Files |
|---|---|
| Server: the art routes, `img-src 'self' data: blob:` | `platform/companion_net.c` (`/api/frame`, `/api/front`, `/api/item`, `/api/trainer`, `art_path`) |
| The pictures from RAM, decoded on the server thread | `platform/companion_state.c` `companion_state_art`, `platform/companion_lz.c` (the GBA's LZ77, a pure function) |
| Snapshot fields | `platform/companion_state.c` (`frame`, `pal`, `iid`, `id`, `cond`, `where.area`, `st`, `trainer.pic`/`stars`) |
| The QR code | `platform/companion_qr.c` (game thread encodes, render thread copies under a sequence counter), `platform/qr_overlay.h` (drawing), `platform/qrcodegen.c` (Nayuki, MIT, unchanged), patch 0272, `--companion-theme` |
| The page | `web/companion/app.js` (frame, pictures, radar charts, stage chips, area, trail, `?art=off`), `app.css` |
| Tests | `tests/companion/art.py` (pictures against pret's gbagfx), `lz_test.c`, `qr_test.c`, `qr_check.py`, `qr_overlay_test.c`, `expect_area.py`, `stages.replay` and its gdb test in `state.sh`, `tools/companion/page-test.mjs art trail` |

Dropped: nothing of the five steps of the plan. Left out on purpose, each because the game
does not show it: the exact contest values (only the graph's 32 steps), any IV or EV of the foe (there
is none in the snapshot to draw), the species of a place the Pokedex has not seen (not even their
number), a stat stage before the game has said it. Not built: a theme setting on the console (the QR's
theme is `auto`), HTTP keep-alive (a page load is several short connections, now within the socket budget
of section 3.4).

What differs from the plan of the roadmap, and why:

- **The contest "hexagon" has five corners**: the PokeNav's Condition screen draws a pentagon (Cool,
  Beauty, Cute, Smart, Tough) and a row of sparkles for the sheen (`pokenav_conditions.c`,
  `menu_specialized.c`). The page draws the same. The snapshot carries each condition in the 32
  steps the graph can draw (value / 8) and the sparkles (0 to 9), not the exact 0-255 values the
  graph does not show. The stat hexagon (IVs and EVs, six corners) is a second chart.
- **A rare palette is shown as the game draws it**, as `"pal":1` on the Pokemon whose picture the game
  draws with its other palette (the summary screen, the battle): the phone's picture follows what the
  game's own screen shows, with no label, star or text. The foe's is the same bit, shown in the battle
  from the moment the foe's health box is drawn (its picture has been on the game's screen since
  before that). The key is named `pal` and not `shiny`: `check-schema.py` still rejects a `shiny` key.
- **Stat stages are held until the game asks the player** (`HandleTurnActionSelectionState`): the
  game writes a stage before the animation and the message that announce it, so the snapshot
  keeps the totals of the last question while the turn's messages print (tested by sampling 1,414
  mid-turn frames and 124 at the question in gdb: no `st` before, `st` after). A new Pokemon in a place
  starts from none. Both sides are listed: every change of either is a message in the game.
- **The snapshot limit is 12 KiB** (was 8 KiB): the bag's item ids and the new fields made a full
  bag with six full Pokemon and IVs on 10.3 KB, over the old limit. `COMPANION_JSON_MAX` in
  `companion_mailbox.h`; `--companion-cap N` (host, tests) cuts it lower to reach the truncation path.
- **`img-src 'self' data: blob:`**: `blob:` for the frame the page builds; `data:` stays for the page's
  empty favicon (`data:,`), whose request the CSP would otherwise report as an error.

### 1.3 As built (the layout, 2026-12-19)

**What was wrong, measured.** `tools/companion/layout-check.mjs` (section 6.1) loads the page of v1.1 (`13d607f`) in headless
Chrome at 28 screen shapes, every tab, in the field and in a battle, in English and in Portuguese: 448 cases. **244 of them had a
problem**: 516 pictures at a fractional number of device pixels per game pixel, 188 things inside a safe area, 96 tab-bar
problems, 75 pieces of text cut off and 22 that spilled out of their box. All 11 Galaxy S23 Ultra shapes failed in all their
16 cases (the other shapes that failed were the phones on their side, the foldable's cover screen and the large text).

| Shape | What the owner's phone showed (v1.1) |
|---|---|
| S23 Ultra, FHD+ (384 CSS px, pixel ratio 2.8125) and WQHD+ (412, 3.5), any orientation | The game's pictures at 2 CSS px per game pixel: 5.625 (FHD+) or 7 (WQHD+) device pixels, so a Pokemon's picture had rows and columns of different widths; the window frame (8 CSS px, 2.8125 or 3.5 device pixels per game pixel) and the item icons in a chip (24 CSS px, 2.8125 or 3.5) were worse. A pixel-art page on a phone whose ratio is not a whole number is soft or uneven: that is the first thing that "did not look good". |
| S23 on its side with the toolbar shown (824 x 304) | The tab rail (five buttons, 56 CSS px each) was taller than the screen: Party was at -15..45 and Bag at 257..317 on a 304 px screen, so **two of the five tabs could not be reached**. With the camera cut-out (a 32 px inset) the party list sat beside the rail's shadow, and the open card cut `ORAN BERRY` and `SYNCHRONIZE`. |
| Android's largest font size (about 130%) | Names, chips, move names and the level cut by their boxes (`Egg`, `CONFUSION`, `PSYCHIC`); `Treinador` and `Mochila` touched in the tab bar. |
| iPhone 390 and 430 on their side (44-59 px side insets) | Chips, numbers and names inside the notch's inset, and cut by the plates. |
| Everything else (portrait phones, the foldable's inner screen, the tablets, the desktop) | No failure of the check, but by eye: a trainer card whose play time touched the card's edge, the bag's pockets wrapped in two lines (`Poké Bolas`), a tab bar of 107 CSS px (94 now, with the 24 px gesture bar in both), a header of 62 (54 now), the foe's plate 202 px tall (166 now) and the Battle page 2,090 px on a 744 px screen (1,942 now). |

**What changed** (`web/companion/app.css`, `app.js`, `index.html`; no change to the data):

- **Pictures at whole device pixels.** One game pixel is `--g1`, `--g15` or `--g2` CSS px (1, 1.5 and 2 game pixels per CSS pixel), each
  snapped by `app.js fitScreen()` to a whole number of device pixels: a screen with a ratio of 2.8125 draws 3, 4 and 6; 3.5 draws 4, 5 and 7.
  The party icons, the front and item pictures, the trainer's picture, the window frame's border (`--fb`, 8 game pixels), the HP bar's
  steps and Silkscreen's size (8 game pixels, its own grid) all use them. The fallbacks in the stylesheet are 1, 1.5 and 2 px.
- **Fluid type and spacing**: every font size is a `--fs-*` token with a `clamp()`, the gutter and the gap are `clamp()`s; no fixed
  heights on text, unitless line heights; names wrap where they were cut.
- **Safe areas.** `--sat/--sar/--sab/--sal` (`env(safe-area-inset-*)`), `--pl/--pr` for the page's side margins (a rail takes the
  left inset in its regime), the bar's bottom padding, the header's top padding; the real tab bar's and header's heights are measured
  (`measure()`, a `ResizeObserver`) so the page never ends behind the bar, whatever the font size.
- **Dynamic viewport units**: `100dvh` (with a `100vh` fallback) for the page and for the pane that sticks.
- **Two named regimes** (end of `app.css`): where the tabs are (a bar at the bottom; or a rail at the left on a phone on its side, where
  the height is the scarce thing, and on a wide landscape screen) and how many panes (one, or two: the party at the left and the open
  card, the battle, the place and trainer or the bag at the right, from 720 px with a bar and from 800 px with a rail). The two-pane
  block sets `--panes: 2`, which `app.js wide()` reads, so the script and the style cannot disagree. The pane at the right sticks while the
  party scrolls and scrolls by itself if it is taller than the screen. In the rail regime the header scrolls away, the labels go (the
  names stay for a screen reader) below 360 px of height, and the rail scrolls rather than lose a tab.
- **Container queries**: a card, a plate and the trainer card are containers (`box`): the front picture is 1.5 or 2 game pixels
  by the plate's width, the open card's detail has two columns from 520 px of card, the move tiles one or two columns by `em`.
- **Touch targets** of at least 44 x 44 CSS px (the header's button, the pockets, the Keep-screen-on button, the licence link, the tabs and
  the cards); the tab names shrink together (`fitTabs()`) until the widest fits its tab.
- **The favicon and the log** (section 5.7): a gem drawn by `tools/companion/icon.py`, inline; a refused path is named in the log.

**The result.** `tests/companion/layout.sh`: 448 cases on 28 viewports, **0 with a problem** (244 on v1.1), and the same check on the page of
v1.1 fails in all 176 S23 cases. By eye (all 85 screenshots of `docs/evidence/companion/` and the checker's own were looked at, not only
counted): on the S23 in portrait a Pokemon's picture has square pixels, the open card shows the portrait with the ability and the nature
beside it and the stats and moves under it, the foe's plate is 166 px (202), the tab bar 94 px (107) and the header 54 (62); on its side
all five tabs are on the screen at 304 px of height (icons only below 360 px) with the party and the open card side by side; at the largest
font size nothing is cut and the tab names shrink together to fit their tabs; tablets and the foldable's inner screen show two panes,
a wide landscape screen a rail. `?art=off` and the game's own art both pass.

**Chrome and the three `reject ... path` lines.** The owner's first v1.1 console test (`boot.log`, 2026-12-19) has three of them,
32, 64 and 111 s after the page's first request and not with it. Headless Chrome 158 loading the v1.1 page and this tree's page asks
the server for the page's own requests and nothing else (28 each: the document, the style, the script, the three fonts, the data and the
pictures; no `/favicon.ico`, touch icon or manifest, with the old `data:,` icon and with the new one), so what the S23's Chrome asked for
is **not established**: the phone was in use and the tablet locked when this was built, and the log did not name the path. Two things
were done so the next log settles it: the refused path is in the log line (5.7), and the page has a real icon so that no fallback probe is
needed. If the next `boot.log` still has `reject ... reason=path`, its `path=` says what it is, and one line in `resolve()`
(`platform/companion_net.c`) serves it.

**Where to change each.** The regimes and their widths (720 px with a bar, 800 px with a rail; the rail below a height of 520 px or from
1100 px wide, landscape; labels gone below 360 px of height) are the media queries at the end of `app.css`; the game-pixel scales (1, 1.5, 2)
are `fitScreen()` in `app.js`; the type scale and the gutters are the first block of `app.css`; the insets and toolbars the check assumes
are at the top of `tools/companion/layout-check.mjs`; the bound on the bundle is `BUNDLE_MAX` in `tools/companion/embed.py` (200 KiB, 179,198
bytes used).

**Not verified on a phone.** Everything above is headless Chrome's emulation (section 6.1 says what that is). Not done: a screen reader
pass on the new rail without labels (the names are in the page for it), a landscape layout for the foldable's cover screen different from
the phones', and the A/B of the page's cost on the console (the page is 12 KB larger, 111 KB against 99 KB; the game's cost is unchanged: nothing of the
server changed but a log line).

## 2. Trace

### 2.1 Platform layer

| Fact | Where |
|---|---|
| One game thread runs `AgbMain` (pret's loop) on core 0. Every pret global is a plain variable (no GBA bus). | `platform/main.c:810`, `pret/include/gba/defines.h:8-14` |
| The frame boundary: the game's `VBlankIntrWait` calls `frame_run`, which runs lines, V-Blank (the game's handler), the sound mix and then the host hook. At the hook the game's callbacks and tasks of that loop have returned. | `platform/frame.c:281-337` (hook call `:333-335`), `platform/bios_control.c:234-250` |
| The hook is `host_frame`: screenshots, replay, save flush, settings flush, `trace_frame`. It runs on the game thread, once per frame at every speed step. The right place for a "publish" call is next to `trace_frame`, before `flash_flush`. | `platform/main.c:586-644` (`trace_frame` `:594`, `flash_flush` `:634`) |
| Precedent for reading pret state from the hook: the `scene:` log line and the replay facts (`GetMonData` on `gPlayerParty`), both on the game thread. | `platform/trace.c:60-101`, `platform/replay_game.c:191-198` |
| Switch: `nx_game_start` opens the log folder and window before `main`'s options; `video_present` = `nx_host_present` is the frame boundary (draw, hand over to the render thread, pace to 59.7275 Hz, write the `frames.csv` row, `pump()`). | `platform/switch/nx_game.c:103-123`, `platform/switch/nx_host.c:517-573` |
| HOME and sleep: `pump()` runs `SDL_PollEvent` (SDL's Switch driver runs the applet loop), follows the operation mode and reads the pad. Falling more than 4 frames behind (HOME, sleep) logs `pace: N ms behind, resync` and resets the deadline. `SDL_QUIT` sets `s_quit`. | `platform/switch/nx_host.c:397-444` |
| Threads today: game core 0 (prio 0x2C); audio core 1 (0x2A); two line workers cores 1 and 2 (0x2C); render core 2 (0x2C); log writer core 2 (0x30). Core 2's render and log threads are asleep most of a frame. | `nx_lines.c:29-31,90-91`, `nx_audio.c:166`, `nx_host.c:53-55,298`, `nx_log.c:212-214` |
| Threads must be joined and `threadClose`d before exit: an unclosed stack makes hbloader fail 0xD401, and `nx_heap_probe` logs it. | `platform/switch/nx_crash.c:190-215`, `nx_host.c:661-679` |
| `nx_host_log` may be called from any thread; it writes `boot.log` (and `svcOutputDebugString`, live in Ryujinx). | `platform/switch/nx_host.c:103-114`, `nx_log.c` |
| The host (Linux) build is single-threaded (`line_workers.c` runs the jobs inline) and has no `frames.csv` (that file is the Switch host's). | `platform/line_workers.c`, `grep frames.csv platform/` |
| The ROM image is freed right after the assets are copied (`free(rom_image)`), so no thread can read the ROM later; a server thread must start after `load_rom_assets`. | `platform/main.c:409-427`, start-up order `:745-810` |
| No networking exists at `8629ce7`: no socket, nifm or bsd use in `platform/`, `cmake/` or `CMakeLists.txt`. | grep |

### 2.2 Settings and the log lines

- `platform/settings.c`: `struct setting {key, names, count, available, apply}`
  (`:22-28`); the table `kSettings` (`:60-109`) maps `PORT_SETTING_*` to a
  file key; `PlatformSettingSet` writes the value, logs
  `scene: <key>=<value> at frame N` (`PlatformControlEvent`,
  `platform/input.c:22-29`) and calls `apply` (`:374-389`). `apply` is the
  hook for starting and stopping the server when the toggle changes.
- The enum is `pret/include/platform/port_settings.h` (patch 0100 and later):
  `PORT_BIND_A..ZR` come last, so a new `PORT_SETTING_COMPANION` goes after
  `PORT_SETTING_QOL_PARTY_RELEARN` and before `PORT_BIND_A`.
- OPTION pages: patch 0101 (PORT page: SCREEN, FILTER, LANGUAGE, SPEED STEP,
  REMAP, RESET: `pret/src/option_menu.c:786-798`), patch 0190 and its
  successors (QOL page: `sQolOptionRows`, `option_menu.c:1161-1196`, 7 visible
  rows, scrolls). A row that is an action and not a setting has a precedent:
  EVENT TICKETS (`QOL_ROW_EVENT_TICKETS`, `DrawEventTicketsRow`,
  `option_menu.c:1126-1157`).
- `qol:` lines come from `platform/qol.c:15-63` (`PlatformQolEvent` and its
  callers in patches); `scene:` lines from `trace_frame` (`platform/trace.c:79-93`:
  callback, map and wide change) and from `PlatformControlEvent`. Both go to
  `boot.log` through `nx_host_log` on the Switch and to stderr on the host.
  A `companion:` prefix follows the same pattern.
- `settings_load` prints every key on start (`settings: path: key=value ...`,
  stderr); a new key adds `companion=off` to that line only.

### 2.3 Where live game state lives (pret)

All of it is plain RAM; none of it may be read from another thread.

| State | Where | Read it with |
|---|---|---|
| Party | `gPlayerParty[6]`, `gPlayerPartyCount` (`pret/src/pokemon.c:81-84`) | the live party; `gSaveBlock1Ptr->playerParty` is a stale save copy |
| Pokemon fields | `struct Pokemon` (`pret/include/pokemon.h:196-232`): status, level, hp, maxHP, stats are plain; species, item, moves, PP, EVs, IVs, ability bit, egg bit are in the encrypted 48-byte block | `GetMonData`. **It decrypts in place and re-encrypts, and can mark a live mon Bad Egg on a racing read** (`pret/src/pokemon.c:3736-3745`): game thread only |
| Species trap | `MON_DATA_SPECIES` returns an Egg's true species | use `MON_DATA_SPECIES_OR_EGG` (`pokemon.c:3991-3995`) |
| Nature, ability | `personality % 25` (`GetNature`, `:5485`); `gSpeciesInfo[species].abilities[abilityNum]` | do not call `GetMonAbility` (writes `gLastUsedAbility`) |
| Save blocks | `gSaveBlock1Ptr`, `gSaveBlock2Ptr` (`pret/src/load_save.c:41-43`) | NULL until `SetSaveBlocksPointers` (`intro.c:1165`); **the blocks move** (random offset, `MoveSaveBlocks_ResetHeap` at battle start and map load, re-keyed): re-read the pointers every sample |
| Money, coins, bag counts | XOR-encrypted | `GetMoney` (`money.c:72`), `BagGetItemIdByPocketPosition`, `BagGetQuantityByPocketPosition` (`item.c:594-599`), pockets in `gBagPockets` |
| Badges, flags | `FlagGet(FLAG_BADGE01_GET..08)` (`flags.h:1359-1366`) | |
| Name, gender, trainer ID, play time | `gSaveBlock2Ptr->playerName/playerGender/playerTrainerId/playTime*` (`global.h:525-559`); trainer card shows the low 16 bits (`trainer_card.c:729`) | |
| Pokedex | `seen[]`/`owned[]` bitfields indexed `nationalDex-1` (`global.h:223-234`) | read the bits (`GetSetPokedexFlag` mutates on mismatch); counts `pokedex.c:4364,4386` |
| Map and position | `gSaveBlock1Ptr->location.mapGroup/mapNum` (`global.h:598-605`); camera `->pos` (`:1003`); player tile `gObjectEvents[gPlayerAvatar.objectEventId].currentCoords - MAP_OFFSET` (as `replay_game.c:94-113`) | **during `DoMapLoadLoop` (`overworld.c:2081-2097`) location, header and objects can disagree** |
| Map name | `GetCurrentRegionMapSectionId` (`overworld.c:1400`) then `gRegionMapEntries[id].name` (`region_map/region_map_entries.h:207`, `GetMapName` `region_map.c:1569-1599`) | secret bases and `MAPSEC_NONE` special cases there |
| Scene | `gMain.inBattle` (`main.h:39`); `gMain.callback2` compared by `replay_symbol_find` (overworld `CB2_Overworld`, battle `BattleMainCB2` `battle_main.c:1868`, title/menu callbacks listed in `replay_game.c`); no save yet = `gSaveBlock1Ptr == NULL` | as `trace_frame` |
| Battle | `gBattleMons[4]` (`battle.h:655`, `struct BattlePokemon` `pokemon.h:260-295`), `gBattleTypeFlags` (`battle.h:639`), `gBattlerPartyIndexes`, `gBattlersCount`, `gBattleMainFunc`, `gEnemyParty` (zeroed at battle end, `battle_main.c:1886`) | **never read `gActiveBattler` (scratch)**; `gEnemyParty[0]` is filled before the foe is on screen (`pokemon.c:2785`, `battle_main.c:702-705`) |
| Clock | `gLocalTime` only refreshed by `RtcCalcLocalTime` when `FLAG_SYS_CLOCK_SET` (`rtc.c:290`); the chip model is `platform/rtc.h:78` | no time of day is shown by the game: leave out |

What the player sees in battle (so the snapshot never shows more):

- The healthbox is fed from the party mon (`battle_interface.c:2166-2236`).
  The player's side shows level, HP numbers, bar, nickname, status. The
  foe's shows level, bar, nickname, gender and status icon, **no HP numbers**
  (`:1915-1944`); the bar is 48 pixels (`:2239`).
- HP does not run ahead of the bar (`Cmd_healthbarupdate/datahpupdate`,
  `battle_script_commands.c:1811-1933`). Status does: `SetMoveEffect` writes
  `status1` before the animation and message (`:2492`). So a status shown to
  the phone could appear a second early; holding the old status while
  `healthBoxesData[b].statusAnimActive` is set may fix it (UNVERIFIED).
- A foe move is revealed when `Cmd_attackstring` runs (`:1195-1207`).

Half-updated moments at the hook (inferred): save is synchronous and
`flash_flush` runs after the hook; tasks and callbacks run to completion;
`GameCubeMultiBoot` is a stub. The exceptions are set-up loops that call
`VBlankIntrWait` inside a callback (bag, party menu, summary, region map:
`SPIN_WAIT_FOR_DMA3`; the map load loop; the Rayquaza scene). In those the
party, bag and save data are not being edited, but map, location and objects
may be. The snapshot must tolerate a stale or NULL field and never act on it.

### 2.4 Names and the PT-BR overlay

- `PortText(source)` maps the address of an English string to its Portuguese
  one through a 2^15-slot hash built on first use
  (`platform/language.c:14-49`, tables in `pret/include/platform/ptbr.inc`,
  one table per defining file, patch 0153). `PortLanguageIsPtBr()` reads
  `PORT_SETTING_LANGUAGE` (`pret/include/platform/language.h`).
- **`PortText` is game-thread only**: its lazy init is unsynchronised
  (`language.c:1-2,37-41`) and it reads the live setting on each call.
- Catalogued: moves (`gMoveNames`), types (`gTypeNames`, `battle_main.c:456`),
  abilities, natures, items (`GetItemName`, `item.c:882`), map names
  (`gRegionMapEntries`), Pokedex texts. **Not** catalogued: species names
  (386 of 387 kept in English), nicknames (stored data), status words (sprites
  in the game; `gText_Sleep...` exist, `battle_message.c:1306`). Pokedex
  height/weight/category are code paths (patches 0114-0115).
- Strings are in the game's charmap (0xFF end, accents at the pin plus the
  patched `ã Ã õ Õ` at 0x2F-0x32, `charmap.txt:42-45`, FC/FD control codes).
  **No C converter to UTF-8 exists.** The Python decoders
  (`tools/translation/trace_text.py:22-55`, `textlib.py:47-71`) show the
  rules; a small generated table is needed (section 5.8).
- Static data safe to read from any thread (immutable after boot):
  `gSpeciesInfo` (types at `pokemon.h:305`), `gBattleMoves`
  (`pokemon.h:327-338`), `gItems`, `gTypeEffectiveness` (loaded from the ROM
  by `rom_assets_fill`, so start the thread after it). The QoL effectiveness
  code (`QolMoveEffect`, `battle_controller_player.c:1639-1684`) is static and
  ignores abilities; lift or copy it if the page shows effectiveness.

### 2.5 Graphics and the ROM (D1)

- The ROM is read once in `main.c` and copied by `rom_assets_fill`
  (`platform/rom_assets.c:121-132`, a plain `memcpy`) into zeroed arrays of
  the same name that `tools/dist/romassets.py` generates; nothing is
  decompressed at boot (31,527 entries, 9.69 MB, `docs/DISTRIBUTION.md:619`).
  After that the arrays are never written (inferred), so a thread may read
  them.
- Pokemon icon: `gMonIconTable[species]` (`pret/src/pokemon_icon.c:24`) points
  to `gMonIcon_<Name>`, 1024 bytes, raw 4bpp, two 32x32 frames of 4x4 tiles
  (frame f at `512*f`; low nibble is the left pixel, index 0 transparent).
  Palette: `gMonIconPalettes[gMonIconPaletteIndices[species]]` (`graphics.c:1501`,
  three palettes of 16 BGR555). Unown letters via `GetIconSpecies`
  (`pokemon_icon.c:1072`); Egg is a species.
- Front sprite: `gMonStillFrontPicTable[species]` (LZ77, 64x64 4bpp, 664 B for
  Bulbasaur), palette `gMonPaletteTable[species]` (LZ77, 32 B). Item icons
  `gItemIconTable` (LZ77, 24x24), type icons `gMoveTypes_Gfx` (LZ77, 23 cells
  of 32x16), trainer fronts `gTrainerFrontPicTable`.
- So no ROM read and no encoder is needed: the server can send the **raw
  bytes already in RAM** (icon 1024 B + palette 32 B) or the LZ77 stream
  itself, and a JS decoder (about 25 lines) draws them on a canvas. A PNG
  encode would cost zlib level 9 as `platform/png.c:78` does (about 0.2-0.4 ms
  for 32x32 and 0.5-1.5 ms for 64x64 on an A57 core, inferred, plus about
  256 KB of transient deflate state); a stored-deflate PNG needs de-tiling,
  PLTE, CRC and Adler in C (about 50 lines) for no benefit. Raw bytes win.
- Not a hazard: `platform/png.c` only writes files (`png_write_bgr555(path,..)`)
  and is used by `--shot` and replays, not by the Switch UI.

### 2.6 What a web bundle must satisfy (leak check)

- `tools/dist/leak-check.py` scans the NRO bytes: runs of 64 bytes equal to
  ROM or pret assets (`MIN_RUN`, `BLOCK` 32), whole encoded ROM strings of 8
  bytes or more, whole tables of 16 bytes or more, m4a sequences, fonts
  (`--fail-on-incbin/-songs/-text/-fonts/-tables`, and `--rom ... --fail-on-rom`
  locally). Text is compared **encoded in the game's charmap**: UTF-8
  "Potion" or "HP" cannot match. (Measured: the probe NRO still has 0 bytes.)
- So HTML/JS/CSS text in ASCII or UTF-8 is safe, and a bundle must not
  contain game-derived bytes: no icon sheets, no species or move name lists
  (they would pass the checker but defeat D3's intent), no sprite PNGs.
  Names, icons and palettes come from RAM at runtime.
- `romtext.py` is a table generator for pret's `src/*.c` strings (it excludes
  `option_menu.c`, `start_menu.c`, `port_qol*.c`): do not add web strings as
  pret `_()` literals. Web text lives in `platform/` or `web/` and is never
  seen by `romtext`, `romassets` or `pretcc`.
- `tools/dist/history-scan.py` flags `*.bin`, `*.rtc`, `.lz`, `.4bpp` and path
  components `graphics/` or `sound/`: name web files `*.html/js/css`. The
  bundle's only third-party files are three OFL web fonts (5.9) with their
  licenses; no game font, art or text list is in it.
- Release: the zip holds exactly `README.txt` and `esmeraldanx.nro`
  (`tools/dist/release.py:143-153`). **Embed the bundle in the NRO** (a
  generated C file, like `replay_names.c`, `CMakeLists.txt:231-242`) instead of
  shipping files on the SD: it needs no release plumbing, the page and the
  API version always match, and the leak check scans it. A development
  override folder on the SD is optional.
- Evidence logs of `companion:` lines contain the LAN address; the repo is
  public (D5 scrubbed the history). The evidence scripts must redact
  addresses (`s/[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+/a.b.c.d/`).

## 3. Feasibility (measured)

Probe: `platform/companion_probe.{c,h}`, option `--companion-probe PORT`
(host: command line; NRO: `args.txt`). One thread, `poll()` with a 200 ms
timeout, one request at a time, replies `ok frame=N` (N = last frame the game
finished, one relaxed atomic store per frame). On the Switch: `socketInitialize`
with fixed 16 KiB TCP buffers and one session, `nifmInitialize`,
`nifmGetCurrentIpAddress`, thread on core 2 at priority 0x32, joined and
`threadClose`d before the heap probe. Logs `companion:` lines.

### 3.1 Host build

Run (`docs/evidence/companion/host-curl.txt`): `build/dev/esmeralda
--headless --mute --frames 400000 --companion-probe 38485`, then from another
shell while the game runs:

```
$ curl -i http://127.0.0.1:38485/
HTTP/1.1 200 OK
Content-Type: text/plain
Content-Length: 15
Cache-Control: no-store
Connection: close

ok frame=29523
$ curl -s http://127.0.0.1:38485/x/y
ok frame=29621
```

The frame number moves between requests: the thread reads live game progress.
Measured: 0 request errors in 12 loaded runs; 200 simultaneous clients all
answered in 0.06 s; a port already taken at start is retried once a second
and bound 0.7 s after it was freed (`robustness.txt`).

Frame pacing (`host-pacing.txt`, `tools/companion/probe/host-pacing.sh`). The
host build has no `frames.csv` (that file is the Switch host's), so the probe
records the time between two host hooks. Windowed runs under Xvfb paced to
59.73 fps, 1800 frames from power-on, frames 480-1379 compared, three rounds
interleaved: A no thread, B thread idle, C thread and 100 requests/s, D thread
and requests as fast as possible (3,700-5,900 a second).

| Late frames (dt over 17.5 ms) of 900, p99 dt ms | round 1 | round 2 | round 3 |
|---|---|---|---|
| A, no thread | 1 (16.95) | 35 (20.69) | 2 (17.01) |
| B, thread idle | 4 (17.02) | 16 (18.56) | 5 (17.05) |
| C, 100 requests/s | 105 (37.49) | 4 (17.08) | 3 (16.99) |
| D, 3,700-5,900 requests/s | 178 (43.24) | 8 (17.41) | 6 (16.99) |

Reading: the mean was 16.74 ms in every run. A2, B2, C1 and D1 are outliers
(16-178 late frames against 1-8 elsewhere); this script does not record the
host's load (the Ryujinx harness does), so I take them as interference from
other jobs on the host, not as the thread's doing: C1 and D1 carry the heaviest
load and A2 has no thread. In the other eight runs the counts are A 1-2, B 4-5,
C 3-4, D 6-8 of 900: a thread may cost a few late frames in 900 (under 1%), 100
requests/s is not distinguishable from an idle thread, and 40 times that rate
adds a few more. Three rounds do not bound it tighter. The host is not the
console: this shows only that the server leaves the game thread's time alone;
the console's number is the next section.

### 3.2 NRO under Ryujinx

Environment as the brief: `RYU_BIN=.../Ryujinx RYU_ROOT=.../esmeralda-ryu
RYU_SEED=.../emerald-ryu`, every run under `flock /tmp/esmeralda-ryujinx.lock`
(`tools/companion/probe/ryu-probe.sh`, `ryu-series.sh`). `args.txt`:
`--companion-probe 38480`.

**Does Ryujinx expose the guest's listening socket to the host? Yes.** The
guest's `bind(0.0.0.0:38480)` is a real host socket. From Linux, while the game
ran (`ryujinx-curl.txt`):

```
t=18 curl_rc=0 ok frame=5   http=200      (the first answer; curl_rc=7 before the guest listens)
t=19 curl_rc=0 ok frame=47  http=200
t=30 curl_rc=0 ok frame=666 http=200
```

It also answered through the host's LAN address (the one nifm reported), so a
phone on the Wi-Fi would reach a guest in Ryujinx. An event stream (`GET
/events`, ten `data:` events 200 ms apart) arrived in real time, one event per
200 ms from the guest. The guest log shows the whole lifecycle:

```
companion: socketInitialize ok          (16 KiB fixed TCP buffers, one session)
companion: nifm ip a.b.c.d mask 255.255.255.0, gethostid a.b.c.d, link type 1 strength 3 status 4
companion: listening on 0.0.0.0:38480
companion: client 127.0.0.1: "GET / HTTP/1.1" (request 1)
companion: stopped: 12 served, 0 errors, 1 rebuilds
companion: thread joined (rc=0x0) and closed (rc=0x0)
heap probe (final): 1 region(s) ..., 0 borrowed
```

and the four borrowed regions before cleanup are the same four with the probe
off (A1) and on (B1, C1): the thread stack does not leak (0xD401 safe).

**Frame pacing in the NRO** (`ryujinx-frames.txt`, `frames.csv` through
`tools/frame-stats.py`, 3,500 frames at 1x from power-on: intro, title, new
game, Birch's speech; handheld). A no probe, B probe idle, C 100 requests/s for
40 s, D requests as fast as the guest answers (138-220 a second: each request
costs milliseconds in the emulated guest and the server takes one at a time).

| Run (host load) | fps | p99 dt ms | late > 17.5 ms | late, frames 1300-3500 |
|---|---|---|---|---|
| A1 no probe (40% busy) | 59.727 | 17.204 | 27 | 18 |
| A2 no probe (30%) | 59.727 | 16.789 | 16 | 11 |
| B1 idle (38%) | 59.727 | 17.828 | 43 | 11 |
| B2 idle (33%; a 150 ms stall at frame 812) | 59.310 | 17.538 | 36 | 17 |
| C1 100 req/s (37%) | 59.727 | 17.092 | 22 | 14 |
| D1 max rate (34%) | 59.727 | 17.187 | 17 | 6 |
| C2, D2 (host saturated by other jobs) | 41.0, 58.8 | not comparable | | |

Reading: every run on an unsaturated host kept 59.727 fps. The late frames
are the same few game events in every run (frames 1172 and 1197, a scene change,
cost 20 ms in A too) and the spread inside A alone (11-18 in the steady window)
covers B, C and D. B has more late frames than C and D over the whole run, which
the extra load would not explain; it is not repeated in the steady window and I
take it as noise, not as a cost of the thread. Two rounds are too few to bound a
few tenths of a millisecond: the gate in phase 2 is the interleaved A/B runs of
`tools/nx-g2-ab.sh` on an idle host with `companion_ms` in `frames.csv`.

Not answered by Ryujinx: HOME, sleep and Wi-Fi loss (section 3.3), the radio's
power, a real A57's cost per request, and the socket memory (Ryujinx reported
+0 KiB of process memory for `socketInitialize`, so the console's figure is
UNVERIFIED).

**Lessons the probe gives the design** (`robustness.txt`): one thread that
handles one connection at a time is delayed 500 ms by a client that connects
and says nothing, and 1.7 s by one event stream; the real server must be a
non-blocking poll set. Garbage and half requests did not hurt it, a reset
connection did not either, and 200 simultaneous clients were all answered.

### 3.3 Address, HOME, sleep, Wi-Fi

- Address: `gethostid()` (libnx `resolver.c`, calls `nifmGetCurrentIpAddress`
  and returns the address in network order, or `INADDR_LOOPBACK` when there is
  none) and `nifmGetCurrentIpConfigInfo` (address, mask, gateway, DNS) both
  exist in libnx 4.12 (the pinned image). Measured in Ryujinx: both returned
  the host's LAN address and /24 mask, link type 1, strength 3, status 4
  (connected), even with `enable_internet_access` false in Ryujinx's config.
- HOME and sleep: no emulator models them, and a web search of Switchbrew and
  the libnx headers found nothing on what happens to a `bsd:u` listener when
  the process is suspended (UNVERIFIED). The design assumes the
  worst: connections die, the listener may die, the address may change on
  wake. The probe logs `address`, `applet focus` and `operation mode`
  changes every 2 s and rebuilds the listener on any `poll`/`accept` error,
  so one OLED session answers it (section 9).
- Wi-Fi loss: `nifmGetCurrentIpAddress` fails (`nifmGetInternetConnectionStatus`
  fails with 0xd46ed when neither connecting nor connected, libnx header);
  the page shows "no network" on the console and the old URL is dead until
  the address returns, possibly a different one.

### 3.4 The first console test (2026-12-19): the page came up without its style

The owner's first test of v1 on the OLED (NRO c6ee378, `logs/20261219-004505/boot.log`): the
phone's Chrome showed the page's text with no style and nothing live. The log: net up, the
address, `listening`; then one `client ... connect path=/` per page load and `stats 60s:
requests=1 events=0`; no `reject`, no `error`, and not one request for `/app.css`, `/app.js`,
a font or `/api/*`. The server answered the document and then saw nothing of the browser's
other connections.

What was checked, and what was not:

- **Not reproducible in Ryujinx.** The same NRO, a phone-sized headless Chrome (user agent and
  all), the page loaded from the LAN address and from loopback: the document, the stylesheet, the
  script, the fonts, `/api/state` and `/api/events` all asked for, answered 200 and finished, the
  page styled and live, eight `connect` lines in the guest's log
  (`tests/companion/browser-nx.py`, run before the fix). The server's logic (the document whole,
  `Content-Length`, `Connection: close`, linger, the CSP) is not the cause, and neither are the
  browser's rules about the address, the CSP or the Host header.
- **The cause that fits every line of the log**: the console's socket driver was given buffers
  for one socket. `companion_os_net_up` set `SocketInitConfig.sb_efficiency = 1` (libnx: "number of
  buffers for each socket", standard values 1 to 8) with fixed 16 KiB TCP buffers, because the
  phase 1 probe ran in Ryujinx, which does not model a socket budget. On the console the bsd service
  hands out its transfer memory to sockets in units of that count: with one, the first connection
  of a page load takes it, and the browser's next connections (a browser opens its stylesheet and
  script connections together, before the first has closed) are never accepted at the TCP level: no
  accept, no reset, nothing in our log, and the phone waits. After the first connection is gone
  (or after the listener is rebuilt by toggling COMPANION) the next page load's document is served
  again: the three loads in the log each served exactly one. This is inferred from the log and
  libnx's header; **it is not verified on a console** (no emulator models it): the fix is made so that
  the next test shows it either way (below).
- **The fix.** The server keeps its own open sockets under a budget it states
  (`COMPANION_SOCKET_BUDGET` in `companion_net.h`: the listener, 4 clients, 2 connections
  lingering after their answer, and the one being accepted: 8, libnx's "standard" maximum), and the
  Switch's socket driver is given buffers for that many (`sb_efficiency = COMPANION_SOCKET_BUDGET`,
  658 KiB of transfer memory). Lingering connections were 16; they are 2, so a burst or a page load
  cannot hold more sockets than the budget. The test that fails without the fix:
  `tests/companion/net/test_net.py budget`, where the driver counts the sockets the server thread
  opens and closes (`--wrap=socket,accept,close`) through page loads of seven parallel connections, a burst of
  200 idle connections and 200 that leave at once, and the peak must not pass the budget: 22 with v1's
  limits (it fails against a budget of 1), 8 now. And the real-browser tests, which pass before and
  after and are there so a page that does not come up cannot pass a gate again:
  `tests/companion/e2e.py` step 4 (host build) and `tests/companion/browser-nx.py` (the NRO in
  Ryujinx), both through `browser_lib.py` and `tools/companion/browser-check.mjs`.
- **What the next console test will show** (`boot.log`): `companion: sockets: buffers for 8 ...`
  after `net up`; one `connect path=` line for each of `/`, `/app.css`, `/app.js`, the fonts and
  `/api/*` per page load; and the minute's line now has `accepts=N` (connections accepted) and
  `peak_sockets=P/8`. If the page is still unstyled with `accepts` equal to the number of page loads, the
  browser's connections are not reaching the console (a network or browser rule, not the server): the
  phone's Chrome version and what `chrome://net-export` or a desktop browser on the same Wi-Fi shows
  would be the next step.

## 4. Design: the data shape first

Who owns what (one owner each; nothing is shared except the mailbox and a few
atomics: on/off, address and port, last request time, counters):

| State | Owner | Others |
|---|---|---|
| Game state (pret globals) | game thread | nobody reads it |
| The snapshot text (JSON, UTF-8, names already in the chosen language) | game thread builds it | server reads the published copy |
| Sockets, clients, per-client send state | server thread | nobody |
| Console address, link state | server thread (nifm poll) | game thread reads one atomic for the OPTION row |
| Settings (on/off, language, QoL gates) | `settings.c` on the game thread | the server never reads them; the snapshot carries what it needs (`lang`) |
| Log | `nx_host_log` (any thread) | |

The game thread never waits for the network: it writes into a free slot of a
triple buffer and publishes with one release store (wait-free). The server
never touches pret: it only moves bytes and answers from `const` tables.

### 4.1 The snapshot (wire format v1, the contract)

One JSON object, compact (no whitespace), UTF-8, at most 12 KiB (8 KiB in v1; typical 4-7
KiB), built on the game thread. `v` is the major schema version (additive
changes keep it; the page says "update the page" when it sees another major).
`seq` counts published snapshots; one is published only when the text after
`seq` changed, and the page uses `seq` as the SSE `id`. A section the game
cannot show yet is `null` (no save blocks yet, scene `title`: everything but
`v`, `seq`, `lang`, `scene` and `types` is `null`). Numbers are integers.
Strings are the names the game itself shows, already in the language of
`lang` (`PortText` and the catalogs; species names and nicknames are the same
in both), converted from the game's charmap to UTF-8 and JSON-escaped.

```json
{"v":1,"seq":412,"lang":"pt-BR","scene":"battle",
 "types":["NORMAL","LUTADOR","VOADOR","VENENO","TERRA","PEDRA","INSETO","FANTASMA","ACO","???","FOGO","AGUA","PLANTA","ELETRICO","PSIQUICO","GELO","DRAGAO","SOMBRIO"],
 "trainer":{"name":"MAY","gender":"F","id":12345,"money":3200,"badges":[1,1,1,0,0,0,0,0],
            "play":[12,34,56],"dex":{"seen":87,"owned":42}},
 "where":{"map":"ROTA 104","mapsec":24},
 "party":[{"slot":0,"icon":280,"egg":false,"species":280,"name":"RALTS","nick":"Kira","lv":12,
           "hp":34,"max":36,"status":"","gender":"F","item":"Oran Berry","types":[14],
           "ability":"Synchronize","nature":"Timid",
           "stats":{"atk":14,"def":12,"spa":22,"spd":20,"spe":25},
           "moves":[{"n":"Growl","t":0,"pp":40,"max":40}]},
          {"slot":1,"icon":412,"egg":true}],
 "battle":{"kind":"wild","double":false,
           "you":[{"slot":0,"icon":280,"name":"RALTS","nick":"Kira","lv":12,"hp":34,"max":36,
                   "status":"","gender":"F","moves":[{"n":"Growl","t":0,"pp":40,"max":40}]}],
           "foe":[{"icon":263,"name":"ZIGZAGOON","lv":3,"bar":48,"status":"","gender":"M"}]},
 "bag":{"items":[{"n":"Potion","q":5}],"balls":[],"tms":[{"n":"TM28","q":1,"mv":"Dig"}],
        "berries":[],"key":[{"n":"Acro Bike"}]}}
```

Fields:

- `scene`: `title` (no save blocks yet: the intro, the title, the continue
  screen), `field` (the overworld and every menu over it) or `battle`
  (`gMain.inBattle`). `lang` is `en` or `pt-BR`. `types` is the 18 type names
  (`gTypeNames` through `PortText`), indexed by type id; every other type
  field is an id into it.
- `trainer`: the trainer card. `name` (up to 7 characters), `gender` `M` or
  `F`, `id` the 16 bits the card shows, `money`, `badges` eight 0/1 in order,
  `play` hours, minutes, seconds as the card shows (`999,59,59` capped),
  `dex` `{seen, owned}` as the card counts them (the Hoenn or the National
  count by the card's own rule), or `null` until the player has the Pokedex.
- `where`: `map` is the map name the game's area popup shows (secret bases
  and the special cases as `GetMapName` does) and `mapsec` the region map
  section id. No coordinates.
- `party`: the live party, `[]` while it is empty, up to 6 entries in order.
  Every entry has `slot`, `icon` (the id for `/api/icon/<icon>`: the icon
  species, so an Unown letter has its own, an Egg is 412) and `egg`. An egg
  has nothing else. A Pokemon also has `species` (internal number), `name`
  (the species name), `nick` (its nickname; equal to `name` when not
  renamed), `lv`, `hp`, `max`, `status` (`""`, `SLP`, `PSN`, `PAR`, `BRN`,
  `FRZ`; Toxic is `PSN`), `gender` (`M`, `F` or `""`), `item` (the held
  item's name or `""`), `types` (one or two type ids, one when both are the
  same), `ability`, `nature`, `stats` (the five stats the summary shows) and
  `moves` (1 to 4 of `{n, t, pp, max}`: name, type id, PP, PP with PP Ups;
  Hidden Power's `t` is Normal unless `qol_summary_ivs` is ON, section 5.2).
  Only with `qol_summary_ivs` ON a Pokemon also has `ivs` and `evs`
  (`{hp, atk, def, spa, spd, spe}`); with it OFF the keys are absent.
- `battle`: only while `scene` is `battle`, else `null`. `kind` is `wild`,
  `trainer`, `safari` or `other` (Frontier and the like), `double` the
  format. `you` are the player's own battlers, each `slot` (party index),
  `icon`, `name`, `nick`, `lv`, `hp`, `max`, `status`, `gender` and `moves`
  from the battler (`{n, t, pp, max}`). `foe` is each opposing battler the
  game has drawn: `icon`, `name`, `lv`, `bar` (HP as the 48-pixel bar the game
  draws, 0 to 48), `status`, `gender`; `foe` is `[]` until the game has
  put the foe's health box on screen. Only with `qol_move_effectiveness` ON,
  each foe also has `types` (type ids) and each move of `you` has `eff`, one
  number per foe in the order of `foe` (0 neutral, 1 super effective, 2 not
  very effective, 3 no effect, 4 status move: the codes of the in-game icon,
  which ignores abilities). With it OFF those keys are absent.
- `bag`: `items`, `balls`, `tms`, `berries`, `key`, the five pockets in the
  game's order, each a list of `{n, q}` (`q` the count; key items have no
  `q`; a TM or HM has `mv`, its move's name). A pocket with nothing in it is
  `[]`.
- When the text would pass 12 KiB, `bag` becomes `null` and `"truncated":true`
  is added (after `bag`); nothing else is ever dropped.

v1.1 additions (all additive: `v` stays 1; the schema is `docs/companion.schema.json`):

- `frame`: the player's FRAME TYPE, 0 to 19 (`optionsWindowFrameType`), `null` on the title screen;
  `/api/frame/<frame>` serves its nine tiles.
- `trainer.pic`: the trainer card's picture (`FacilityClassToPicIndex` of Brendan or May, 71 or 72),
  `/api/trainer/<pic>`; `trainer.stars`: the card's stars, 0 to 4 (Hall of Fame, every Hoenn species but
  Jirachi and Deoxys, the museum's paintings, every Frontier symbol: what `trainer_card.c` counts),
  the card's tier.
- party and battle entries: `icon` is also the id of the Pokemon's front picture,
  `/api/front/<icon>`, and `"pal":1` (only when set) says the game draws it with its other palette,
  `/api/front/<icon>s`. A held item has `iid` (the item id, `/api/item/<iid>`); every bag row has `id`.
- party Pokemon (not eggs), once `FLAG_SYS_POKENAV_GET` is set: `cond`, `[cool, beauty, cute, smart,
  tough, sparkles]`, the five conditions in the PokeNav graph's 32 steps (0-31) and its sparkles (0-9).
- `where.area` (once the Pokedex is the player's): `[{"s":species,"n":name,"c":0|1}]`, the species of
  this place the Pokedex has SEEN, in the order of the encounter tables, `c` 1 when also caught; at most
  24. Nothing else about the place's species is ever sent (section 5.2).
- battlers (yours and the foe's), only while any is not 0: `st`, `[atk, def, spa, spd, spe, acc, eva]`,
  each -6 to +6, as of the game's last question to the player.

Never in it (section 5.2): anything of the foe but the fields above, an
egg's species or moves, friendship, personality, trait values, TID/SID, the
clock, save contents.

When it is sampled: every sixth frame at 1x (about 10 Hz), scaled by the
speed step so it stays near 10 Hz of wall time, from `host_frame` right after
`trace_frame`. Change detection is `strcmp` of the text after `seq` against
the last published one. With no client connected (no request in 5 s, an
atomic the server sets) the game thread skips the sample entirely; the server
holds a request until the game has sampled after it arrived (at most 400 ms),
so a first paint is never stale.

Cost per sample (to be measured: a `companion_ms` column in `frames.csv`):
about 150 `GetMonData` calls (each decrypts and re-encrypts 48 bytes) and 2-5
KiB of text, so roughly 0.1-0.3 ms on the console once per six frames, against
a frame of 16.74 ms in which the game thread's own work is under 1 ms
(`docs/NX_GAME.md`, G6). Acceptance: p99 of the sample under 0.5 ms on
Ryujinx and no change in G2's p99.

### 4.2 Two shapes

**Shape A, "mirror and decode on the server thread".** The game thread copies
raw structs (party 600 B, `gBattleMons` 352 B, save-block fields, bag counts)
into a seqlock-protected mirror; the server thread decodes the mirror
(`GetMonData` on its own copy of each `struct Pokemon`, `PortText` for names)
and writes the JSON per request or push.

```c
struct CompanionMirror {                  /* POD, ~3 KiB, game thread writes */
    uint32_t seq;  uint8_t scene, lang, qol_ivs, qol_effect;
    struct Pokemon party[6];  uint8_t party_count;           /* still encrypted */
    struct BattlePokemon mons[4];  uint8_t party_index[4], battler_count;
    struct CompanionCard card;  struct CompanionWhere where;  struct CompanionBag bag;
};
void companion_publish(const struct CompanionMirror *m);     /* game: seqlock write */
bool companion_read(struct CompanionMirror *out);            /* server: seqlock read, retry */
size_t companion_json(const struct CompanionMirror *m, char *out, size_t cap); /* server */
```

**Shape B, "build the wire text on the game thread, the server only moves
bytes".** The game thread decodes, resolves names in the chosen language,
writes the JSON into a free slot of a triple buffer and commits it. The
server thread knows HTTP, sockets and the mailbox, and nothing about pret.

```c
/* companion.h: all the rest of the platform sees */
int  companion_init(void);                     /* after load_rom_assets; starts nothing when off */
void companion_frame(uint32_t frame);          /* game thread, in host_frame, ~10 Hz sampling */
void companion_shutdown(void);                 /* before frame_shutdown: stops, joins, threadCloses */
void companion_set_enabled(bool on);           /* settings apply callback; stop is asynchronous */
int  companion_address(char *out, size_t n);   /* "192.168.1.5:8765", "" when none (OPTION row) */

/* companion_mailbox.h: the only thing the two threads share */
struct companion_doc { uint32_t seq, size; char json[COMPANION_JSON_MAX]; };   /* 12 KiB */
struct companion_doc *companion_mailbox_begin(void);          /* game: the free slot */
void companion_mailbox_commit(struct companion_doc *d);       /* game: release store */
const struct companion_doc *companion_mailbox_latest(uint32_t after_seq);   /* server: acquire */

/* companion_net.h: server thread, no pret headers */
struct companion_net_cfg { unsigned port; size_t (*icon)(unsigned species, uint8_t *out, size_t cap);
                           void (*log)(const char *line); };
int  companion_net_start(const struct companion_net_cfg *); void companion_net_stop(void);
```

Files: `platform/companion.c` (lifecycle, sampling, the toggle),
`companion_state.c` (the only file that includes pret headers: reads state,
builds the JSON, the charmap-to-UTF-8 table, `companion_icon`),
`companion_json.c` (a 100-line fixed-buffer JSON writer),
`companion_mailbox.c`, `companion_net.c` (BSD sockets, HTTP, SSE; shared by
host and Switch), `companion_os_nx.c` / `companion_os_host.c` (thread start
and join, the address, applet focus, battery: about 80 lines each),
`companion_web.c` (generated from `web/companion/*` by
`tools/companion/embed.py`).

| | A: mirror, decode on the server | B: build on the game thread (recommended) |
|---|---|---|
| Game thread, per sample | one 3 KiB `memcpy` (a few us) | decode + JSON (0.1-0.3 ms, inferred) |
| pret code on a foreign thread | yes: `GetMonData` on a copy, `StringCopy`, `PortText`, type and name tables | none |
| Known thread hazards | `PortText`'s lazy init (needs a patch), `GetMonData`'s side effects (`gLastUsedAbility`, Bad Egg marking) if anything else slips in, save-block re-keying (money, bag counts must be decoded on the game thread anyway) | none: the mailbox is the only shared object |
| Language | per client possible; names re-resolved per request | one language per snapshot (what the game shows) |
| Work with no client | mirror copy still runs | skipped when nobody is watching |
| Tests | decode logic only runnable inside the game build | JSON checked by schema on the host with no sockets; the network code is pure C and runs against a fake mailbox |
| Future pret patches | any patch that adds a global to `GetMonData` silently breaks it | cannot break it |
| Memory | mirror 3 KiB x2 + server JSON buffers | 3 x 12 KiB mailbox + per-client 12 KiB (max 4) |

**Recommendation: B.** It keeps pret on the one thread that owns it, so the
thread-safety audit that A needs (and cannot prove with the gates) does not
exist; the network layer has no game dependency and can be tested and fuzzed
alone; the cost sits in one measurable place. A's only advantages (a cheaper
sample, per-client language) are not needed: the sample is 0.1-0.3 ms at 10 Hz
and one language, the one the game shows, is the point of a second screen.

### 4.3 Transport: SSE, with a polling fallback

| | Polling `GET /api/state` | **SSE `GET /api/events`** | WebSocket |
|---|---|---|---|
| Phone browsers | everywhere | everywhere (EventSource) | everywhere |
| Server in C | trivial, connection per request | non-blocking poll set, per-client buffer (about 100 lines more) | adds SHA-1 (we have `platform/sha1.c`) + base64 + frame masking |
| Latency | the poll interval (1 s) | next sample (100 ms) | same |
| Reconnect | none needed | built in (`EventSource` retries, `retry: 2000`, `Last-Event-ID`) | page code |
| After HOME, sleep, Wi-Fi loss | a fresh connection each time | the dead connection errors and the page reconnects | page code |
| Needed for v1 | fallback | **primary** | only when the phone sends input (v2) |

Pick SSE with `/api/state` as the page's first paint and fallback (the page
polls every second if `EventSource` is missing or fails three times). The
server sends the latest snapshot on connect, then one `data:` event per new
`seq` (coalescing: a slow client skips versions, never queues them), plus every
15 s a block with a `: ping` comment (so dead peers show as write errors) and a
named `hb` event (the page sees a heartbeat; `EventSource` ignores comments). At most 4
clients; the fifth gets `503`. No dynamic allocation after start: 4 x 12 KiB
send buffers and one 2 KiB request buffer per connection in the header phase.

HTTP surface, a fixed table (no path ever reaches a file system):

| Route | Answer |
|---|---|
| `GET /`, `/app.js`, `/app.css`, `/fonts/*.woff2`, `/licenses.txt`, `/keepawake.*` | embedded bundle (every file of `web/companion/`), `Content-Security-Policy: default-src 'self'; img-src 'self' data: blob:; frame-ancestors 'none'` |
| `GET /api/state` | latest JSON, `Cache-Control: no-store` |
| `GET /api/events` | SSE |
| `GET /api/icon/<species>` | 1056 bytes: 32 B palette + 1024 B tiles, from RAM, `no-store` |
| `GET /api/frame/<0-19>` | 320 B: palette + the 9 tiles of a window frame (v1.1) |
| `GET /api/front/<id>[s]` | 2080 B: palette + 64x64 pixels of a front picture, `s`: its other palette (v1.1) |
| `GET /api/item/<id>` | 320 B: palette + 24x24 pixels of an item icon (v1.1) |
| `GET /api/trainer/<id>` | 2080 B: palette + 64x64 pixels of a trainer picture (v1.1) |
| `GET /api/health` | `{"v":1,"up":S}` |
| other paths | 404; other methods 405 (v1 is read-only) |

Requests: request line up to 1 KiB, headers up to 2 KiB, 2 s to finish them,
all sockets non-blocking so one slow client cannot hold the rest (the probe
shows why: it handles one request at a time and a client that sends nothing
holds it for 500 ms).

## 5. The v1 product

### 5.1 Screens (3DS-style: tabs, one screen at a time)

| Screen | Content | Why |
|---|---|---|
| **Party** (home) | six cards: icon, nickname and species, level, gender, HP bar and numbers, status, held item, ability, nature, four moves with type pill and PP | the 3DS second-screen core; everything is on the game's summary screen |
| **Battle** (a tab that opens by itself while `scene` is battle) | your active Pokemon as the healthbox shows it; the foe: name, level, gender, status, HP as the 48-pixel bar (as `bar` 0-48 and a colour), battle kind (wild or trainer); your moves with PP | only what the screen shows |
| **Where** | map name in the chosen language | the map name is on screen in the area popup; coordinates are left out (they change every step, which would push an event per step, and the game shows none) |
| **Trainer** | name, ID, money, badges, play time, Pokedex seen and owned | the trainer card |
| **Bag** | pockets with item name and count (TMs with their move) | the bag screen |

Later (not v1): the roadmap in section 8. **Input from the phone** would be
virtual buttons through an authenticated `POST` into a ring that `input.c`
reads at the frame boundary (v2, which will exist; needs the PIN of 5.6).

### 5.2 Never reveal what the game does not show

- Foe: no IVs, EVs, nature, held item, ability, moves, PP, exact HP
  or stats; only name, level, gender, status and the 48-pixel bar. The foe is
  shown only after the game has drawn it (its health box sprite is in use and
  visible, section 1.1), because `gEnemyParty[0]` is filled earlier. The trainer's unsent Pokemon are not listed.
- Eggs: no species, no moves, no hatch counter beyond the summary's four words.
- Your own Pokemon: species, level, HP, moves, PP, item, ability and nature
  are on the summary screen. **IVs and EVs are sent only while the QoL toggle
  `qol_summary_ivs` is ON** (and then only for your own Pokemon), under the
  JSON keys `ivs` and `evs`; with it OFF the keys are absent, not zero. **Hidden Power's
  real type is shown only with the same toggle ON** (as
  `pokemon_summary_screen.c:3595-3613` does); otherwise the move shows
  `gBattleMoves[move].type`, Normal, as the vanilla move menu does.
- Move effectiveness (and the foe's types it needs) only while
  `qol_move_effectiveness` is ON; it ignores abilities, as the QoL icon does.
- Status: held while the animation runs (section 1.1), so the phone does not
  show it before the icon does.
- Friendship, personality, TID/SID, the clock, the RTC offset, save contents
  and the SD folder are never in the JSON.

v1.1:

- **Pictures** are the ones the game draws, nothing more. A Pokemon's front picture uses the palette
  the game draws it with (`pal`), the foe's included, since its picture is on the game's screen before
  its health box. The player's trainer picture is the one on the trainer card.
- **IVs, EVs and the hexagon** only with `qol_summary_ivs` ON, only for your own Pokemon: the foe has no
  such data in the snapshot to draw.
- **Contest conditions** only once the PokeNav is the player's, never for an Egg, quantized to what the
  PokeNav's graph can draw.
- **The Area strip** is the Pokedex's AREA screen read the other way round: only species the player has
  SEEN, only once the Pokedex is theirs, Wynaut hidden as the game hides it, the nine Altering Cave tables
  reduced to the current one. A species not seen is not named, counted or hinted at (`expect_area.py`
  checks it against the save's own Pokedex bits and pret's tables).
- **Stat stages** are the running total of messages the player has read, sent at the game's next
  question, never before the message that says them.

Owner decisions on these choices are in section 10.

### 5.3 Sprites and icons

v1 includes the **party icons** (32x32, two frames, animated on the page with
a CSS step animation). `GET /api/icon/<species>` copies 32 B of palette and
1024 B of tiles from `gMonIcon_*` / `gMonIconPalettes` (RAM, immutable after
boot, no ROM read, no encode); the page's 25-line decoder draws them on a
canvas with `image-rendering: pixelated`. The response is `no-store`, so a
phone keeps no copy of game art. The web bundle contains none, and the leak
check cannot see them because they never exist in the NRO. If time is short,
the icons are the first thing to cut: the cards work with text and type
colours only (CSS).

v1.1 adds the same kind of picture, all from the game's RAM at runtime and `no-store`, none in the
bundle or the repo: the window frame (9 tiles; the page builds a 24x24 image, a blob URL, and the
panels' `border-image` shows it at one CSS pixel per game pixel), the front pictures (64x64, LZ77 in
the game's tables, decoded by `companion_lz.c` on the server thread, so the page's decoder is the same
for every picture), the item icons (24x24) and the trainer's picture (64x64). Every one is tested
byte for byte against what pret's own `gbagfx` makes of the same PNG (`tests/companion/art.py`:
25 pictures and the refusals; and every one of the game's 437 front pictures in both palettes, 376 item icons,
93 trainer pictures and 20 frames decodes: a gdb pass found seven species whose still picture holds two
64x64 frames, 8192 bytes, of which the game shows the first, and `companion_lz77_prefix` decodes it). `?art=off` on the page asks for none of them and draws placeholders:
the committed evidence is made that way (section 6), so the repo holds no screenshot of the game's art.

### 5.4 Settings and the address

- `PORT_SETTING_COMPANION` (values `off`, `on`), key `companion`, default
  OFF, placed after `PORT_SETTING_QOL_PARTY_RELEARN` and before
  `PORT_BIND_A`; `kSettings` entry with an `apply` callback that calls
  `companion_set_enabled`. At OFF there is no thread, no `socketInitialize`,
  no nifm session, and the sampling call returns at its first line.
- It lives on the **PORT page** (page 2), not on the QOL page: QOL rows change
  the game, this is a service of the port, next to SCREEN, FILTER and
  LANGUAGE. Two rows after RESET BUTTONS: `COMPANION  OFF/ON` (PT-BR label
  `SEGUNDA TELA`) and a display-only ADDRESS row (the cursor skips it) showing
  `192.168.1.5:8765`, `STARTING`/`INICIANDO` or `NO NETWORK`/`SEM REDE`, redrawn
  by itself four times a second when its text changes. With the cursor on
  COMPANION the header shows the warning "ANYONE ON THE WI-FI CAN WATCH" ("QUEM
  ESTA NO WI-FI PODE VER") in place of the title. The page scrolls (nine rows,
  seven shown) and the list moves so the address stays under the toggle.
- The address is text, and since v1.1 also a QR code: while the PORT page's cursor is on COMPANION
  and the server listens, the host overlay that draws the speed digits (`platform/qr_overlay.h`,
  `nx_host.c` `draw_frame`, `video_sdl.c`) draws `http://A.B.C.D:PORT/?theme=auto` at the right edge of
  the game's picture on a white quiet zone, 6 px modules on a 720p frame (8 px on 1080p, 1 px on the
  host's 284x160 target), never through the GBA screen. The page asks once a frame
  (`PlatformCompanionQrWanted`, patch 0272) and the code goes 250 ms after the last ask; the encoder is
  Nayuki's QR Code generator (MIT, `platform/qrcodegen.c`, unchanged, attribution in `THIRD_PARTY.md`);
  the log says `companion: qr shown 29x29 modules` and `qr hidden`. The console has no theme setting,
  so the theme in the URL is `auto` (the page follows the phone) unless `args.txt` or the host's
  command line says `--companion-theme day|night|sun`.
- Port: 8765, then 8766-8774 if taken; the address row shows the one bound.

### 5.5 Language

The snapshot's `lang` is `PORT_SETTING_LANGUAGE` at sampling time, and every
name in it is already in that language (`PortText` and the catalogs on the
game thread; species names and nicknames are the same in both). Changing
LANGUAGE in OPTION changes the next snapshot's text, so the page follows with
no code. The page's own labels (tab names, "HP", "No network") are two small
tables in the bundle, picked by `lang`. They are ASCII/UTF-8 and cannot collide
with ROM text (section 2.6).

### 5.6 Security

LAN only, read-only, no PIN in v1:

- the value at risk is a party list and a map name; the toggle is OFF by
  default and its row warns about shared Wi-Fi;
- a peer must be on the console's subnet (nifm gives address and mask) or
  loopback (host and Ryujinx tests), else `403`; the `Host` header must be the
  console's address, `localhost` or `127.0.0.1` (stops DNS rebinding from a
  page on the phone); `Origin` is never allowed in CORS (no
  `Access-Control-*` headers);
- routes are a fixed table of embedded buffers and RAM-backed icons; the code
  never opens a file for a request, so the save and the SD cannot be exposed
  by a bug in path handling;
- limits: 4 clients, 1 KiB request line, 2 s header deadline, fixed buffers,
  no allocation after start;
- when input from the phone arrives (v2, which the owner decided on 2026-12-18
  will exist) a PIN becomes mandatory: the player sets it, the page asks for it
  once and sends a per-session token it gets in exchange (random at enable time,
  sent as a header), and writes are `POST` with that header only. The read-only
  pages stay open to the subnet as in v1.

### 5.7 Logging

All through `nx_host_log` (boot.log) on the Switch and stderr on the host,
prefix `companion:`; the evidence scripts redact addresses (to 192.0.2.7).

```
companion: enabled port=8765 via=settings|boot|option      companion: disabled
companion: net up (socket init ok, nifm ok)                 companion: applet focus=1 mode=0
companion: address A.B.C.D/N  |  address none               companion: listening 0.0.0.0:8766
companion: client A.B.C.D connect path=/api/events clients=1/4
companion: client closed reason=eof|error|ping|stalled|server served=N bytes=B
companion: reject A.B.C.D reason=subnet|host|full|method|bad-request|timeout
companion: reject A.B.C.D reason=path path=/favicon.ico      (a 404: the path asked for, printable ASCII, at most 40 characters)
companion: error op=accept errno=N; listener rebuilt (n=3)   companion: address changed; listener rebuilt
companion: error op=recv errno=104; client A.B.C.D dropped
companion: publish seq=412 bytes=3811 build_us=180          (the first 20, then one a minute)
companion: stats 60s: requests=R events=E accepts=A clients=C peak_sockets=P/8 build_us_max=U battery=87% charging=0
companion: stopped: S served, E errors, R rebuilds          companion: thread joined (rc=0x0) and closed (rc=0x0)
```

Connect, reject and error lines are rate-limited per kind (the first 20, then
one a minute). `battery` is psm's on the Switch and `n/a` on the host.

A `reject ... reason=path` names the path since 2026-12-19: the owner's first v1.1 console test had three of them and the log could not
say what they were (they came 32, 64 and 111 s after the page loaded, not with it, so they were not the browser's probes for a
favicon, which are made at load). The page declares its own icon, an inline PNG of its gem (`tools/companion/icon.py`), so a browser
has an image to show and no reason to ask for `/favicon.ico`; the `path=` of the next `boot.log` says what the three were. A 404 for a
route the server has but an id it has no picture for (`/api/front/9999`) is logged with its route and id.

### 5.8 Charmap to UTF-8

A generated table (from the patched `charmap.txt` by
`tools/companion/gen_charmap.py`, so the accents and the game's `ã Ã õ Õ`
cannot be mistyped) maps one byte to one UTF-8 sequence; the converter stops at
0xFF, drops `F7..FD` control codes with their arguments (lengths from
`GetExtCtrlCodeLength`, `string_util.c:664`), and turns a Japanese-language
nickname (JPN/ENG wrapper, `pokemon.c:3772`) into `?`. It is game-thread only
code with no globals, so the unit test runs on the host over every name table.

### 5.9 Visual direction ("3DS shell, Gen 3 soul")

Decided by the owner from a research note (the 3DS games' bottom screens and
Emerald's own look; the note and its raw notes are not in the repo). The page
takes the structure of the 3DS lower screen and the content skin of Emerald,
drawn with original CSS and SVG only:

- Shell: a gem status light (live, reconnecting, no game) with the place name
  and "last update Ns ago" when the link is not live; a bottom rail of five
  round color-coded tabs (Party, Battle, Where, Trainer, Bag) with one accent
  each (the Bag's follows the trainer's gender); big rounded panels and capsule
  chips.
- Content: slate-teal beveled panel frames, a pixel face (Pixelify Sans, and
  Silkscreen for chip labels) for names and numbers, Nunito for text; HP bars
  of 48 hard steps with the game's thresholds (green above 24, yellow 10-24,
  red 1-9 with stripes and a LOW label, so color is never the only cue), type
  and status chips with their words, a red bobbing "more" arrow, olive-to-mint
  stripes behind the party, amber fainted cards.
- Themes from one block of CSS tokens each: Auto (follows the system, never
  forces dark), Day, Night, Sun (maximum contrast for glare); `?theme=auto|day|
  night|sun`; `prefers-contrast: more`, `forced-colors` and
  `prefers-reduced-motion` are honored. The worst text pair is 5.02:1 in Day,
  6.67:1 in Night and 6.18:1 in Sun (`tools/companion/contrast.py`).
- A layout system, not a list of devices (section 1.3): fluid type and spacing (`clamp()`, every font size a `--fs-*` token), the
  screen's safe areas (`env()`), dynamic viewport units, the game's pictures at a whole number of device pixels per game pixel
  (`--g1`, `--g15`, `--g2`), container queries for what is inside a card, and two named regimes: the tabs at the bottom or at the
  left (a rail: a phone on its side, a wide landscape screen), and one pane or two (the party at the left, the open card, the battle,
  the place and trainer or the bag at the right) from 720 px with a bar and 800 px with a rail. Targets are 44 CSS px or more.
- Plain HTTP on a LAN is not a secure context: Screen Wake Lock is unavailable
  there, so Keep screen on is a best-effort button (a muted looping video as
  NoSleep.js does, `keepawake.mp4/webm`, made by `tools/companion/keepawake.sh`),
  labeled "not guaranteed"; iOS wants HTTP Range for video, which the server
  does not do, so it may not work there (UNVERIFIED on a phone). No service
  worker, no install prompt.
- Resume: one `EventSource`; a gap of over 35 s without a snapshot or `hb`
  while the page is visible, or a return from hidden, `pageshow`, `focus` or
  `online`, closes it, opens a new one and asks `/api/state`; three failures fall
  back to polling every second.
- Fonts: self-hosted woff2, SIL OFL 1.1, subset to Latin with the Portuguese
  accents (`tools/companion/fonts.py`, pinned to a google/fonts commit and
  checked by sha256), their license texts in `web/companion/licenses/` and
  `/licenses.txt`. Never a font extracted from a game. The bundle is about 175
  KB (fonts 48 KB, page 108 KB, licenses 18 KB, the two keep-awake clips 2 KB; 179,198 bytes of the 204,800 `embed.py` allows).

Sources the direction cites (links only): Nintendo's manuals for Pokemon X,
Omega Ruby and Alpha Sapphire and the X/Y quick guide on csassets.nintendo.com
and assets.nintendo.eu; Serebii's pages on the PSS, Amie, Super Training,
DexNav, AreaNav, PokeNav Plus, the Rotom Dex and Refresh; Bulbapedia's pages
on the Rotom Dex, the PSS, Pokemon-Amie, the PokeNav and the party; reviews
from Engadget, Nintendo Everything, Nintendo World Report, TechCrunch and the
Escapist; eev.ee's X/Y UI notes; pret/pokeemerald's `text_window.h`,
`option_menu.c`, `menu.c`, `text.c`, `battle_interface.c`, `party_menu.h`,
`list_menu.c` and `graphics/`; MDN (Screen Wake Lock, Secure Contexts, CSS
media features), web.dev's install criteria, WebKit's Safari 26 notes, the SSE
spec, WCAG 1.4.3 and 2.5.8, the OFL FAQ and github.com/google/fonts.

## 6. Tests and evidence

`tools/perf-gates.sh` has a `companion` group: `tests/companion/run.sh [BUILD]
[OUT]` (needs `ESMERALDA_ROM`), which runs, in this order:

1. **net** (`tests/companion/net.sh`, no ROM, no game build): the real server
   against a fake game thread, plain (counting allocations) and under ASan and
   UBSan: routes, headers and refusals (subnet by `127.0.0.2`, Host, 405, 404,
   414, 431, 400, the fifth client's 503), freshness, event streams, slow,
   silent and stalled clients, address changes and listener rebuilds through
   `COMPANION_FAKE_ADDR_FILE`, the port fallback, stop in under 300 ms, 200
   simultaneous connects, the parser fuzzed (150,000 inputs, every prefix) and
   hostile bytes; a stats line after a minute.
2. **state** (`tests/companion/state.sh`): replays with `--companion-log`, every
   published line checked by `tools/companion/check-schema.py` against
   `docs/companion.schema.json` and the rules of 5.2 (title, continue, new game,
   field, wild, double, Safari, status, a maxed fixture that truncates, English
   and Portuguese, `qol_summary_ivs` and `qol_move_effectiveness` off and on),
   cross-checked against pret's source text, the save's bytes and the replay's
   own facts; the checker rejects 30 faults put into real snapshots; the charmap
   converter round-trips every name of the game; the icons; and sampling changes
   nothing: `menus.replay` and `first-gym.replay` give the same run log, trace
   and pictures with and without it.
3. **e2e** (`tests/companion/e2e.py`): the game plays `hold.replay` with the
   server on while a client outside it checks, at three holds (field, Route 102,
   a wild battle), that `/api/state` is the snapshot the log wrote for that seq
   and valid, that the stream delivered every seq in order and a new stream gets
   the current text at once, that `/`, `/app.js`, `/app.css` are `web/companion/`'s
   bytes with the CSP and no CORS, an icon is 1056 bytes, the refusals, silent
   clients and the fifth client. Then the same run with the server OFF: no
   socket, one thread, no `companion:` line, and its three pictures, run log and
   trace are byte for byte the run with the server ON. Then `companion=on` in
   `settings.txt` starts it at boot.
4. **page**: the page's own fixtures pass the schema.
5. **layout** (`tests/companion/layout.sh`, section 6.1): the page at 28 screen shapes, every tab, and the same check failing on the page of v1.1.

v1.1 added to those: in **state**, the window frame (a save with FRAME TYPE 10 publishes 9), the
contest conditions (a save with the PokeNav and set conditions: the 32 steps and the sparkles, an Egg
with none, none without the PokeNav), the Area strip (`expect_area.py`: the strip against pret's
`wild_encounters.json` and the save's own Pokedex bits, English and Portuguese), the stat stages
(`stages.replay`: Attack -1 once the game asks again; and a gdb run that samples the builder 1,414
times mid-turn, with no `st`, and 124 times at the question, with it), the snapshot's size (a maxed party
and a full bag in 12 KiB, and `--companion-cap 8192` for the truncation path), the pictures
(`art.py`: 25 pictures byte for byte against what pret's `gbagfx` makes of their PNGs, the refusals, and every picture of the game decoding)
and the LZ77 decoder and the QR code (`lz_test.c`, `qr_test.c` under ASan and UBSan; the QR codes
decode to their address with OpenCV when it is installed; `qr_overlay_test.c` draws the overlay on an SDL
software renderer, 1280x720 and 284x160, and `qr_overlay_check.py` checks where it is and decodes it);
in **net**, the four picture routes (sizes, headers, the `s` suffix only on front pictures, every
malformed id a 404) and the `img-src` header; in **e2e**, every picture of the party, the bag and the
trainer served, the refusals, and the bytes of five pictures kept for the NRO's run; in the
**settings** group, `companion: qr shown` and `qr hidden` as the cursor goes to COMPANION and away. The
page has its own browser tests (`node tools/companion/page-test.mjs art trail`, against the mock game's
made-up pictures; not a host gate because it needs Chrome): the frame is a blob image the panels use,
the pictures have pixels, the stat chips, the two charts, the Area strip, the trail, and `?art=off`
asks for no picture at all.

`tests/companion/run-nx.sh` (not a host gate; under `flock
/tmp/esmeralda-ryujinx.lock`) plays the same replay in the NRO under Ryujinx
with `companion=on` and the same client on Linux: each hold's `/api/state` is
the host build's byte for byte after `seq`, the stream, the bundle, a refusal,
the clean thread exit and an empty heap probe. At the first hold the NRO also serves the host
build's bytes for the frame, the front picture (both palettes), the item icon and the trainer
picture: assets from the ROM and the LZ77 decoder on the aarch64 server thread give the pixels
pret's own build gives. At the first hold it also drives
the real `curl` binary, through loopback and through the LAN address Ryujinx
reports: `-i /api/state` (200, JSON, `no-store`), `-N /api/events`, `-I` and
`-X POST` (405: there is no input), a foreign `Host` (403), a `/../` path (404),
an icon (1056 bytes); its transcript is `ryujinx-curl-v1.txt`.

Evidence (`docs/evidence/companion/`, regenerated by `tools/evidence/companion.sh`):
`phone-` (390x844), `tablet-` (820x1180) and `s23-` and `s23l-` (the Galaxy S23 Ultra's Chrome at its default display size, 384x744
at 2.8125 with the toolbar shown, and on its side, 824x304 with a 32 px cut-out and a 24 px gesture bar) screenshots of each tab in English and
Portuguese, the game in the field (Route 102) and in a wild battle, the battle after
GROWL (stat stage chips), a full-length party pane (`tall-`, the hexagon and the contest graph),
and the four themes (Auto, Day, Night, Sun). **The committed screenshots are taken with
`?art=off`**: the page asks for none of the game's pictures and draws its own bevel and
placeholders, so the repo holds no screenshot of the game's art (v1's held the party icons and
are replaced); everything else in them is real, from the real game and its real server. With
`COMPANION_PRIVATE_OUT=DIR` the script takes the same screenshots with the game's art (frame,
pictures, icons) into DIR, which must be outside the repo (the owner's:
a private folder of the owner's outside the repo); `server-*.log` (the game's `companion:` lines, addresses redacted);
`state-*.json` (snapshots, validated by the state group); `ryujinx-nx.txt`,
`ryujinx-curl-v1.txt` and `frames-ab.txt` (section 7). The probe's evidence of phase 1 stays beside them
(`README.txt`). `tools/evidence/companion-layout.sh` makes the before and after of the layout work
(`s23-before-*.png` and `s23-after-*.png`, `s23l-before-*.png` and `s23l-after-*.png`: the page of v1.1 and this tree's, from git and
from the tree, both served by the mock game with `?art=off`, in the same state). `layout-v11.txt` is the layout check's report on the page of v1.1
(`node tools/companion/layout-check.mjs --web-rev 13d607f`: 244 of 448 cases with a problem) and `layout.txt` its report on this tree's page (0 of 448).

### 6.1 The layout check

`tests/companion/layout.sh` (a step of `tests/companion/run.sh`) runs `node tools/companion/layout-check.mjs`: the page in headless Chrome
(DevTools protocol, no packages) against `tools/companion/mock-server.py`, one mock game per fixture, at **28 viewports**, each tab, in
the field and in a battle, English and Portuguese (448 cases; `--list` prints the viewports; about 7 minutes):

| Shapes (CSS px, pixel ratio) | Cases |
|---|---|
| Galaxy S23 Ultra: 384 x 824 at 2.8125 (FHD+) and 412 x 883 at 3.5 (WQHD+), portrait and landscape, with Chrome's toolbars shown and hidden | 8 |
| the same at Android's largest font size (every font size x 1.3, line heights as the stylesheet says): FHD+ portrait and landscape, WQHD+ portrait, toolbar shown | 3 |
| small Android 360 x 640; iPhone 390 x 844 and 430 x 932 (insets 47-59 top, 34 bottom, 47-59 at the sides on their side); portrait and landscape | 6 |
| Galaxy Z Fold: cover 344 x 882 and inner 904 x 1104, portrait and landscape | 4 |
| tablets 768 x 1024, 820 x 1180, 1024 x 1366, portrait and landscape | 6 |
| desktop 1440 x 900 | 1 |

Per case, in this order: **hscroll** (the page scrolls sideways, or a visible box or text sticks out of the screen), **clipped** (text cut
by a box that hides its overflow; the ink is measured, not the line box, so a 16 px line around 14 px text is not a false alarm
until a "y" is cut; an ellipsis counts), **overflow** (text that spills out of its own box), **target** (a button, link, summary or tab under 44 x
44 CSS px), **safe** (text, a button or a picture inside a safe-area inset; a fixed thing off the screen is **rail**), **rail** (the end of
the page behind the tab bar or the gesture area; anything under a side rail) and **pixel** (a game picture at a non-integer number of device
pixels per game pixel, or the window frame's `--fb`). A scroll container's content is the container's business (the pane that sticks).

What the emulation is, so nobody mistakes it for a phone: the viewport, the pixel ratio, the safe-area insets and touch come from the
DevTools protocol; the insets and toolbars are **assumptions** written once at the top of the script (a status bar of 24 px, an address bar of 56,
a gesture bar of 24, a camera cut-out of 32 at the left on its side; Chrome draws edge to edge from Android 15 with `viewport-fit=cover`);
the emulation snaps a border to whole CSS px where a console's Chrome snaps to device pixels, so the frame is checked from what the stylesheet
asks for; and the font size is scaled the way Android's setting scales text, not by Chrome's own text-scaling code. **Not verified on a
phone**: the S23 was in use and the tablet locked when this was built, so nothing here was run on a real Chrome for Android; section 9
asks the owner for that.

**The check must fail on the page it was written to reject.** `tests/companion/layout.sh` runs it a second time on the page of v1.1,
taken from git (`--web-rev 13d607f`, S23 viewports only, `--expect-fail`): it fails in all 176 S23 cases there (section 1.3 has what
failed) and passes on this tree's page. `--only`, `--states`, `--eval`, `--shots DIR` and `--art off` are for looking: a check that cannot be seen
is hard to fix.

## 7. Performance and power

Measured 2026-12-16 (the second session, of 2026-12-18, follows the first table's
reading) on the G2 segment in Ryujinx (handheld, 1x, 7,500 frames from
the Route 101 save with three battles), interleaved rounds of `tools/nx-g2-ab.sh`;
every run and its host load are in `docs/evidence/companion/frames-ab.txt`.
Variants: **base** the NRO before the feature, **off** the feature with COMPANION
OFF, **onidle** ON with no client, **on** ON with a client that holds one event
stream and asks `/api/state` ten times a second. The host was shared with other
jobs (load 2-9), so only "clean" runs are quoted in the table: under 5 s at 95%
CPU and no 100 ms pause.

| Run (clean ones) | fps | p99 of dt | work mean | companion_ms (sampled frames) |
|---|---|---|---|---|
| base, 5 runs | 59.727 | 16.749-16.855 (median 16.751) | 0.637-0.703 ms | none |
| off, 2 runs (first NRO) | 59.727 | 16.750, 17.222 | 0.649, 0.754 ms | none |
| onidle, final NRO, 2 runs | 59.727 | 16.872, 17.120 | 0.645, 0.703 ms | none (nothing asks) |
| **on, final NRO, 2 runs** | **59.727** | **17.032, 17.050** | **0.671, 0.681 ms** | n 1,250 each, p50 0.104 ms, p99 0.250 and 0.200, max 3.2 and 3.1 |
| on, first NRO, 4 clean runs | 59.69-59.73 | 17.36-17.79 | 0.71-0.81 ms | p50 0.103-0.106, p99 0.25-0.80, max 2.6-3.8 |

Reading, each point with the number that supports it:

- **The sample is cheap and the frame rate does not move.** A sample takes about
  0.104 ms at the median (0.2-0.25 ms at p99 on the final NRO, 3 ms at worst: the
  first one after a scene change) and happens once in six frames, against a
  16.74 ms frame whose game-thread work is 0.5-0.7 ms: about 0.017 ms a frame on
  average, below the spread of the base's own mean (0.637-0.703). Every clean run
  kept 59.727 fps. The p99 of the sample is under the 0.5 ms the design asked
  for on the final NRO; the first NRO's 0.7-0.8 ms runs came with host bursts.
  The limit is the ~150 `GetMonData` calls (each decrypts and re-encrypts 48
  bytes) and 2.4 KB of text, inferred, not profiled; the figure is for an
  emulated A57 on this x86 host, and the console's own is UNVERIFIED.
- **What the server costs is jitter, not work.** The p99 of the frame time
  rises by 0.28-0.30 ms with it ON (17.03-17.05 against 16.75), and `onidle`,
  where nothing is asked and nothing is sampled, shows the same rise (16.87-17.12).
  So the rise comes from the server thread existing and waking, not from sampling
  or from clients: in Ryujinx every guest thread is a host thread and every poll,
  nifm and applet call is an emulated service call. Making the wake-ups rarer
  (idle poll 250 ms, with a stream 100 ms, address and applet once a second,
  against 100, 50 and 250 ms) took the rise from 0.6-1.0 ms to 0.3 ms. On the
  console the game thread runs alone on core 0 and the server on core 2 below the
  render and log threads (priority 0x32), so no such contention is expected;
  that is UNVERIFIED, and `companion_ms` and `late_ms` in the OLED's `frames.csv`
  and `boot.log` are how to see it.
- **G2's limit (p99 <= 17.5 ms) holds with the feature ON** on the final NRO
  (17.03 and 17.05) and failed on the first NRO in three of its four clean runs
  (17.53, 17.62, 17.79; the fourth was 17.36): that is why the wake-ups were
  lengthened.
- **OFF is the original game** (no thread, no socket, no nifm; section 6 proves
  it). Three of the five `off` runs were lost to the host's load; the two clean
  ones are 16.750 and 17.222 against base's 16.749-16.751 in the same rounds.

Second session, 2026-12-18, on the shipped code (`frames-ab.txt`, below the
first): three interleaved rounds of `tools/nx-g2-ab.sh` of **base** (the same
pre-feature NRO of 4b5b990), **off**, **onidle** and **on** (the NRO of this
session, one binary for the last three, the setting and the load client being the
only differences). The host was a desktop in use (load 7, 27-36% of the CPU
busy, never 5 s at 95%, memory pressure under 4%), not an idle machine, so the
runs are read as a spread, not as one figure. A run is clean with no frame over
100 ms (a Ryujinx pause: base round 1 had 28 and off round 3 one; they are left
out). All twelve kept the trace of the host's.

| Variant (clean runs) | fps | p99 of dt | work mean | work p50 | cpu a frame, all threads | companion_ms (n 1,250 each) |
|---|---|---|---|---|---|---|
| base, 2 | 59.727, 59.727 | 16.755, 16.748 | 0.678, 0.657 ms | 0.499, 0.483 | 5.814, 5.682 ms | none |
| off, 2 | 59.727, 59.727 | 16.944, 16.761 | 0.748, 0.666 ms | 0.533, 0.503 | 6.267, 5.742 ms | none |
| onidle, 3 | 59.727 x3 | 16.990, 16.946, 17.069 | 0.682, 0.678, 0.669 ms | 0.514, 0.505, 0.497 | 5.831, 5.786, 5.753 ms | none (nothing asks) |
| **on, 3** | **59.689, 59.727, 59.727** | **17.146, 16.941, 16.911** | **0.763, 0.680, 0.677 ms** | 0.539, 0.519, 0.519 | 6.088, 5.751, 5.735 ms | p50 0.106, 0.104, 0.103 ms; p99 0.230, 0.220, 0.216; max 3.1, 3.4, 2.9 |

What the numbers say, and what they do not:

- **A sample costs about 0.104 ms at the median and 0.22 ms at p99** (the first one
  after a scene change takes up to 3.4 ms) and happens on one frame in six, so
  0.017 ms a frame on average against a 16.74 ms frame whose game-thread work is
  0.66-0.75 ms. That mean is about five times smaller than the spread of `off`'s own
  work mean (0.666 to 0.748 across two clean runs of one binary), so no run can show it: the medians
  of work mean are 0.667 (base), 0.707 (off), 0.678 (onidle) and 0.680 ms (on), in
  no order that follows the feature.
- **The frame rate did not move**: 59.727 in all but one clean run (59.689, the
  first ON run, whose p99 17.146 was the worst of the clean ones; the same
  round's `off` was also its binary's worst, p99 16.944 and work mean 0.748).
- **The server costs jitter, not work, as on 2026-12-16**: the p99 of the frame
  time is 16.75 for base, 16.76-16.94 for off, 16.95-17.07 with the server running
  and idle, and 16.91-17.15 with a client (median 16.94, base's 16.75): 0.2 ms more, set by the
  thread existing and waking (4 times a second idle, 10 with a stream), not by
  sampling or by the client. G2's limit, p99 <= 17.5 ms, holds in every clean run
  with the feature ON.
- **The CPU a frame on all threads** (game, line workers, render) is 5.75-6.09 ms
  for `on` against 5.68-5.81 for base: no difference beyond the host's noise
  (`off` ranges 5.74-6.27 in two runs of one binary).
- **OFF is the original game**: no thread, no socket, no nifm (section 6
  proves it); `off` and `base` are the same within their spread.
- The console is not the emulator: these are an emulated A57 on this x86 host; the
  figures on hardware are UNVERIFIED, and `companion_ms` and `late_ms` in the
  OLED's `frames.csv` are how to see them.

Third session, 2026-12-19, v1.1 (`frames-ab.txt`, the third part): the same G2 segment in Ryujinx, handheld, 1x,
interleaved rounds of `tools/nx-g2-ab.sh` on a quiet desktop (24-31% of the CPU busy, never 5 s at 95%, no
frame over 100 ms in any of the 36 runs). Variants: **v1off**, **v1on** the NRO of v1 with the socket-budget fix
(af36df0f, `on` with `load-client.py`: one event stream and `/api/state` ten times a second), **v11off**,
**v11onidle**, **v11on** the NRO of v1.1 (the last two with `--companion-port 18765`), and **v11boff**, **v11bon**
the final NRO (the symbol lookup moved to the first sample: no change in these numbers). A first batch with
`--companion-port 8765` is kept in the file for what it shows: another process of this host held that port
(`error op=bind errno=112`, retried for ever), so its `on` runs never served, and only its `off` runs count.

| Variant (clean runs) | fps | p99 of dt | work mean | cpu a frame, all threads | companion_ms (n 1,250 each) |
|---|---|---|---|---|---|
| v1off, 5 | 59.727 x5 | 16.747-16.760 | 0.645-0.680 ms | 5.53-5.85 ms | none |
| v1on, 2 | 59.727 x2 | 17.000, 17.013 | 0.673, 0.684 ms | 5.67, 5.70 ms | p50 0.103, 0.103; p99 0.236, 0.234; max 3.2, 3.9 |
| v11off, 5 | 59.727 x5 | 16.748-16.754 | 0.638-0.670 ms | 5.51-5.77 ms | none |
| v11onidle, 2 | 59.727 x2 | 16.937, 16.915 | 0.660, 0.653 ms | 5.63, 5.57 ms | none (nothing asks) |
| v11on, 2 | 59.727 x2 | 17.085, 16.959 | 0.687, 0.682 ms | 5.71, 5.69 ms | p50 0.119, 0.118; p99 0.257, 0.270; max 12.0, 11.7 |
| v11boff, 3 | 59.727 x3 | 16.750-16.757 | 0.639-0.684 ms | 5.51-5.81 ms | none |
| **v11bon, 3** | **59.727 x3** | **16.988, 17.035, 17.120** | **0.691, 0.713, 0.705 ms** | 5.72, 5.91, 5.72 ms | p50 0.120, 0.120, 0.122; p99 0.299, 0.252, 0.378; max 11.9, 11.4, 11.8 |

What the numbers say:

- **The frame rate did not move** (59.727 in all 36 runs) and **G2's limit (p99 <= 17.5 ms) holds with the
  feature ON**: 16.96-17.12 against 16.75 with it off, +0.2-0.4 ms, the same jitter v1 showed (17.00-17.01).
- **A sample costs more than in v1**: p50 0.119-0.122 ms against 0.103 (+0.017 ms), p99 0.25-0.38 against 0.23. That
  is the snapshot's growth: a typical field snapshot is 2.7 KB (2.4 KB in v1), 3.2 KB with IVs, 3.7 KB in a wild
  battle, and 10.4 KB with six full Pokemon and a full bag (v1: over its 8 KiB, so the bag was dropped); each
  sample builds it again, at 10 Hz. On the frames that sample (one in six) +0.017 ms is 0.003 ms a frame.
- **The max, 11-12 ms against v1's 3-4, is a first-time cost, not a steady one.** The guest's own `publish` lines
  show it: `build_us` is 19 ms for the first sample (title, v1 the same), 29.7 ms for the first field one (v1: 8.6),
  12.0 ms at the first battle sample (v1: 3.1) and 11.9 ms at the next new battle state (v1: 0.27), then 90-160 us
  for every other. `segment.csv` puts the big ones at G2 frames 2033, 2213 and 2453, the first battle, once each, and
  every later battle's at most 2 ms. Ryujinx translates guest code the first time it runs, and v1.1's
  sample runs more new code (the Area strip, the stages, the contest graph); the console runs native code, so this is
  expected not to appear there: UNVERIFIED, `companion_ms` and `late_ms` in the OLED's `frames.csv` are how to see it.
  (Moving the battle symbol's lookup to the first sample was tried first and changed nothing here.)
- **OFF is the original game** (the gates of section 6): v11off against v1off is 0.638-0.670 against 0.645-0.680 ms of work.

Other costs:

- Per frame (always): one branch and, when sampling is due, one clock read. At
  OFF: the first line returns.
- Server thread: wakes four times a second with nobody connected (a stop is
  noticed within 250 ms) and ten with a stream open, one `send` of 2.4 KB (a
  few KB at most) per new snapshot, which changes once a second at least
  while a game runs (play time).
- Memory: 3 x 12 KiB mailbox, 4 x 12 KiB client buffers (8 KiB each in v1), a 64 KiB thread stack,
  the 146 KB bundle in the NRO's data, and libnx's socket transfer memory (16 KiB
  fixed TCP buffers, one session, `sb_efficiency` 1). The Ryujinx run ends with
  `heap probe (final): 0 borrowed`; the console's `memory N MiB` boot line and
  its heap probe are the check (UNVERIFIED there).
- Battery: the radio is already on whenever the Switch is connected; with a
  client, an event stream keeps it from idling deeply (a heartbeat every 15 s).
  UNVERIFIED. The server logs `battery N%` (psm) every minute so one 30-minute
  handheld test, OFF against ON with a phone connected, measures it.

## 8. Phases and roadmap

Done 2026-12-16, each step ending in its check: the setting and the OPTION rows
(`settings` gate), the state builder and its schema (`state`), the battle panel
and the hidden-information tests (`state`), the bundle, icons, SSE and the
polling fallback (`net`, `e2e`, `page`), the visual pass (5.9), the NRO under
Ryujinx (`run-nx.sh`) and the frame cost (section 7). Left: the owner's OLED
test (section 9).

Roadmap, in the order the research note gave (v1.1 was built on 2026-12-19, section 1.2; v2 is not):

- **v1.1 (built 2026-12-19, section 1.2; the text below is the plan it was built from):**
  the game's front sprites, 24 px item icons and the trainer picture
  from RAM at runtime (same `no-store` pattern as the party icons); **the game's
  own window frame, decided by the owner on 2026-12-18**: read from the owner's
  ROM at runtime and built into an image in the page (needs `img-src 'self'
  blob:`), so no Nintendo art is in the repo, the web bundle or the page's
  source, only in the owner's RAM and the owner's browser;
  the stat hexagon with IVs and EVs (gated by `qol_summary_ivs`) and the contest
  condition hexagon; an Area strip under Where (this map's species, seen and
  caught); a client-side trail of recent places; a QR code of the address drawn
  by the host overlay that draws the speed digits, with the theme in its URL;
  stat stages once the snapshot carries them; the trainer card's tier color.
- **v2:** the Hoenn map with the player's dot (the region map tiles decoded in
  JS); a Pokedex browser (seen species) and the Match Call and rematch list;
  **input from the phone: decided by the owner on 2026-12-18, v2 WILL have phone
  control of the game** (a tap-to-act battle menu or a virtual pad). **A PIN
  becomes mandatory the moment control exists** (5.6): no input route answers
  without it, the read-only pages stay as in v1, and the original game's gates
  stay byte for byte at the defaults because input is OFF unless the owner turns
  it on and sets the PIN. Not built in v1 or v1.1.
- **Not planned:** Amie/Refresh petting and friendship meters (hidden by the
  game), chatter in the style of the Rotom Dex, Roto Loto, Poke Finder, the PSS
  and the GTS.

## 9. OLED test script for the owner (read-only for the SD)

The NRO with the feature is in `~/.cache/esmeralda-nx/sd/switch/esmeralda-nx/`
on the PC; push it as usual (needs the owner's OK each session). The phone must
be on the same Wi-Fi as the console, not on a guest network that isolates
clients. Then:

1. Start the game and a save. START, OPTION, R (PORT OPTION), scroll down to
   COMPANION, RIGHT: ON. The ADDRESS line under it shows `A.B.C.D:8765` (a
   port from 8766 to 8774 if 8765 is taken). Note the line it shows first
   (STARTING) and after a second (the address).
2. On the phone open `http://A.B.C.D:8765/`. Expect the page with a green dot
   and your party, styled. (The first test, of v1, showed the text with no style: section 3.4. In
   `boot.log` the load must show a `connect path=` line for `/`, `/app.css`, `/app.js`, the fonts
   and `/api/state` or `/api/events`, and the minute's `stats` line `accepts=` and `peak_sockets=`.) Walk to another map (the place name changes), enter a battle
   (the Battle tab opens by itself, the foe's bar follows its HP), change
   LANGUAGE in OPTION (the page's names change), open the bag.
2b. (v1.1) With the cursor on COMPANION in OPTION a QR code of the address shows at the right of the
   game's picture (6 px modules at 720p): point the phone's camera at it, it opens
   `http://A.B.C.D:8765/?theme=auto`. It goes when the cursor moves to another row or the page closes.
   `boot.log` has `companion: qr shown 29x29 modules` and `qr hidden`. On the page: the panels wear the
   game's window frame (the FRAME TYPE of OPTION), the party and battle show front pictures, the bag and
   held items their icons, the trainer card its picture; an open card has the contest graph (with the
   PokeNav) and, with SUMMARY IV/EV on, the IVs/EVs hexagon; Where has the trail and the Area strip
   (only species the Pokedex has seen); after Growl or a stat move the plates show the stage chips at the
   game's next question. If a picture is missing the page shows a grey placeholder and `boot.log` has
   the `connect path=/api/front/N` (or `item`, `frame`, `trainer`) line: say which.
2c. (layout, 2026-12-19) Look at the page on the S23 in portrait and on its side, with Chrome's address bar shown and hidden (scroll a
   little), once with Android's font size at the largest step (Settings, Display, Font size and style): all five tabs reachable, a
   Pokemon's picture with square pixels (no rows of different widths), nothing under the gesture bar or the camera, nothing cut. If something
   is not right, a screenshot, the display size (Settings, Display, Screen resolution), the font size and Chrome's version say which of the
   28 shapes of 6.1 to add. `boot.log` should have no `reject ... reason=path` line at all; if it has, its `path=` says what asked.
3. Press HOME, wait 30 s, return to the game. Does the page recover by itself
   ("Reconnecting", then live)? If not, reload it and note that.
4. Put the console to sleep for 2 minutes, wake it. Same question.
5. Turn airplane mode (or Wi-Fi) off for 10 s and on again. The ADDRESS line
   should say NO NETWORK, then show an address, maybe a different one. Does the
   old address answer? Does the new one?
6. Optional, battery: 30 minutes handheld with COMPANION OFF and 30 with it ON
   and a phone connected; compare the battery lines of `boot.log`
   (`companion: stats 60s: ... battery=87% charging=0`, one a minute).
7. Read `boot.log` over FTP (read only). Every transition is a `companion:` line
   (5.7): `address`, `applet focus`, `error ... listener rebuilt`, `stats 60s`.
   Send back which steps worked and the `companion:` lines.

Turn COMPANION OFF afterwards if the Wi-Fi is not yours alone: while it is ON
anyone on that Wi-Fi can open the page.

## 10. Decisions taken, and where to change each

The owner may correct any of these; each is one place:

1. **No PIN in v1** (read-only, subnet-filtered, OFF by default, warning in the
   header). `peer_trusted` and `host_allowed` in `platform/companion_net.c`. The
   owner decided on 2026-12-18 that v2 will have phone control and that **a PIN
   becomes mandatory when control exists** (see 11).
2. **The toggle is on the PORT page**, before `PORT_BIND_A` in the enum.
   `PORT_SETTING_COMPANION` (patch 0270), the rows (patch 0271), the `companion`
   row of `platform/settings.c`.
3. **Port 8765**, falling back to 8766-8774: `BASE_PORT` and `PORT_TRIES` in
   `platform/companion.c`. The address is shown in the ADDRESS row.
4. **Party icons in v1**, from RAM, `no-store`, none in the bundle. The cut is
   the `/api/icon` route (`companion_state_icon`) and the canvas decoder in
   `web/companion/app.js`.
5. **IVs/EVs and Hidden Power's real type** only with `qol_summary_ivs` ON;
   **foe types and move effectiveness** only with `qol_move_effectiveness` ON;
   the foe's HP only as the 48-pixel bar: `struct view` in
   `platform/companion_state.c`.
6. **QR code**: v1.1 (built, 5.4).
7. **Eggs** show as "Egg" (their slot and icon only): `put_party` in
   `companion_state.c`.
8. **Battery telemetry**: one `stats 60s` line a minute while the server runs
   (`companion_os_battery`, `stats_step`).
9. **No input from the phone** in v1. Decided on 2026-12-18: v2 will have it
   (see 11).

Owner decisions of 2026-12-18 (11 is the roadmap, 12 was built in v1.1):

11. **v2 will have phone control of the game, and a PIN becomes mandatory when
    control exists.** The read-only v1 stays as it is (no PIN, subnet filter);
    only the input routes need the PIN. Where it will land: `peer_trusted` and
    `host_allowed` in `platform/companion_net.c` (the new routes check the PIN
    before anything else), the PIN's setting on the PORT page next to COMPANION
    and `settings.txt`, and the game thread consuming the input at the same host
    frame hook as the snapshot (no pret code runs off the game thread).
12. **v1.1 uses the game's own window frame** (built 2026-12-19), read from the owner's ROM at
    runtime and drawn in the page: no Nintendo art in the repo, the web bundle or
    the page's source (the same rule as the party icons, `no-store`, 5.3). Where
    it will land: the icon route's decoder (`companion_state_icon`) for the
    frame's tiles, the canvas builder in `web/companion/app.js`, and the CSP's
    `img-src 'self' blob:` (5.6).

Decisions taken building v1.1 (2026-12-19; each is one place):

13. **The snapshot limit is 12 KiB**, not 8: `COMPANION_JSON_MAX` (`companion_mailbox.h`),
    `MAX_BYTES` in `tools/companion/check-schema.py`, the mock server's `JSON_MAX`.
14. **A rare palette is drawn as the game draws it** (`pal`, foe included), no label: `put_pal` in
    `companion_state.c`. Drop it and every picture takes the ordinary palette.
15. **The foe's and your stat stages are both listed, held to the game's next question**:
    `put_stages`/`waiting_for_the_player` in `companion_state.c`.
16. **The contest graph is the PokeNav's pentagon in 32 steps**, with its sparkles: `put_cond`.
17. **The Area strip is the Pokedex's AREA screen read backwards, seen species only**: `read_area`.
18. **The QR code's theme is `auto`** unless `--companion-theme` says otherwise, because the console has
    no theme setting (a setting would be a new OPTION row and patch); the code shows only while the
    PORT page's cursor is on COMPANION: `companion_qr.c`, patch 0272.
19. **The committed evidence is taken with `?art=off`** and the real art only goes to the owner's private
    folder: `SHOTS_QUERY` in `tools/companion/shots.mjs`, `tools/evidence/companion.sh`.
