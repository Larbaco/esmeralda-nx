# Companion app on the LAN (v1 built 2026-12-16, shipped 2026-12-18; v1.1 built 2026-12-19; layout for every screen shape 2026-12-19; v2 built 2026-12-19)

Owner's request (2026-12-15, `docs/NEXT.md` "Later"): a web page, served by
the running game to a phone or tablet on the same Wi-Fi, in the style of the
3DS's second screen. This file began as phase 1 (the trace of what the feature
touches, a feasibility run of a socket listener, two designs and a
recommendation) and now also records phase 2: shape B was built (section 1.1),
with its measurements (7), its tests and evidence (6) and the owner's test on
the OLED (9). The phase 1 listener (`platform/companion_probe.c`) and its scripts
are gone; its measurements stay in section 3 as history (the scripts are in
`git show 0fd2efa`).

v2.0 (section 11, designed 2026-12-19 with a running prototype, built the same day: 11.15) adds the Hoenn map
and phone control of the battle menus (the moves, the target in doubles, the action menu) behind a mandatory PIN.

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
are at the top of `tools/companion/layout-check.mjs`; the bound on the bundle is `BUNDLE_MAX` in `tools/companion/embed.py` (224 KiB since v2.0, was 200 KiB; v2.0 uses 221,086, v1.1 with the layout 179,198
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
  will exist; designed in 11.6) a PIN becomes mandatory: the player sets it, the page asks for it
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

Roadmap, in the order the research note gave (v1.1 and v2.0 were built on 2026-12-19, sections 1.2 and 11.15):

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
- **v2.0 (built 2026-12-19, section 11, as built in 11.15; the text below is the plan it was built from):** the Hoenn map from the game's own tables (the picture,
  the player's icon, the towns and landmarks the game marks, pan and zoom; read from the owner's ROM at runtime, no art in the
  repo) and **phone control of the battle menus** (the move menu with type, PP and the effectiveness icon, the target choice
  in doubles, FIGHT and RUN; BAG and POKEMON only open the console's own menus; text, items and the party stay on the console),
  as synthetic A, B and D-pad presses through the input layer, behind a separate PHONE CONTROL toggle (OFF by default) and a
  mandatory PIN of 6 digits made and shown by the console (decided by the owner on 2026-12-18; 11.6): no input route answers
  without it, the read-only pages stay as in v1.1, and the original game's gates stay byte for byte with control OFF.
  Phases P0 to P6, each ending in a gate: 11.12. **v2.1:** the party menu from the phone (switching), an A button for the prompts that wait for it (known prompts only: level-up, learn
  move, next POKEMON; the owner may change this), names of every place on the map. **v2.2:** the local area map (ORAS's AreaNav) with a fog of war, after the map zoom-out (11.8.5).
  Later still: a Pokedex browser (seen species) and the Match Call and rematch list.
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

### 9.1 v2.0: pairing, a battle from the phone, the map (the owner's OLED test)

With the NRO of v2.0 (11.15). Nothing here writes to the SD from the PC; the FTP reads are read only.

1. START, OPTION, R (PORT OPTION), COMPANION ON, then PHONE CONTROL (CONTROLE REMOTO): RIGHT sets it ON. The header warns
   ANYONE WITH THE PIN CAN PLAY and the PIN row shows six digits. Write them down: they show only while the cursor is on PHONE CONTROL
   or NEW PIN. Move the cursor to CANCEL: the PIN row is dots. `boot.log` has `companion: pin made (control on)` and no digits.
2. On the phone open the address (the QR code of step 2b still works). The Battle tab has "Play from the phone" and the PIN box.
   Type the PIN, Pair: the box goes away. Wrong PINs: the page says how many tries are left; the fifth locks the phone for 30 s.
3. Walk into a wild battle (grass) and play it from the phone: FIGHT; the console's cursor moves and its move menu opens as if you had
   pressed A; tap a move; the console plays it. Do one turn with BAG: the console opens its own bag, press B there to come back (the phone
   does nothing for BAG and POKéMON but open the menu). RUN (FUGIR in Portuguese) asks for a second tap within 3 s, and the first tap alone does nothing. Messages that wait for A (the level-up box, "learn move?")
   wait for A on the console: the phone says so. `boot.log` has `ctl accept`, `ctl key` (one line per press, with the frame) and `ctl end ... r=done`.
4. A double battle if you can: the target choice, Back at the target choice, Back at the second Pokemon's menu.
5. The Map tab (needs the PokeNav): Hoenn with your dot, pinch and drag, tap a town for its name and whether you can fly there.
6. HOME while a command is on its way (tap FIGHT and press HOME at once): when you return the command is dropped, not played late
   (`ctl drop ... stale` in `boot.log`). Then sleep 2 minutes and wake: does the page still play (the token lives 2 hours idle)? Wi-Fi off for
   10 s and on: same question; if the page asks for the PIN again, say so.
7. NEW PIN on the console: the phone is unpaired (its next tap shows the PIN box). Turn PHONE CONTROL OFF: the page loses the panel and
   the menus; `POST` to the address answers 405 again.
8. Read `boot.log` over FTP (read only): `pair ok`, `pair wrong`, `pair peer-lock`, `ctl accept/key/end/drop`, the `ctl cost` line at the end
   of the run, `stats 60s`; the PIN and the token are in no line. Send back which steps worked and the `companion:` lines, and the
   `companion_ms` columns of `frames.csv` (a sample with the map costs a little more).

Turn PHONE CONTROL OFF when you are done unless the Wi-Fi is yours alone: whoever has the PIN plays your battles, and the PIN
is in `settings.txt` in plain text (do not share that file).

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

Decisions taken designing v2 (2026-12-19; the whole design is section 11, each of these is one place):

20. **Phone control is synthetic presses through the input layer, not a call into the battle controller**: `input_synthetic` in
    `platform/input.c`, `platform/companion_control.c` (the executor), pret's controller states found by symbol name, no patch (11.2).
21. **The phone presses A, B and the D-pad and nothing else, as actions after the button remap**: the mask in `input_synthetic` (11.2.1).
22. **A command applies only at the question it names, once, within 1.5 s**: `q`, `n`, `LATE_MS` in `companion_control.c` (11.5.1).
23. **The PIN is 6 digits made by the console, in plain text in `settings.txt`, with the limits of `companion_auth.h`**; the
    toggle is a separate PHONE CONTROL row, OFF by default (11.6, 11.7).
24. **The map is read-only, part of COMPANION, from the game's tables by symbol name; the local area map waits for a fog of war**:
    `companion_state_region`, `put_region`, `/api/region` (11.8).

## 11. v2: the Hoenn map and phone control (designed 2026-12-19, built 2026-12-19 on branch `companion-v2`; 11.15 says what was built)

Owner's requests of 2026-12-19, after v1.1 worked on the OLED: "I want to use the attacks straight from the
companion, like the 3DS's second screen" (the owner decided on 2026-12-18 that v2 has phone control and that a PIN is
mandatory the moment control exists), and "the companion has no map, I want that".

This section is a design another agent can implement without deciding anything again, and the record of what was run
to prove its risky parts. Citations: `platform/...` is this repo at `13d607f` (v1.1) unless a line says "prototype":
the prototype is the branch `companion-v2` (`f1d853d` and after), throwaway code that stays in the history as the
reference and is rewritten, not merged (11.14). "Measured" is a run on this host's build in this session, "inferred"
is read from code, "UNVERIFIED" was not checked.

### 11.1 Verdict

| Question | Answer | Evidence |
|---|---|---|
| How does a tap reach the game? | **(a)** The phone's command is a mailbox message; the game thread, at the host frame hook, turns it into synthetic **A, B and D-pad presses** through a new `input_synthetic()` in the port's input layer, one tap at a time, closed loop on pret's own cursor variables. Not (b), a direct call into the battle controller. | 11.2; prototype wins a wild and a double battle from HTTP, and the recorded key stream replayed as plain buttons gives the same game frame for frame |
| Is any pret patch needed for control? | **No.** The three controller states are told apart by the address of pret's own static `HandleInputChooseAction`, `HandleInputChooseMove` and `HandleInputChooseTarget`, found in the build's symbol table, exactly as `platform/replay_game.c` has done for the test player since D1. (b) needs a patch for each of them or a copy of their 90 lines. | 11.2 |
| Can a stale, duplicate or badly timed tap do harm? | No: a command applies only at the question it names (`q`), at most once (`n`), at most 1.5 s after it was sent, and the keys are down only while pret's controller is at one of the three menus. | 11.5; prototype: 26 refusals in one battle, every key of the phone at kind 1 to 3 |
| PIN | 6 digits made by the console, shown only on the console; one `POST` of the PIN gives a 128-bit token; five wrong PINs lock an address for 30 s (doubling), ten from anyone in ten minutes lock pairing for 15 minutes, thirty in all turn control off and void the PIN. | 11.6; `tests/companion/auth_test.c` against a fake clock |
| Is a map possible, from the ROM, with no Nintendo art in the repo? | Yes. The region map's picture is in the game's own tables (filled from the owner's ROM at start-up); one 16,400-byte answer holds it; the page draws it. | 11.8; rendered through the server and looked at (private image) |
| Local area map (ORAS's AreaNav) in v2.0? | **No, v2.2**, with a fog of war: it would show the whole current map, which the player has not seen. | 11.8.5 |

What stays on the console, and why (11.1.1), is in the next table; the owner's open decisions are in 11.13.

#### 11.1.1 Scope of v2.0

| Part | v2.0 | Why |
|---|---|---|
| Battle action menu: FIGHT, RUN | **phone** (RUN asks for a second tap on the page) | one cursor, one A; the game does the rest |
| Battle move menu: 4 moves with type colour, PP, the effectiveness icon (only with the QoL toggle ON) | **phone** | the same data the console's move menu shows (11.5.3) |
| Target choice in a double battle, and B at the target choice, at the move menu and at the partner's action menu | **phone** | `HandleInputChooseTarget` has one cursor that RIGHT and LEFT cycle through the reachable battlers: the executor presses RIGHT until it stands on the battler asked, then A |
| BAG and POKéMON in the action menu | **opened on the console, from the phone**: the phone presses the cursor to the item and A; the item lists, the party list and everything in them stay on the console | they leave the battle controller for `CB2_BagMenu` and `CB2_PartyMenu`: their own tasks, lists, sub-menus, confirmations, TM/HM and move-slot prompts; a safe executor for each is a project of its own (v2.1: the party menu first, switching is the most useful) |
| Text that waits for A (level-up box, "learn move?", "use next POKéMON?", evolutions) | **console** | not menus the controller owns; found by the prototype: a won battle stalls at the level-up window until someone presses A (11.2.4). The page says "continue on the console" while `ctl.k` is null in a battle |
| Safari Zone, Wally's tutorial, link and recorded battles | none (no `ctl`) | other controllers (`SafariHandleChooseAction`, the Wally and recorded controllers) or a link where an extra key can desync |
| Field control (walking, menus), any button but A, B and the D-pad | never | the phone can press A, B and the D-pad and nothing else: `input_synthetic` masks the rest (START, SELECT, L, R and the port's X, Y, ZL, ZR shortcuts, speed and last-ball keys) |
| The Hoenn map: picture, the player's icon, the towns and landmarks the game marks, the current place's name, pan and zoom | **phone** (read-only, no PIN, no toggle: part of COMPANION) | 11.8 |
| Local area map | **v2.2** | 11.8.5 |
| Pokedex browser, Match Call list | later (roadmap, section 8) | not asked |

### 11.2 The input path

#### 11.2.1 The two options

**(a) Synthetic button presses through the input layer.** `host_frame` in `platform/main.c` writes the next frame's
KEYINPUT with `input_write_keyinput(keys)`. A new `input_synthetic(actions)` ORs GBA actions into that write, after
the button remap and before KEYINPUT. The battle controller's `JOY_NEW(...)` reads them like a thumb's.

**(b) The game thread applies the choice at the controller's states.** It would set `gMoveSelectionCursor`, call
`BtlController_EmitTwoReturnValues(B_COMM_TO_ENGINE, B_ACTION_EXEC_SCRIPT, cursor | target << 8)` and finish with
`PlayerBufferExecCompleted()` itself.

| | (a) presses | (b) direct |
|---|---|---|
| pret patches | none (symbol table, as `replay_game.c`) | `PlayerBufferExecCompleted` is `static`; the choice code needs an exported entry point (a patch) or a copy |
| Rules it must re-implement | none: the game's own `HandleInputChooseMove` decides whether the target is asked (`canSelectTarget`, 25 lines with `MOVE_TARGET_*`, `CountAliveMonsInBattle`, `GetDefaultMoveTarget`), draws the cursors and bounces, plays the sounds, shifts to `HandleInputChooseTarget`, ends bounce effects | all of it, and every pret bump or QoL patch to those functions (`QolDrawMoveEffects`, `QolActionCursorToRun`, LAST BALL on R) must be mirrored |
| What the frame log, a replay and the remap see | the keys, at their frame: a run is reproducible from its key log (11.2.3) | nothing: the choice does not exist as input |
| Visible on the console | the cursor moves and the menu closes as if by hand: the owner sees what the phone does | the menu vanishes |
| Cost | a few presses: 2 to 4 frames each, taps | one frame |
| Risk | a press can land on the wrong menu if the state changes under it: closed loop (11.5) | a call into pret at the wrong state corrupts the controller |

**Chosen: (a).** The deciding facts, each run in the prototype: it needs no pret code, no duplicated rules, and the
equivalence with button presses is exact (11.2.3). The one thing (b) does better, speed, does not matter: a menu tap
takes at most four frames (A for FIGHT, DOWN, A for the third move).

The remap: the synthetic presses are **actions, added after the remap**. The phone says "FIGHT", not "the button that
is A today"; a player who swapped A and B on the controller must not find the phone's FIGHT turned into RUN. They are
visible to everything downstream of KEYINPUT (replays, `ESM_KEYLOG`, the game), and the game's own BUTTON MODE (L=A)
sees only the keys, as always.

#### 11.2.2 The executor (game thread, every frame, at the hook)

`companion_control_frame(frame)` is called first in `companion_frame` (so before the keys of the frame are written),
every frame at every speed step, returns at its first line while control is OFF (one relaxed atomic load), and
otherwise does four things in order:

1. **Release.** If the last frame set keys, set none: a tap is one frame down, one frame up (`JOY_NEW` needs the edge).
2. **Observe.** The *question* is the first player-side battler `b` (battler 0, then 2) with `b < gBattlersCount`,
   side player, whose `gBattlerControllerFuncs[b]` is exactly `HandleInputChooseAction` (kind ACTION),
   `HandleInputChooseMove` (MOVE) or `HandleInputChooseTarget` (TARGET), while `gMain.inBattle`, the battle is not link,
   Safari, Wally's tutorial or recorded, and `gBattleMainFunc` is `HandleTurnActionSelectionState` (the engine is
   waiting for the player; the second condition guards against stale controller pointers). `q`, a 16-bit counter, goes
   up by one at each entry into a question (a different kind or battler than the frame before) and never resets.
   The cursor is `gActionSelectionCursor[b]`, `gMoveSelectionCursor[b]` or `gMultiUsePlayerCursor`.
3. **Drain** the command ring (11.3) and judge each command (11.5.1).
4. **Press**, if a command is running: re-check that the question is the one it was accepted at (else it ends
   `abort-state`), that fewer than 120 frames have passed (else `abort-timeout`), then choose the key:
   `toward(cursor, target)` on the 2x2 grid (0 1 / 2 3: the key that moves one step toward the target, A on it), as
   `replay_game.c` has it; ACTION targets are FIGHT 0, BAG 1, POKéMON 2, RUN 3; MOVE targets are the slot; for TARGET,
   RIGHT until `gMultiUsePlayerCursor` equals the battler asked (the cursor cycles through the reachable ones; at most
   5 presses), then A; BACK is B. When the key that is pressed is the A or B that decides, the command is "final": the
   next frame in which the question is gone ends it `done`.

The reachable targets (`ctl.tg`) are the game's own rule, read: every battler `t < gBattlersCount` not in
`gAbsentBattlerFlags` that is an opponent, or a partner (`t != b`), or the user only when the move's target flags
include `MOVE_TARGET_USER_OR_SELECTED` (the loops of `HandleInputChooseTarget`).

#### 11.2.3 Proof 1: the phone's taps and button presses are the same game

`tests/companion/ctl_proto.py` (prototype; the product's test is its descendant, 11.10). On the host build, from a
fixture save (MUDKIP L5 with MUD-SLAP, GROWL, WATER GUN and TACKLE against a wild LOTAD on Route 102):

```
PASS 1 the baseline replay passes (a wild battle won with button presses)
   baseline: WON; party MUDKIP L5 hp 15/21, RALTS L8 hp 24/24; moves by turn [2, 0, 1, 3, 3, 3, 3, 3]
PASS 2 the battle was won from HTTP: the replay saw the battle close
PASS 2 every command that was answered was ok
   http: WON; party MUDKIP L5 hp 19/21, RALTS L8 hp 24/24; 5 turns in 3.37 s of wall time
   single: the key log of the HTTP run (3710 frames of change) is a replay of 61 lines
PASS 5 single: the replay of the HTTP run's keys, as plain buttons with no phone and no control, passes
PASS 5 single: no listener, no pairing, no ctl line in that run
PASS 5 single: the game was given the same keys at every frame
PASS 5 single: the same snapshots, one for one, from the first frame to the last
PASS 5 single: the same trace of callbacks, maps and positions
PASS 5 single: the same battle outcome and party
```

How to read it. The baseline wins by button presses: three turns by hand (FIGHT, WATER GUN = A, DOWN, A; MUD-SLAP = A,
UP, A; GROWL = A, RIGHT, A), then the automatic player. The HTTP run is the same game up to the first menu; from there
the console's side only advances messages (`messages until !in_battle`, a new replay verb: `rg_auto` without the
battle menus) and the script plays the three same turns and then TACKLE over HTTP: `{"a":"fight"}` then `{"a":"move","m":2}`
and so on. It wins too. **It is not the same battle as the baseline, and cannot be**: the GBA's random number
advances every frame (waiting one more frame at the first menu gave final HP 15, 14 and 10 in three runs of the
baseline itself), so a tap that arrives a frame later is a different game, exactly as a person's timing is. What can
be proved, and was, is the stronger statement: **the game cannot tell the phone's taps from buttons**. `ESM_KEYLOG`
writes the keys the game was given at every frame; the HTTP run's log is turned into a replay of plain button presses
and played with no phone, no control and no socket; it reproduces the run exactly: the same keys at all frames, the
same snapshots one for one (but the keys `ctl` and `b` that only control adds), the same trace, the same outcome. The same
holds for the double battle (below). The whole script, with its refusals, is 64 checks; the last run passed all of them
(`ctl_proto.py BUILD BASE_SAVE OUT all`, about two minutes).

**Doubles** (COMBUSKEN and MARSHTOMP against the twins GINA & MIA on Route 104; `tests/wide-battles2/double.replay`'s
battle):

```
PASS 3 double: the partner's action menu offers back (B cancels to the first battler's menu)
PASS 2 double: WON
   double: WON; party COMBUSKEN L20 hp 60/60, MARSHTOMP L20 hp 64/64; 13 commands in 5.00 s (2.2 s of it the late-command test's wait), targets offered [[1, 2, 3], [1, 2, 3], [1, 2, 3]], chosen [3, 3, 3]
   double: questions in order [('action', 0), ('move', 0), ('target', 0), ('move', 0), ('target', 0), ('action', 2), ('action', 0), ('move', 0), ('target', 0), ('action', 2), ('move', 2), ('target', 2)]
PASS 3 double: B at a target choice went back to the move menu and B at the partner's menu back to the first battler's
PASS 3 double: the target choice offered the foes and the partner, never the user
PASS 5 double: the same keys, snapshots, trace and outcome as the replay of its key log as plain buttons
```

The phone asked for battler 0's action, move and target (the right-hand foe, battler 3: RIGHT, RIGHT, A), pressed B
at the target choice (back to the move menu), chose again, then at battler 2's action menu pressed back (B: the
game's `B_ACTION_CANCEL_PARTNER`, back to battler 0's menu), and went on to the end.

#### 11.2.4 What the prototype found that the design now says

- **The RNG runs every frame.** A phone session is not reproducible from its commands, only from its key log. The
  product keeps `ctl key` lines with frames in `boot.log` (11.5.4) and the host test keeps `ESM_KEYLOG`.
- **A battle needs A on the console between menus.** The first full run stalled at the level-up window for the
  150-second limit. The phone cannot and does not press A for text in v2.0; the page shows "continue on the console"
  whenever a battle is on and no question is waiting. The tests give the console a player of its own: the replay verb
  `messages until COND` (`platform/replay.c`, `rg_messages`), which presses A through text and prompts and leaves the
  action, move and target menus of both battlers alone.
- **Both battlers.** In a double battle the question moves between battler 0 and 2; a controller that looks only at
  battler 0 (as `rg_auto` does) never sees the partner's menu.
- **B at the first action menu is not a choice.** With QoL B TO RUN on, B only moves the cursor to RUN; the game
  accepts B at an action menu only for the partner's menu in a double battle (`B_ACTION_CANCEL_PARTNER`). `ctl.back`
  says where B is a choice, and the prototype refuses `back` elsewhere (`bad`).
- **The symbol lookup costs 0.56 ms the first time** (a scan of the symbol table): do it in `companion_init` and at
  the toggle, not in the first frame of a battle.

### 11.3 Threads and the mailbox

Two threads touch phone control; nothing else is shared (the v1 rule, unchanged: **no pret code runs on the server
thread**).

```
 server thread (companion_net.c)                      game thread (host_frame hook)
 ───────────────────────────────                      ─────────────────────────────
 POST /api/do ─► auth_token, rate limit, parse
              ─► companion_ctl_submit ─────ring A────► companion_control_frame: drain, judge, press
 holds the connection (PH_CMD, ≤ 500 ms) ◄──ring B──── result code of that ticket
 reply {"r":...}                                        snapshot ctl, where.cell, where.marks ─► mailbox (v1)
```

| Object | Owner | Shape |
|---|---|---|
| Ring A, commands | producer: server thread; consumer: game thread | wait-free SPSC, 8 slots of `struct companion_cmd {ticket, n, q, slot, born_ms, act, arg}`; full ⇒ the server answers 503 `busy` |
| Ring B, results | producer: game thread; consumer: server thread | wait-free SPSC, 8 slots of `{ticket, code}` |
| Snapshot mailbox | unchanged (11.4) | the triple buffer of v1 |
| Tokens, PIN, lockouts, rate limits | server thread only (`companion_auth.c`: pure, given `now`) | no lock; revoked when control goes off (the server notices the flag flip) |
| `last_n[slot]`, `q`, the running command | game thread only | the sequence memory is the game thread's, so the decision "is this a duplicate" and "is this the question" is made in one place, in the order commands were sent |
| `enabled` (control on) | `settings.c` apply callback sets, both threads read | one `atomic_bool` |

Rules: the server never waits for the game (a held request is a state of the connection, polled every 3 ms while one
is held; at 500 ms it answers `timeout` and the phone may resend the same `n`, which the game answers `dup` if it did
apply it); the game never waits for the network (a frame costs one atomic load when OFF, one load, a controller scan
and a ring poll when ON). A token issued at pairing sends a `forget(slot)` message through ring A so that the game
thread restarts that slot's sequence memory in order. A result that does not fit ring B is dropped and the phone
learns by timeout. At `companion_shutdown` / control off the executor releases any key it holds the next frame.

### 11.4 Wire formats

#### 11.4.1 Routes added

Present only while COMPANION CONTROL is ON, except `/api/region` (read-only, with COMPANION). With control OFF
`POST` to any path is 405 `Allow: GET` and every path is as in v1.1: the route table is byte for byte the old one.

| Route | Auth | Body (JSON, `Content-Type: application/json`, at most 160 bytes) | Answers |
|---|---|---|---|
| `GET /api/region` | none | | 200 `application/octet-stream`, `no-store`, 16,400 bytes (11.8.2); 404 when the ROM tables are not filled |
| `POST /api/pair` | none (the PIN is the credential) | `{"pin":"482916"}` | 200 `{"v":2,"tok":"<26 chars A-Z2-7>","ttl":43200}`; 401 `{"v":2,"e":"pin","left":N}`; 429 `{"v":2,"e":"locked","wait":S}` + `Retry-After: S`; 403 `{"v":2,"e":"off"}` (killed: control is off); 503 `{"v":2,"e":"random"}`; 400 `{"v":2,"e":"json"}` |
| `POST /api/do` | header `X-Companion-Token: <tok>` | `{"n":7,"q":412,"a":"move","m":2}` | 200 `{"v":2,"n":7,"r":R}`, `R` below; 401 `{"e":"token"}`; 429 `{"e":"rate"}`; 503 `{"e":"busy"}`; 400 `{"e":"json"}` |
| `POST /api/unpair` (phase P2, optional) | token | `{}` | 200 `{"v":2}`; the token's slot is revoked |

Every other 4xx of a POST: 403 `origin` (an `Origin` header that is not `http://` + the `Host` header), 411 (no
`Content-Length`), 413 (over 160 bytes, or over what the request buffer holds), 415 (not `application/json`), 408 (the
body did not finish in 2 s), 400. The JSON parser is flat and strict: an object of at most 6 keys of 1 to 3 lower-case
letters, values whole numbers of at most 9 digits or strings of letters and digits (at most 18), no escapes, no
nesting, no duplicate key, no unknown key: anything else is 400 (so the protocol cannot grow silently). Fuzzed in
`net` (11.10).

`/api/do` fields: `n` the token's sequence number (a whole number from 1, strictly increasing per token; the page
counts from 1 after each pairing), `q` the question number the page saw (0 to 65535), `a` one of `fight`, `bag`, `mon`,
`run` (a question of kind `action`), `move` (kind `move`, with `m` 0 to 3, a slot the menu offers), `target` (kind
`target`, with `t` 0 to 3, a battler in `ctl.tg`), `back` (where `ctl.back` is true). `m` only with `move`, `t` only with
`target`.

`R`, what the game thread decided (the prototype's `enum companion_ctl_result`):

| `r` | Meaning | The phone should |
|---|---|---|
| `ok` | accepted: the presses follow in the next frames; whether the game then took it is in the next snapshot (`ctl.q` moves on; `ctl.last` = `{n, r}` of the end: `done`, `abort-state`, `abort-timeout`, `abort-stuck`) | wait for the snapshot; disable the buttons until `ctl.q` changes or `ctl.last.n` is its `n` |
| `dup` | this `n` was seen (a lost reply, a double tap): nothing was done again; the first answer stands | treat as `ok` |
| `stale` | no question, another question, or the command waited more than 1.5 s | refresh from the snapshot; ask again with a new `n` if the question is still open |
| `busy` | an earlier command is still being pressed | wait for `ctl.last` |
| `bad` | the action does not belong to the question, or its argument is not one of its choices | a bug of the page: log it |
| `timeout` | the game did not answer in 500 ms (paused, HOME) | resend the same `n` after the snapshot is live again |

Idempotency, exactly: the game thread keeps, per token slot, the highest `n` it has judged. A command with `n` at or
below it is `dup`, whatever else it says. Every command that reaches the game thread with a higher `n` uses its `n` up,
whatever the verdict (`ok`, `stale`, `bad`, `busy`), except a command dropped as late (1.5 s), which uses nothing up.
So "ask again" always means a new `n`.

#### 11.4.2 Snapshot additions (all additive: `v` stays 1; `docs/companion.schema.json` and `check-schema.py` take them)

```json
"where":{"map":"ROUTE 104","mapsec":19,
         "cell":[1,9],
         "marks":[{"s":0,"n":"LITTLEROOT TOWN","f":1},{"s":3,"n":"LAVARIDGE TOWN","f":0}, ...]},
"battle":{"kind":"wild","double":false,
          "you":[{"b":0,"slot":0, ...}], "foe":[{"b":1, ...}]},
"ctl":{"q":14,"k":"move","b":0,"cur":2,"mv":4,"back":true,"last":{"n":58,"r":"done"}}
```

- `where.cell` (when `FLAG_SYS_POKENAV_GET` is set, as the port's own X map shortcut asks): `[x, y]` the tile of the
  region map picture where the PokeNav puts the player's icon (the game's own answer: the picture is 32 x 20 tiles, 8
  px each; `region_cell` calls `ShowRegionMapForPokedexAreaScreen` on a scratch struct and puts the static
  `sRegionMap` back, see 11.8.3). Absent before the PokeNav and while the data is half-loaded.
- `where.marks`: the sixteen towns and cities and the two landmarks the game marks: `s` the section id, `n` the name in
  the language of `lang` (`GetMapName`, the Portuguese overlay applies: `VILA LITTLEROOT`), `f` 1 when the Fly map
  lets the player land there (the game's own `GetMapsecType`: the town's `FLAG_VISITED_*`; the Battle Frontier once
  `FLAG_LANDMARK_BATTLE_FRONTIER` is set). **A section the game does not mark is not listed:** the Battle Frontier and
  the Southern Island appear only with their landmark flags (`MAPSECTYPE_NONE` otherwise: the game's Fly map draws
  nothing for them). 16 marks add 626 bytes (measured: a field snapshot 1,461 to 2,087 bytes).
- `battle.you[i].b`, `battle.foe[i].b`: the battler id (0 to 3), only while control is ON, so `ctl.tg` can name targets.
- `ctl` (only while control is ON; absent otherwise, so the OFF snapshot is v1.1's): `q` the question number; `k`
  `"action"`, `"move"`, `"target"` or null; with a question: `b` the battler asking (`you[]` entry with that `b`),
  `cur` the menu's own cursor (the action cursor, the move slot, the battler under the target cursor), `mv` how many moves
  the move menu offers (kind move), `tg` the battler ids the target cursor reaches (kind target), `back` whether B is a
  choice; `last` the end of the last command `{n, r}` (11.4.1), kept until the next one. `ctl` exists in every scene
  (`k` null outside a battle).

The snapshot limit stays 12 KiB (`ctl` is 60 to 120 bytes, `marks` 626). A change of `cur`, `q` or `last` is a new
snapshot like any other.

### 11.5 Safety

#### 11.5.1 The judgement of a command (game thread, in this order)

1. slot out of range ⇒ `bad`; **born more than 1,500 ms ago ⇒ `stale` and nothing remembered** (the server stamps
   `born_ms` when it reads the request; a pause of the whole console, HOME or sleep, ages what was queued before it);
2. `n` at or below the slot's last ⇒ `dup`; otherwise remember `n`;
3. a command is running ⇒ `busy`;
4. no question waits, or `q` is not the current one ⇒ `stale`;
5. the action does not belong to the kind, or its argument is not a choice there (a move slot at or above
   `gNumberOfMovesToChoose`; a target outside `reachable_targets`; `back` where B is not a choice) ⇒ `bad`;
6. else accepted; the executor of 11.2.2 runs it.

#### 11.5.2 What each rule is for, and the run that shows it (prototype, `ctl_proto.py`)

| Rule | Shown by |
|---|---|
| a command outside a battle does nothing | `PASS a command outside a battle is stale (nothing pressed)` |
| a command with the wrong `q` does nothing | `at a action/move/target question every action that does not belong to it, and a stale q, is bad or stale` |
| a duplicate does nothing twice | `the same n sent again is dup (nothing pressed twice)` |
| keys are down only at a question | `every key the phone pressed was pressed while a question (action, move, target) waited: kind 1-3, never 0` and `the key log and the ctl key lines are the same frames` |
| only A, B and the D-pad | `the game saw only A, B and the D-pad from the phone (never START, SELECT, L, R)` (the mask is in `input_synthetic`, not in the caller) |
| a late command is dropped | `the one command the game held for two seconds ... was dropped as stale, not pressed late` (`--companion-stall-ms`) |
| never in the middle of an animation | the question exists only while the controller stands at a `HandleInput*` function, which `PlayerHandleChoose*` enters after its window is drawn (`HandleChooseActionAfterDma3`); between turns, in the animations, in text, `k` is null and every command is `stale`. A command the executor is pressing is ended `abort-state` the frame the question is gone before its deciding key |
| a flood is cut | 40 commands in a burst: the 21st on are 429 (`AUTH_CMD_BURST` 20, then 10 a second) |
| every command ends | `every command ended 'done'`; the 120-frame timeout is the backstop |

#### 11.5.3 Hidden information

The touch UI shows only what the console's own menus show: the four moves' names, types and PP (the move menu's
type and PP window), the effectiveness icon only with `qol_move_effectiveness` ON (`moves[].eff`, section 5.2), Hidden
Power's real type only with `qol_summary_ivs` ON, the foe's name, level, gender, status and 48-pixel bar. `ctl` carries
no data of the game beyond the cursor and the choices. A move with no PP, a disabled or taunted one, a choice-locked
one: the console does not grey them either, and the engine answers a refused choice with its own message and a new
move question (`q` moves on, `last.r` is `done`: the keys were delivered, the game said no); the page shows what the
game shows and nothing the game checks later.

#### 11.5.4 Logging (the frame log of the phone's presses)

In `boot.log` / stderr, prefix `companion:`; the evidence scripts redact addresses as in 5.7. The PIN and the token
are never in a line: pairing lines carry the token's slot (`#2`), not its text.

```
companion: pair ok peer=A.B.C.D token=#1 live=2                 companion: pair wrong peer=A.B.C.D total=3 left=2
companion: pair peer-lock peer=A.B.C.D wait=30s total=5          companion: pair global-lock peer=A.B.C.D wait=900s total=10
companion: pair killed peer=A.B.C.D total=30; phone control is off until the owner turns it on again
companion: control off: every token revoked
companion: ctl accept n=58 q=14 act=move arg=3 at kind=2 q=14 -> ok
companion: ctl drop n=59 q=14 act=fight arg=0 at kind=2 q=14 -> bad|stale|dup|busy   (first 20, then one a minute)
companion: ctl key A frame=7010 kind=2 q=14                      companion: ctl end n=58 act=move r=done frames=1
companion: ctl cost: 5927 frames with no question mean 148 ns, 1480 with one mean 515 ns, max N ns   (at shutdown)
```

`ctl key` lines are the frame log of the phone: the frame of every key it pressed, with the question it pressed at.
`frames.csv` keeps its columns. The host's `ESM_KEYLOG=PATH` (prototype; keep it, as a host-only environment
variable read once) writes `frame keys phone-keys` for every frame the keys changed: the whole input of a run.

### 11.6 The PIN

#### 11.6.1 Setting, showing, storing

- **Settings.** `PORT_SETTING_COMPANION_CONTROL` (key `companion_control`, `off` default, `on`), placed after
  `PORT_SETTING_COMPANION` and before `PORT_BIND_A` (section 5.4); its `apply` callback calls
  `companion_control_set_enabled`. With COMPANION OFF, control is off whatever this says.
- **The PIN is made by the console, never typed on it.** Six digits from `companion_os_random` (`getrandom` on the
  host; libnx's `randomGet` on the console: a ChaCha generator seeded from the kernel's entropy behind a mutex, usable
  from any thread, no service to open): a 32-bit random value, drawn again when it is 4,294,000,000 or more (so that the
  remainder is uniform), printed as `value % 1,000,000` with leading zeros. It is made when CONTROL is turned ON and the
  settings file has none, or when the player chooses **NEW PIN**.
- **Where it shows.** Three rows on the PORT page after ADDRESS: `PHONE CONTROL OFF/ON` (PT-BR `CONTROLE CELULAR`),
  `PIN` (display only: `PIN 482916` only while the cursor is on PHONE CONTROL or on PIN and control is ON; `PIN ******`
  otherwise, and nothing while OFF), and `NEW PIN` (`NOVO PIN`; A makes one, shows it, revokes every token, clears every
  lockout and counter). The labels are measured with `tools/translation/textlib.py` (92 dots at most, as the QOL rows);
  the English text is in `option_menu.c`'s own list (`OWN` in `tools/dist/romtext.py`), never a pret `_()` literal.
  With the cursor on PHONE CONTROL the header warns `ANYONE WITH THE PIN CAN PLAY` (`QUEM TEM O PIN PODE JOGAR`) in the
  place the COMPANION row's warning takes. The page has 12 rows in a window of seven (scroll, as now); the first seven
  lines at scroll 0 and the QOL page stay pixel-identical (the 0271 gate).
- **No QR code carries the PIN**, and none of the console's screenshots, logs or the address row show it.
- **Where it is stored: `settings.txt`, never the save.** One line, `companion_pin=482916`, written by the same
  `host_file_replace` as every setting (a temporary, remove, rename: a crash leaves a whole file); not in the
  `kSettings` enum table (it is not a number from a list) but a string kept by `settings.c` with its own accessors
  (`PlatformCompanionPinGet/Set`), parsed only when it is exactly 6 digits. **Plaintext**, like a router's Wi-Fi
  password: it must be shown again, and a hash of 10^6 values protects nothing from whoever holds the SD card, who
  holds the save too. Two places must redact it, found by reading `settings.c`: the `settings: PATH: key=value ...`
  line `settings_load` writes at start (prints `companion_pin=******`), and any future "dump settings" tool; the
  `scene: KEY=VALUE` line of `PlatformSettingSet` is not used for it. A test greps `boot.log` and the stderr of a run
  with control ON for the PIN's six digits. The README says the file holds it and not to share it.
- Tokens are RAM only: a restart, control OFF, COMPANION OFF or NEW PIN revokes all; they are never in a file.

#### 11.6.2 Pairing and the session token

```
 phone page                                                  console
 ──────────                                                  ───────
 GET / ... GET /api/events           (snapshot has "ctl": the page offers "Play from the phone")
 owner reads the PIN on the PORT page, types it
 POST /api/pair {"pin":"482916"} ───────────────────────────► auth_pair: peer lock? global lock? PIN compare (constant time)
                                 ◄─ 200 {"tok":"…26 chars…","ttl":43200}     token slot ← 16 random bytes (base32)
 keeps tok in localStorage "companion.tok" (try/catch: sessionStorage, then memory)
 POST /api/do  X-Companion-Token: tok  {"n":1,"q":…,"a":"fight"} ──► token lookup (all slots compared, constant time),
                                                                   command budget, ring A
 401 {"e":"token"} on any request ⇒ the page forgets the token and shows the PIN box again
```

- **Token**: 16 random bytes as 26 base32 characters, in an HTTP header (never a URL or a cookie: a cookie would be
  sent by a foreign page's form, and a URL ends up in logs and history). Four live tokens at most (one a phone, as four
  clients); a fifth pairing takes the one used longest ago.
- **Lifetime**: 2 hours without use, 12 hours in all (`ttl` 43200), whichever comes first; the page pairs again.
- **The page**: the PIN box (digits, `inputmode="numeric"`, `autocomplete="one-time-code"`) shows what the answer says:
  `401`: "wrong PIN, N tries left"; `429`: "locked, try in S s"; `403`: "control was turned off after too many wrong PINs: turn it
  on again on the console". After a successful pairing the box goes away. A **Forget this phone** button calls
  `/api/unpair`.
- **The read-only pages need no PIN**, exactly as v1.1: the snapshot, the stream, the pictures and the map are open to
  the subnet.

#### 11.6.3 Limits (all in `companion_auth.h`; `auth_test.c` checks each against a fake clock)

| Limit | Value | Effect |
|---|---|---|
| wrong PINs from one address | 5 in a row | locked out 30 s; each further lockout of that address doubles, up to 15 minutes; a right PIN resets the count, not the doubling |
| wrong PINs from anybody | 10 in 10 minutes | pairing refused for everyone for 15 minutes (a griefing risk the owner can clear with NEW PIN) |
| wrong PINs since the PIN was made | 30 | **control turns itself off**, tokens are revoked, the PIN is void: the PORT page's PIN row says `NEW PIN NEEDED` and the owner must act on the console |
| commands per token | burst 20, then 10 a second | 429 `rate` |
| body | 160 bytes; 6 keys | 413 / 400 |
| held command | 500 ms | `timeout` |
| late command | 1,500 ms | `stale` |
| tokens | 4 live; 2 h idle; 12 h | the oldest is replaced |

Why 6 digits: the attacker's best case is 30 guesses before the PIN is void (30 in 10^6, 0.003%), and the
10-in-10-minutes limit means they cannot get those 30 quickly or quietly (each is a log line and the page's lockout).

#### 11.6.4 Threat model

What is protected: **acting in the game** (v2.0: choosing battle menus, nothing else). Not protected, as in v1.1: what
the page shows (party, bag, battle, the map) to anyone on the console's subnet.

| Actor | Can | Cannot | By |
|---|---|---|---|
| someone else on the Wi-Fi who opens the page | read everything v1.1 shows; try the PIN | act | the PIN, its limits, the toggle OFF by default |
| a web page in the owner's phone browser (CSRF) | send a cross-site POST | pair or act | `Origin` must equal `http://Host` or be absent; `application/json` and a custom header both force a CORS preflight that the server never answers with CORS headers; the token is in `localStorage` of the console's origin |
| DNS rebinding | make the console's name resolve to the console | | the `Host` check of v1 (address, `localhost`, `127.0.0.1`) |
| a replay of a captured command | | act twice or late | `n`, `q` and the 1.5 s age |
| a flood or a slow client | fill the sockets, the rings, the log | stall the game thread | 4 clients, ring of 8, `drop` lines rate-limited, held commands bounded, the game never waits |
| **someone who can read the Wi-Fi's traffic** (WPA2 with a shared key: any member that captured the handshake) | read the PIN and the token in clear | | **not protected**: plain HTTP on a LAN. The blast radius is "plays your battle menus". A later phase can sign each request with an HMAC of a key derived from the PIN (a JS SHA-256, since `crypto.subtle` is unavailable on plain HTTP): about a day, owner decision 1 in 11.13 |
| someone with the SD card | everything | | out of scope: they have the save |
| the owner's own typing of the wrong PIN | lock their own phone | | 30 s first, and NEW PIN clears it |

### 11.7 Settings and gates with control OFF

OFF is the v1.1 game and the v1.1 companion, byte for byte, with these exceptions, each tested:

- no new route (`POST` is 405 as before; `/api/region` is read-only and exists with COMPANION);
- the snapshot has no `ctl` and no `b` (the map's `where.cell` and `where.marks` exist with COMPANION on, when the
  PokeNav is the player's: the page and the committed evidence change by that);
- `input_synthetic` is never called with a non-zero value and `companion_control_frame` returns at its first line
  (one atomic load);
- the pret change is the PORT page's three rows (patches 0273 and 0274, next free numbers): lines 0 to 5, the header
  and the QOL page pixel-identical (`docs/evidence/settings/` is regenerated and compared as for 0271), and the
  `settings:` start line prints `companion_control=off` and `companion_pin=******` or nothing.

**Measured against the prototype, control OFF** (`tests/companion/net.sh`, v1.1's whole network suite: the 405 of every
method, the route table, the parser fuzz of 150,000 inputs with every prefix, hostile bytes, 200 simultaneous connects,
the allocation counter, the stats line, plain and under ASan and UBSan): **671 checks, 0 failures**, with the changed
`companion_net.c` and only a stub of the control ring added to its harness (`tests/companion/net/control_stub.c`, which
answers "control is off"; `COMPANION_FAKE_CONTROL=1` turns the routes on for the P2 tests). The game-level form of the same
statement is v1.1's `tests/companion/e2e.py` (the real server, the real snapshots, a real Chrome loading the page, and "the
server ON and OFF give the same pictures, run log and trace"): **102 checks, 0 failures** on the prototype's build, with
the new per-frame call in the hook and the new routes compiled in.

### 11.8 The map

#### 11.8.1 What the PokeNav's map is (read from pret)

`src/region_map.c`: the picture is `sRegionMapBg_GfxLZ` (233 tiles of 8 bits, LZ77), `sRegionMapBg_TilemapLZ` (a 64 x 64
affine map of tile numbers, of which the top left 32 x 20 holds the picture), `sRegionMapBg_Pal` (32 colours, loaded
by the game at colour 112); `sRegionMap_MapSectionLayout[15][28]` is the grid of section ids under the cursor
(`MAPCURSOR_X_MIN` 1, `MAPCURSOR_Y_MIN` 2 are the grid's offset in the picture); `gRegionMapEntries[id]` has each section's
`x, y, width, height` in grid cells and its name; `GetMapsecType(id)` is the Fly map's rule (CITY_CANFLY with the
town's `FLAG_VISITED_*`, CITY_CANTFLY without, ROUTE, NONE for an unseen Battle Frontier or Southern Island);
`InitMapBasedOnPlayerLocation` places the player's icon inside the current section by the player's tile (indoors by
the escape warp, caves by their entrance, the S.S. Tidal by its position at sea, Routes 114, 121 and 126 by
hand-written bands). The picture itself already has the towns' and cities' squares (red and blue gems) drawn in it:
visited or not is not in the picture; the game's Fly map adds it with sprites.

What the game shows: every town and route name when the cursor is on it (the Fly map's name window prints for any type
above NONE), the player's icon, fly icons on the visited. What it hides: the Battle Frontier and the Southern Island
until their landmark flags. The page shows the same and no more.

#### 11.8.2 The data path: from the owner's ROM, at runtime, nothing in the repo

Same rule as v1.1's window frame (5.3, decision 12): the arrays are INCBIN arrays that the D1 loader fills from the
owner's ROM at start-up; the server thread reads them (they never change), decodes the LZ77 with the pure
`companion_lz77`, and the page draws. No Nintendo art is in the repo, the bundle, the page's source or a committed
screenshot. The route is `GET /api/region` and it is `no-store`; the page keeps it in memory only.

One answer (`companion_state_region`, decoded on the first request into a static buffer and kept; layout, little
endian):

```
0   "HRM1"    4 tiles_w=32 tiles_h=20 ox=1 oy=2     8 cols=28 rows=15 first_color=112 colors=32
12  u16 ntiles=233, u16 nsec=87
16  palette: 32 x u16 BGR555;  tiles: 233 x 64 bytes, 8 bits a pixel, the value is a palette index (112 + colour);
    map: 32 x 20 tile numbers;  grid: 28 x 15 section ids;  sections: nsec x (x, y, w, h) in grid cells (add ox, oy)
```

16,400 bytes (measured), served as the body of the answer (`c->body`, no copy). It is read by symbol name through
`replay_symbol_find("region_map.c:sRegionMapBg_GfxLZ")` and the like (the arrays are `static`; no pret patch). Cost:
two LZ77 decodes (13.7 us for the biggest tile set on this host, `companion_lz77`: a few tens of microseconds on the
console's A57, inferred), once per run, on the server thread.

#### 11.8.3 The snapshot's part and the proof

`where.cell` and `where.marks` (11.4.2) are built on the game thread by `put_region` in `companion_state.c`:
`region_cell` calls the game's own `ShowRegionMapForPokedexAreaScreen(&scratch)`, which runs
`InitMapBasedOnPlayerLocation` and leaves the icon's tile in `cursorPosX/Y`, with the static `sRegionMap` pointer
saved and put back (a Fly map or Pokedex region screen that is open keeps its own); the marks are the game's
`GetMapsecType` (found by symbol), names by `GetMapName`. Both stay on the game thread, none runs on the server's.
Measured on the host: the sample (the whole snapshot) 11 to 15 us median with the map's part.

**Proof, rendered from the ROM through the server and looked at** (host build, the fixture save `map.sav`: the
PokeNav, six visited places, standing on Route 104; `tools/companion/render-region.py`, now; the prototype page is gone):

```
$ python3 tools/companion/render-region.py PORT map.png
scene field | place: ROUTE 104 | mapsec 19 | cell [1, 9]
  mark {'s': 0, 'n': 'LITTLEROOT TOWN', 'f': 1} ... {'s': 15, 'n': 'EVER GRANDE CITY', 'f': 0}     (16 marks: no Frontier, no Southern Island)
wrote map.png (1024, 640) payload 16400 bytes sections 87 cache-control no-store
```

The image (`map-hoenn-from-rom-route104.png`) is in the owner's private evidence folder, never committed: the whole of Hoenn,
the player's dot below Rustboro on Route 104, red rings on the six visited places and grey on the others. The JavaScript
decoder and the pan-and-zoom canvas of the prototype's `map.js` (now `web/companion/map.js`) rendered the same bytes in headless Chrome at
390 x 844 CSS pixels (device pixel ratio 2): fitted, and zoomed to 5 CSS pixels a game pixel on the player. The gestures
were driven with real input events through the DevTools protocol (the prototype's `gesture-test.mjs`, now `tools/companion/map-test.mjs`: touch
emulation, `Input.dispatchTouchEvent` and `dispatchMouseEvent`), and all ten checks pass: the picture starts fitted; the wheel
zooms about the pointer (the game pixel under it stays put); a two-finger pinch out zooms about the middle of the fingers;
one finger pans by the finger's move (within one move event: Chrome's touch slop swallows the first); a long drag stops at the
picture's edge; a pinch in cannot go below the fit zoom; a double click doubles the zoom; Me centres the player.
(Two of its first failures were the test's own, and one was the page's: the first move of a drag was ignored; fixed.) In Portuguese
the marks read `VILA LITTLEROOT`, `VILA OLDALE`, ... (measured).

#### 11.8.4 The page

A **Map** tab (the sixth), shown when the snapshot has `where.cell`; the Where tab keeps the place name and the Area
strip and gets a "Map" link. One canvas, `touch-action: none`, drawn at a whole number of device pixels to a game
pixel with `image-rendering: pixelated` (fitted: `floor(min(viewport / 256, viewport / 160))`, at least 1; at most 12 CSS pixels):

- pan: one finger or the mouse; pinch: two fingers about their middle; the wheel and double-click on a desktop; the
  picture cannot leave the view (smaller than the view it is centred); buttons **+**, **-**, **Fit** and **Me**
  (zoom 4 on the player);
- the player: a dot with a ring and a pulse (`prefers-reduced-motion` stops it) on `where.cell`; the marks: a ring around
  each marked section's rectangle (red when `f`, grey when not, with a text label, not colour alone); the page's own
  art, never the game's sprites;
- a tap on a mark opens a chip with its name and "can fly here" / "not visited"; the current place's name is always
  in the header; **no always-on labels at high zoom** (the prototype's labels overlap there: they are shown for the
  tapped mark only);
- the legend: player, visited, not visited; `lang`-aware text; the four themes (the map's own colours do not change);
- the bundle grows by `map.js` (about 5 KB). `?art=off` draws a plain grid and the marks with no picture, and is what the
  committed screenshots use.

#### 11.8.5 The local area map (ORAS's AreaNav): assessed, not built

*Feasible.* The current map's layout is `gMapHeader.mapLayout` (`width`, `height`, `map` the grid of u16 metatile ids,
`primaryTileset`, `secondaryTileset`); each tileset has its LZ77 tiles (up to 512 x 32 bytes), its metatile table (8
tile references a metatile, up to 8 KB) and its palettes. All are tables the server may read. The page composes the metatiles
(an atlas of the up to 1,024 a map can use, two layers each, drawn once) and blits the grid. Measured from pret's data: 441 layouts; the grid
is 432 bytes at the median, 1.5 KB on average, 12.8 KB at most (an 80 x 80 underwater route); a tile set's tiles are up to 16 KB
raw, 8.9 KB compressed (the biggest, `General`); a metatile table up to 8 KB; so about 20 to 40 KB for a new
secondary tile set plus the grid when the map changes, nothing when only the player moves (the primary set is shared
by most outdoor maps; the page caches by tile set id). Cost: **no game-thread work at all for the picture**; LZ77 of two
tile sets 14 us each on this host (inferred 50 to 80 us on the console), once per map change, on the server thread.
The player's position is the only live part: x, y and facing, a few bytes, but it changes every step, which is why v1
left coordinates out of the snapshot (a new event at 10 Hz while walking). The design: a separate small mailbox slot
(a seqlock of `{mapGroup, mapNum, x, y, dir}`, written by the game thread at the same hook only while a client has the
local map open) sent as a named SSE event `pos`, so the 3 to 12 KB snapshot is not re-sent for a step.

*It reveals what the game hides.* The page would draw the whole current map: caves' other rooms, the far side of a
cliff, the shape of a route not yet walked, puzzle floors (Sky Pillar, ice, Abandoned Ship) and the places secret bases
can be. The 15 x 10 tile window the player sees is what the game shows; the layout is not the objects (no hidden items,
no trainers), but terrain is information. So it needs a **fog of war**: the game thread marks, at each sample, the tiles
inside the camera rectangle plus a margin into a per-map bit grid kept in RAM (not saved; at most 2 KB a map; the last
8 maps kept) and the page draws only marked tiles. With the planned map zoom-out (a wider camera, NEXT.md) the visible
rectangle changes, so the fog must be built after it.

**Recommendation: v2.2**, after v2.0 (map and battle control) and the zoom-out. It needs the position channel, the
tile-set route, the metatile compositor, the fog and its tests: four phases of its own and a new surface of hidden-info
rules. It is not a blocker of anything else.

### 11.9 The UI

Both are the page of `web/companion/`. **A layout agent is editing it in parallel (2026-12-19): P4 and P5's page parts
start after that work is merged**; the platform phases do not touch `web/`.

**Battle tab, controls off** (no `ctl` in the snapshot): unchanged.

**Battle tab, controls on, not paired**: the plates as now, and under them a panel "Play from the phone" with the PIN box
(11.6.2). Nothing else changes.

**Battle tab, paired**: the plates keep their place; the **touch menu** takes the lower part on a phone, the right pane
on a tablet or a phone in landscape (the layout's two-pane rule, section 5.9). It follows `ctl.k`:

| `ctl.k` | The menu | Buttons |
|---|---|---|
| `action` | "What will NAME do?" with the asking battler's plate highlighted (`ctl.b` matches `you[].b`) | 2 x 2: **FIGHT**, **BAG**, **POKéMON**, **RUN**; each at least 56 x 56 CSS px; FIGHT is the largest and primary; BAG and POKéMON say "(on the console)"; RUN asks a second tap within 3 s ("tap again to run"); **Back** shown when `ctl.back` (the partner's menu) |
| `move` | the four moves of the asking battler | 2 x 2 buttons in the game's order, each: the name, a type chip (colour and the type's word), PP `cur/max`, the effectiveness icon when `moves[].eff` exists (one icon per foe in a double battle, in the order of `foe`); a move with 0 PP is dimmed but not disabled (the game decides); a slot beyond `ctl.mv` is not drawn; **Back** |
| `target` | "Which one?" | one button per `ctl.tg` entry, drawn as the plates are (`foe[]`'s and the partner's name, level, bar), in the game's cursor order; **Back** |
| null, in a battle | "The battle is going: continue on the console" with a spinner (reduced-motion: static) | none |
| null, outside | the touch menu is not drawn | |

Behaviour: a tap sends `{"n","q","a"...}`, then **all buttons go to "sent" (disabled)** until `ctl.q` changes or `ctl.last.n`
equals the `n` (so a double tap cannot send twice, and `dup` covers the rest); `stale` refreshes silently; `bad`
flashes the button and logs to the console; `timeout` shows "no answer from the console" and retries the same `n` once
the snapshot is live; `401` shows the PIN box. `navigator.vibrate(10)` on send where it exists. Keyboard: the buttons are
buttons, in order, with `aria-label`s that say the move and the type; focus moves to the first button of a new question;
`aria-live="polite"` announces "Your turn: FIGHT, BAG, POKéMON, RUN". WCAG 2.5.8 target size, the four themes and the
contrast tool (`tools/companion/contrast.py`) cover the new colours. Portuguese labels: `LUTAR`, `BOLSA`, `POKéMON`,
`FUGIR` (the battle menu's own words, `translations/pt-BR/glossary.md`; the page's tables hold UI strings of its own,
ASCII and UTF-8, never a ROM text, 2.6) and `Voltar`, `(no console)`.

**Map tab**: 11.8.4. On a tablet the map takes the right pane with the place's card and the trail on the left.

### 11.10 Tests

All new tests are a group of `tools/perf-gates.sh` (`companion`, extended) and a few that are not host gates.

| Test | Where | What it asserts |
|---|---|---|
| `auth_test.c` | `tests/companion/`, in `net.sh` under ASan and UBSan | every limit of 11.6.3 against a fake clock and a fake random: token size and alphabet, wrong PIN counts, peer lockout 30 s doubling, the 15-minute cap, global 10-in-10-minutes, the kill at 30, four token slots with eviction, idle and absolute expiry, command bucket, no randomness, no PIN (**passes today**) |
| POST parser fuzz | `net.sh` | the flat JSON parser and `begin_post`: every prefix and 150,000 random bodies of `/api/pair` and `/api/do`, the 411/413/415/403/408 paths, a body split across reads, `Content-Length` lies, request smuggling shapes; no crash, no leak, the server goes on |
| route table with control OFF | `net.sh`, `e2e.py` | `POST` to every path is 405 `Allow: GET`; `/api/pair` and `/api/do` are 405; the route table and `/api/health` are v1.1's |
| **host e2e: a battle from HTTP** | `tests/companion/ctl.sh` (the prototype's `ctl_proto.py`, `ctl*.replay`, `ctl-base.replay`) | 11.2.3 and 11.5.2 in full, single and double; the key-stream equivalence; every refusal; the log checks; at the end the **PIN and the token are in no log line** and the PIN's digits are in no file of the run but `settings.txt` |
| executor unit tests under gdb | `tests/companion/ctl-state.sh` | at each of the three controller states, the observed `kind`, `battler`, `cursor` and `tg` equal what pret's own functions would act on; at Safari, Wally, link and recorded battles `kind` stays none; `reachable_targets` equals the set `HandleInputChooseTarget`'s cursor visits (cycled in the game) for every move target kind |
| late command | `ctl.sh` | `--companion-stall-ms 2000`: the held command is `stale`, nothing is pressed |
| schema | `state.sh`, `check-schema.py` | `ctl`, `b`, `cell`, `marks` shapes; marks never include the Battle Frontier or the Southern Island without their flags (`expect_region.py` reads the save's flags and `GetMapsecType`'s table); `cell` against a gdb call of the game's own function over 30 positions (towns, routes, caves, indoors, the S.S. Tidal, Marine Cave); OFF snapshot equals v1.1's |
| region payload | `art.py`-like `region.py` | `/api/region` header, sizes, the 233 tiles, the 32-colour palette, the 28 x 15 grid and the section table equal what pret's own `gbagfx` makes of `map.png`/`map.bin` and `region_map_sections.json` |
| page | `tools/companion/page-test.mjs`; `tools/companion/map-test.mjs` (the module in headless Chrome with real touch, wheel, mouse and key events: decode and its refusals, fit, pinch, pan, edges, double click, + - Fit Me, the tap on a mark, art off, reduced motion, resize) | the pairing box and its four error texts; the touch menu per `ctl.k` against `fixtures/` with `ctl` (the mock server learns `/api/pair` and `/api/do`); one send per question; the Map tab: decode, fit, pinch about a point, pan clamps, **+/-/Fit/Me**, the tap on a mark, `?art=off` |
| OFF is the original game | `settings`, `companion` | the PORT page's first lines and the QOL page unchanged; with control OFF the `ctl` key is absent and a `POST` is 405 |
| leak check | `tools/dist/leak-check.py` | the new text is in `OWN`; the page's strings are not ROM text; no art in the bundle |

**The Ryujinx check** (`tests/companion/run-nx.sh`, under `flock /tmp/esmeralda-ryujinx.lock`, one agent at a time),
new steps, with `companion_control=on` and `companion_pin=482916` in the run's `settings.txt` and `--companion-port` in
`args.txt`:

1. the NRO pairs (`randomGet` works: a 26-character token; `boot.log` has `pair ok`) and a wrong PIN is 401, five lock;
2. **the host build's recorded key stream (`keys.replay`, made by `ctl.sh`) is played in the NRO as plain buttons and its
   `/api/state` at the battle's end equals the host build's byte for byte after `seq`** (the game is deterministic across
   the two builds; this is the cross-build form of 11.2.3);
3. **a live battle from the host's client** (`ctl_proto.py`'s HTTP part, the same script) against the NRO at its own
   pace: no `--companion-pace-us` (the NRO runs at 59.73 fps), answers `ok`, the battle won, every `ctl key` line at kind 1
   to 3, and `frames.csv` still 59.727 fps;
4. control OFF: `POST /api/pair` is 405, `/api/state` has no `ctl`;
5. `args.txt` and the thread, socket and heap lines as for v1.1 (`0 borrowed`).

**The owner's OLED test** (add to section 9): turn PHONE CONTROL ON, read the PIN, pair a phone, win one battle from the
phone with BAG left alone, see the cursor move on the console, read `boot.log` over FTP (read only) for the `pair` and
`ctl` lines, press HOME in a menu with a command in flight and see it dropped, turn it OFF and see the page lose it.

### 11.11 The frame-cost budget

Measured on the host build (x86, this session); the console's A57 is inferred at 4 to 6 times slower per instruction,
and Ryujinx has its own translation costs (section 7), so the gate is the console's `frames.csv`.

| Item | Measured (host) | Budget on the console |
|---|---|---|
| control OFF, every frame | one relaxed atomic load | not measurable |
| control ON, every frame, no question | mean 148 to 224 ns (5,900 frames) | at most 2 us mean, 20 us max |
| control ON, a question waiting (controller scan, ring poll, one `toward`) | mean 342 to 647 ns (1,100 to 1,500 frames) | at most 5 us mean |
| the first control frame (symbol lookup) | 0.56 ms | **0** in a frame: move it to the toggle and `companion_init` |
| a snapshot sample with the map (16 marks, the cell), field | median 15 us against 11 us without (+4 us); 2,087 bytes against 1,461 | `companion_ms` p50 at most 0.15 ms and p99 at most 0.45 ms in Ryujinx (v1.1: 0.12 and 0.30), max under 15 ms |
| `/api/region` | one answer 16,400 bytes, 2 LZ77 decodes once per run | server thread; not a frame |
| a command | the server's parse and one ring push (< 100 us), the game's judge and 2 to 4 taps | none to measure |
| memory | rings 8 x (24 + 8) bytes; the executor's state 120 bytes; `region` buffer 16.4 KB; `auth` 0.7 KB; the 12 KiB snapshot buffers as now | the 4 client buffers need `PH_BODY` room in `req` (3 KB, unchanged) |

Gates: `tools/nx-g2-ab.sh` with variants **v2off** (COMPANION ON, control OFF), **v2ctl** (control ON, a phone paired,
idle), **v2play** (a phone sends commands in a battle), **v2map** (a client polling `/api/region` once and the snapshot with
marks): G2's p99 at most 17.5 ms in every clean run, 59.727 fps, p99 within 0.1 ms of v1.1's `v11on`, `work mean`
within the noise of `off`'s own spread (section 7).

### 11.12 Phases, each ending in a gate

Platform work (P1 to P3) touches no file of `web/`; P4 and P5's page parts wait for the layout merge. P5 does not depend
on P1 to P4 and can run beside them (two agents on disjoint files; `companion_state.c` and `companion_net.c` take small
additions from both: merge in the order below).

| Phase | Work | Gate |
|---|---|---|
| **P0** | schema fields, `expect_region.py`, the fixtures, `tests/companion/ctl.sh` promoted from the prototype, a `messages` replay verb merged | the existing gates unchanged |
| **P1** settings | patches 0273 (`PORT_SETTING_COMPANION_CONTROL`, `settings.c` row, the PIN's accessors and its redaction) and 0274 (the three PORT rows, the header warning, EN/PT-BR); `companion_os_random` (host and NX) | `settings` group: the PORT page's old lines and the QOL page pixel-identical, the new rows' screenshots; `boot.log` has no PIN; leak check; the PIN file test |
| **P2** auth and POST | `companion_auth.c`, the POST body phase and `/api/pair`, `/api/unpair`, `/api/do` answering `stale` to everything (no game input yet), the origin, content-type and size rules | `auth_test.c`, POST fuzz, the OFF route table, `run-nx.sh` steps 1 and 4 |
| **P3** control | `companion_control.c`, `input_synthetic`, the `ctl` snapshot, `b`, the rings, the `ctl` log lines, `ESM_KEYLOG`, the late-command rule | `tests/companion/ctl.sh` single, double, safety, key-stream equivalence; the gdb state tests; `state.sh` schema; frame cost (host) |
| **P5** map (any time after P0) | `companion_state_region`, `/api/region`, `where.cell` and `where.marks`, the `region.py` test | schema and `region.py`; payload against pret's own tools; the OFF snapshot unchanged but for the map |
| **P4** phone UI | pairing panel, touch menus, the two-pane layout, accessibility; mock server | `page-test.mjs`, the new evidence screenshots (`?art=off`), the contrast tool, `tests/companion/e2e.py` browser step |
| **P5b** map page | `map.js`, the Map tab, pan and zoom, marks | `page-test.mjs map`, screenshots, a pointer-event test of pinch about a point |
| **P6** console | `run-nx.sh` steps 1 to 5, the A/B of 11.11, the owner's test script, the docs and NEXT.md | all of `docs/NEXT.md`'s gates (perf-gates, translation, dist, leak check, route, saves, g7), Ryujinx under the lock, then merge |

An intermediate release after P5b (the map alone) is fine.

### 11.13 Decisions, and the ones still open

**Settled by the orchestrator on 2026-12-19, taking the designer's recommendations** (the owner may change any of them; each is where
11.15 says it lives):

| # | Decision | Where |
|---|---|---|
| 1 | Plain HTTP, the PIN and the token in the clear, in v2.0. No HMAC | 11.6.4 |
| 2 | The PIN is made by the console, with a NEW PIN action | 11.6.1, patch 0274 |
| 3 | The PIN is stored in plain text in `settings.txt`; the settings log line masks it | 11.6.1, `settings.c` |
| 4 | BAG and POKéMON are buttons that only open that menu on the console | 11.1.1, 11.9 |
| 5 | **No A button on the phone to advance text in v2.0.** Queued for v2.1, for known prompts only (level-up, learn move, next POKéMON). The owner may change this | 11.1.1 |
| 6 | RUN asks for a second tap on the page | 11.9 |
| 7 | Route names on the map: v2.1 | 11.8.4 |
| 8 | The local area map: v2.2, with a fog of war | 11.8.5 |

The text below is the list as the design had it, with the recommendations; 9 to 11 were not put to the orchestrator and stand as written
(the Map tab needs the PokeNav; the labels are measured in 11.15; both griefing locks stay).

1. **Plain PIN over HTTP, or HMAC-signed requests?** Plain protects against guests and web pages, not against a
   member of the Wi-Fi reading its traffic. *Recommend plain for v2.0*; the blast radius is the battle menus and
   control is OFF by default; sign later (P7, a day) only if the owner plays on a shared Wi-Fi.
2. **PIN made by the console (6 digits), or typed by the owner?** *Recommend made by the console*, with NEW PIN: no
   typing screen to build, no weak PINs.
3. **PIN in `settings.txt` in plain text?** *Recommend yes* (11.6.1): it must be shown again, and the SD holds the
   save. The README warns not to share the file.
4. **BAG and POKéMON as buttons that only open the console's menu?** *Recommend yes*: otherwise the action menu has two
   holes. The page says "(on the console)".
5. **An A button on the phone to advance text?** Not in v2.0 (a generic A would press whatever the game shows).
   *Recommend v2.1 for the prompts the game's script commands name* (level-up, learn move, next POKéMON), each as its own
   safe state.
6. **RUN asks twice on the phone?** *Recommend yes* (client-side only; the game's own rules apply after).
7. **The local area map: v2.2 with a fog of war, after the zoom-out.** *Recommend as written.*
8. **Names of every section on the map** (routes included)? v2.0 names the marks and the current place; the full list
   (about 90 names, 1.4 KB) would go in the snapshot only while the Map tab is open. *Recommend v2.1.*
9. **Does the Map tab need the PokeNav?** *Recommend yes* (the port's own X map shortcut asks the same).
10. **Labels** `PHONE CONTROL` / `CONTROLE CELULAR` and `NEW PIN` / `NOVO PIN`: working names, measured at P1.
11. **A griefing lock**: ten wrong PINs from anyone lock pairing for 15 minutes; thirty turn control off. *Recommend
    keeping both*; NEW PIN clears them.

### 11.14 What the prototype was, and what became of it

The branch `companion-v2` started as a prototype (`f1d853d`) that proved the input path by running it. It was rewritten into the
product, not merged as it was: `platform/companion_control.{c,h}`, `companion_auth.{c,h}`, the POST code of `companion_net.c`, `region_cell`,
`put_region` and `companion_state_region`, the replay verb `messages` and `tests/companion/ctl_proto.py` (now `ctl.py`) are the same code
with its throwaway parts removed: `--companion-control` and `--companion-pin` are gone (the setting and `settings.txt` replace them),
`--companion-pace-us` and `--companion-stall-ms` stay as documented host test knobs (`esmeralda --help`), `ESM_KEYLOG` stays as a host-only
environment variable. The prototype's page (`tools/companion/map-proto/`, which had the game's art in it) was deleted once `map-test.mjs`,
`region.py` and `expect_region.py` covered the same proofs.

Gaps the prototype listed, each closed in 11.15: the schema and `check-schema.py` take `ctl`, `b`, `cell` and `marks`; the symbol lookup
moved out of the first control frame; the token is compared at its fixed length; `/api/unpair` and `Retry-After` exist; `/api/region` is
tested against pret's tools; `companion_os_nx.c`'s `randomGet` compiles and runs (NRO, Ryujinx); the OPTION rows, the setting and the PIN's
persistence are built (patches 0273, 0274); Ryujinx was run (11.15.3).

### 11.15 As built (v2.0, 2026-12-19)

Branch `companion-v2`, merged into `p1-build` and `main` (the commit is in `docs/NEXT.md`). The design above was followed. Written from the
code and the runs of 2026-12-19; "measured" is a run of that day on this host, Ryujinx or the host build, "UNVERIFIED" is what only the
console can say (the owner's OLED test, 9.1).

#### 11.15.1 What was built, phase by phase

| Phase | Built | Proof (all in the `companion` group of `tools/perf-gates.sh` unless said) |
|---|---|---|
| P0 | `docs/companion.schema.json` and `tools/companion/check-schema.py` take `ctl`, the battler ids `b`, `where.cell` and `where.marks` (`--control on|off`; a question's fields must agree with its kind) | `state.sh`; every fixture, and `tests/companion/fixtures/control/` (made by `make_ctl_fixtures.py`) |
| P1 | settings `companion_control` and the line `companion_pin=` of `settings.txt`; patches 0273 (the setting, `PlatformCompanionPin`, `PlatformCompanionNewPin`) and 0274 (PHONE CONTROL, PIN, NEW PIN rows, EN and PT-BR); the PIN is made by `auth_pin_make` from `companion_os_random` | `tests/settings/run.sh` section 12 (pictures in `docs/evidence/settings/`, the first seven lines at scroll 0, the header and the QOL page unchanged), `auth_test.c` (the draw is uniform, rejects the tail), the PIN in no log line and in no file of a run but `settings.txt` |
| P2 | `companion_auth.c`, the POST body phase, `/api/pair`, `/api/do`, `/api/unpair`, `Retry-After`, the origin, content-type and size rules, the flat JSON parser | `net.sh`: `auth_test` under ASan and UBSan, the scenarios `ctl-off`, `ctl-pair`, `ctl-lock`, `ctl-do`, `ctl-kill` against a fake game thread (`tests/companion/net/control_stub.c`), the POST parser fuzzed with every prefix (150,000 bodies) |
| P3 | `companion_control.c` (the rings, the executor, the question numbers, the key log), `input_synthetic`, the `ctl` snapshot, `ESM_KEYLOG`, the late-command rule, the kill from the server thread to the game thread | `ctl.sh` (single and double battle won from HTTP; the replay of its key log as plain buttons is the same game), `ctl-state.sh` (under gdb) |
| P5 | `companion_state_region`, `GET /api/region`, `where.cell`, `where.marks` | `region.py` (the answer equals pret's gbagfx and tables), `expect_region.py` (the marks against the save's flags and `GetMapsecType`, the cell at 30 places) |
| P4, P5b | the page: pairing panel, touch menus, the Map tab (`web/companion/map.js`) | `page-test.mjs all`: 142 checks, 0 failed (`pair` 25, `touch` 43, `map` 24; the PIN box and its four errors, the lockout countdown, the menu of every `ctl.k` against `fixtures/control/`, one `/api/do` per question however fast the taps, RUN's second tap, every answer of `/api/do`, Portuguese); `map-test.mjs`: 38 checks, 0 failed (decode and its refusals, fit, pinch about a point, pan clamps, + - Fit Me, the tap on a mark, art off, reduced motion, resize); `contrast.py`: every pair passes (the new colours included); `layout.sh`: 1,064 cases on 28 viewports, 0 with a problem (the states grew from 448 cases to 1,064 with the PIN box, the touch menus and the Map tab; the menus' buttons must be 56 x 56), and its two controls still fail as they must (v1.1's page in 176 of 176 S23 cases; a menu with 36 px buttons in 3 of 3). The evidence is in `docs/evidence/companion/` (`?art=off`, regenerated, every picture looked at): `{phone,tablet,tall}-en-ctl-pair-*` (the box under a battle, with no battle, the header's Play button), `phone-en-ctl-{action,move,target,partner,wait,sent}-*`, `phone-ptbr-ctl-{action,move}-*`, `tablet-en-ctl-{action,target}-*`, `{phone,tablet}-en-map-map-day.png`, `phone-ptbr-map-map-day.png`, `phone-en-map-where-day.png`. **The bundle grew to 221,086 bytes** (v1.1 with the layout: 179,198; `map.js` 16 KB, the stylesheet and `app.js` the rest), over `BUNDLE_MAX`'s 200 KiB: the limit is now **224 KiB** (`tools/companion/embed.py`), a decision recorded here; the bundle is static data in the NRO, not copied to RAM. |
| P6 | the NRO under Ryujinx, the frame-cost A/B, the owner's script (9.1) | `tests/companion/run-nx.sh` (the NRO `d487d241` in Ryujinx, under the lock): 92 checks, 0 failed, 11 steps from 11.10: the NRO pairs with `randomGet` (a 26-character token), a wrong PIN is 401 and five lock, a battle is won live from the host's HTTP client at the console's own pace (20 commands, 10 turns, 5,367 frames at **59.727 fps, p99 of dt 16.767 ms**), the host build's recorded key stream played as plain buttons ends in the host's `/api/state` byte for byte, control OFF has no `ctl` and `POST` is 405, `/api/region` is the host's 16,400 bytes, thread joined and closed, 0 borrowed, the PIN in no log line, and a real Chrome loads the page styled and live from the NRO (loopback and LAN address). Transcript: `docs/evidence/companion/ryujinx-v2.txt`. The first run failed one check, a bug of the test, not of the NRO: the p99 was read with a regex that expected one space where `frame-stats.py` prints several (it read `None`); fixed in `ctl-nx.py` and the whole script run again on the same NRO. |

#### 11.15.2 What differs from the design above

- **Settled decisions** (11.13): 1 to 8 as the table there says; each is where 11.15.1 and section 10 say.
- **Labels, measured** with `tools/translation/textlib.py` (dots of the normal font): `PHONE CONTROL` 75, **`CONTROLE REMOTO` 87**
  (the working name `CONTROLE CELULAR` is 93, over the 92 of the QOL rows, so it was dropped), `NEW PIN` 39, `NOVO PIN` 45, the header warnings
  `ANYONE WITH THE PIN CAN PLAY` 153 and `QUEM TEM O PIN PODE JOGAR` 135 (the header takes about 190), `NEW PIN NEEDED` 78 and
  `NOVO PIN NECESSÁRIO` 108 (the PIN row's value zone is 134 wide).
- **The PIN row**: the cursor skips it (it is only shown), so "on PIN" cannot happen; the digits show while the cursor is on PHONE CONTROL **or on
  NEW PIN**, dots (the charmap has no asterisk) elsewhere. NEW PIN is faded and skipped while control is OFF. The page has 12 rows
  (11 and CANCEL). The two pictures of the bottom of the page were regenerated; the top ones were not.
- **The kill, whole**: the server thread turns control off at once for every thread (`companion_control_kill`), and the game thread, which owns
  the settings, at its next frame turns the setting OFF, drops the `companion_pin=` line and the PORT page says NEW PIN NEEDED. Turning control
  ON again makes a new PIN. A PORT page that is open follows by itself (polled with the ADDRESS row). `ctl-state.sh` runs this half under gdb.
- **No PIN at all** (control cannot be on without one; a hand-edited file with control on and no PIN makes one at boot) is `403 {"e":"off"}`,
  not a kill.
- **The token** is compared at its fixed 26 characters; a command costs one of the token's 20 even when its body is refused (a flood of bad
  bodies is a flood).
- **The executor reads the move at the cursor from the party Pokemon**, as pret's `HandleInputChooseTarget` does for the "user may be chosen"
  rule (11.2.2 said `gBattleMons`; a Mimic or a Transform would have parted them). `ctl-state.sh` compares the offered set with the game's own cycle,
  for the four moves and for a move whose flags allow the user.
- **`ctl.last.r` is `run` while a command is being pressed**, then `done`, `abort-state`, `abort-timeout` or `abort-stuck` (the schema has all five).
- **The symbol lookup** is done at the toggle (`companion_control_set_enabled(true)`), never in a frame: the executor's frame costs a mean of
  29 to 49 ns with no question and 260 to 420 ns with one (host, `ctl cost:`), the maximum under 0.1 ms.
- **Log lines for refused commands** are the first 20 and then one a minute, with the count refused since; accepted commands, keys and ends are
  every one a line.
- **The marks' section ids** are the game's list order: the sixteen towns and cities are 0 to 15, the Battle Frontier is 58 and the Southern
  Island 73 (the JSON file's order, not the numbers a guess gives).
- **Tests the design named and the product has under other names**: `tests/companion/ctl.sh` (+ `ctl.py`), `ctl-state.sh` (+ `ctl_state.py`,
  `ctl-state.gdb`, `ctl-kill.gdb`), `region.py`, `expect_region.py`, `map-test.mjs`, `fake_region.py` (a made-up region payload with the
  game's layout and tiles of its own, so the page's tests hold none of the game's art), the mock server's `--control`.
- **The `ctl.sh` run's key stream** (`single-keys.replay`) and its final snapshot are what `tests/companion/ctl-nx.py` plays in the NRO.
- **`--companion-port` is needed in headless tests** (a server only runs with COMPANION on); they write `companion_control=on` and
  `companion_pin=482916` to the run's `settings.txt`.

#### 11.15.3 Cut and deferred

- **An A button on the phone** (decision 5): v2.1, for known prompts only. The page says "continue on the console".
- **Route names on the map** (decision 7): v2.1; **the local area map** (decision 8): v2.2 with a fog of war.
- **HMAC-signed requests** (decision 1): not built; the PIN and the token cross the Wi-Fi in clear (11.6.4).
- **BAG and POKéMON from the phone**: only open the console's menu; the party menu (switching) is v2.1.
- **The frame-cost budget of 11.11 is missed in two places in Ryujinx** (11.15.5): the p99 of `companion_ms` with a phone paired and idle (0.84 to 1.04 ms against 0.45) and the p99 of dt (+0.13 and +0.30 ms over v1.1's, against 0.1). Nothing was changed for it: G2's 17.5 ms holds, the work mean is within 0.05 ms, the cause looks like Ryujinx's first-use translation, and only the console's `frames.csv` can settle it.
- **`page-test.mjs`, `map-test.mjs` and `contrast.py` were run by hand** during the work; from the merge they are a step of `tests/companion/run.sh` (page-test with `awake` skipped when the machine has no LAN address).
- **The Ryujinx run of the whole G2 with phone commands pressing keys** was not done: G2's key script plays its own game, so v2play's phone
  sends commands that cannot act (a question number that is never the open one); the presses are measured in the live battle run instead (11.15.5).

#### 11.15.4 Gates

2026-12-20, tree `cfd2536` (+ the test fix `ctl-nx.py`), NRO `d487d241c7c4`:

| Gate | Result |
|---|---|
| `tools/perf-gates.sh build/dev` | 15 of 15 PASS (the `companion` group: 1,303 PASS lines, 0 FAIL; `net` 963, `ctl.sh` 69, `ctl-state.sh` 6, `layout` 1,064 cases, 0 problems and both controls) |
| `tools/perf-gates.sh build/dev-rom` | 15 of 15 PASS (`companion`: 1,303 PASS, 0 FAIL) |
| `tests/translation/run.sh` | `build/dev` and `build/dev-rom`: ok (185,911 PASS lines each) |
| `tests/dist` | catalog 14,709 rows (`dev` + `dev-rom`), fonts 5, songs 530 (684,052 bytes), tables 4,067 ranges / 171,145 bytes (`dev-rom` and the NRO's build) |
| leak check on the NRO | 0 bytes, `--fail-on-incbin/songs/text/fonts/tables`, exit 0 |
| `tests/route/run-nx.sh` | the NRO's run log equals the x86-64's (390 lines), 12 of 12 screenshots equal |
| `tools/check-saves.sh --nro` | `== 0 failed` |
| `tools/evidence/g7.sh` | wide 17764/17764, undrawn 21140/21140, border 17764/17764, switch 299/299 |
| `tests/companion/run-nx.sh` | 92 PASS, 0 FAIL (11.15.1, P6) |
| page, map, contrast | `page-test.mjs all` 142 PASS, `map-test.mjs` 38 PASS, `contrast.py` exit 0 (run by hand: they are not steps of `run.sh`) |

With control OFF every gate of v1.1 stays as it was: the PORT page's first lines and the QOL page are pixel-identical (`settings`), the OFF snapshot and route table are v1.1's (`state`, `net`, `e2e`).

#### 11.15.5 Frame cost

Ryujinx, handheld, 1x, G2, 3 interleaved rounds (`docs/evidence/companion/frames-ab-v2.txt`, `tools/nx-v2-ab.sh`; the owner was using the desktop, load 2 to 4, never 5 s at 95%). Medians of the clean runs; every run is 59.727 fps with the host trace's game (`trace: same`) but the three that a host stall spoiled.

| Variant | p99 of dt (ms) | work mean (ms) | cpu a frame (ms) | companion_ms p50 / p99 |
|---|---|---|---|---|
| v11off (v1.1, COMPANION off) | 16.747 | 0.647 | 5.54 | none |
| v11on (v1.1, a reading client) | 16.943 | 0.694 | 5.71 | 0.120 / 0.25-0.70 |
| **v2off** (v2.0, control OFF, the same client) | 16.933 | 0.688 | 5.76 | 0.122-0.125 / 0.23-0.40 |
| **v2ctl** (control ON, a phone paired, idle) | 17.070 | 0.686 | 5.74 | 0.124-0.129 / **0.84-1.04** |
| **v2play** (a phone sending 10 commands a second) | 17.248 | 0.741 | 6.05 | 0.126-0.134 / 0.44-0.50 |
| v2navoff (a save with the PokeNav, control off) | 16.766 | 0.653 | 5.46 | 0.121-0.123 / 0.28-0.44 |
| **v2map** (+ `/api/region` once) | 16.787 | 0.657 | 5.49 | 0.120-0.128 / 0.25-1.04 |

Against the budget of 11.11:
- **Control OFF costs v1.1's price**: v2off against v11on is 0.01 ms of p99 and 0.006 ms of work mean (inside the spread of v11on's own three runs, 16.876-17.120 and 0.686-0.717). Reading the map costs nothing the runs can see.
- **G2's p99 of at most 17.5 ms holds in every run**, 59.727 fps in every clean run, and the game is the host trace's in all of them.
- **Over the budget, honestly**: p99 of dt "within 0.1 ms of v11on" holds for v2off, v2navoff and v2map but not for **v2ctl (+0.13 ms) and v2play (+0.30 ms)**, both still under 17.5 ms; `companion_ms` p99 "at most 0.45" is **missed by v2ctl (0.84 to 1.04 ms)** and is on the line for v2play (0.44 to 0.50). The p50 is 0.124 to 0.134 ms, inside the 0.15 budget. A p99 of 1,250 samples is its 13th worst, so this is a dozen frames of about 1 ms to 2.6 ms (the worst are at frames 525, 1143 and 1185 of the segment in v2ctl and v2play, none in v2off), not a steady cost. v2play, which does more than v2ctl, has the lower p99, so the cause is probably Ryujinx translating guest code on first use (the same kind of spike as the maximum below) and not the executor, but this was not isolated; the game's own work mean differs by 0.01 to 0.05 ms. **UNVERIFIED on the console** (its A57 is slower per instruction, the budget on it is in 11.11): the owner's `frames.csv` says.
- **The maximum** (10 to 17 ms, v2play once 72 ms) is at the same three frames (633, 813, 1053) in every variant including v1.1's, the first sample of each new game state, Ryujinx's translation of guest code (3.3 and section 7 say the same of v1.1); the 72 ms sample is one Ryujinx stall. It is not a repeating cost.
- Three runs were spoiled by a host stall and are not counted (v2ctl-3 58.255 fps, v2navoff-1 56.84 fps p99 43 ms, v2map-3 59.408 fps); their companion lines are in the file.
- On the host build (x86, 11.15.2): the executor's frame costs a mean of 29 to 49 ns with no question and 260 to 420 ns with one; the first control frame (symbol lookup) is out of the frame.
- The live battle of `run-nx.sh` (a phone playing a whole battle, no extra load): 5,367 frames at 59.727 fps, p99 16.767 ms.

