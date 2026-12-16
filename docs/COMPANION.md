# Companion app on the LAN (design, phase 1)

Owner's request (2026-12-15, `docs/NEXT.md` "Later"): a web page, served by
the running game to a phone or tablet on the same Wi-Fi, in the style of the
3DS's second screen. This file is phase 1: the trace of what the feature
touches, a feasibility run of a socket listener, two designs and a
recommendation. Nothing of the feature itself is built; the listener in
`platform/companion_probe.c` is a probe (commit "PROBE") and the real server
replaces it.

Citations: `platform/...` and `docs/...` are this repo at `8629ce7`
(`p1-build`) unless a line says otherwise; `pret/...` is the patched pret copy
(`build/*/pret`, pin `c2dcc629` plus patches 0001-0261). "Measured" is a run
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
  components `graphics/` or `sound/`: name web files `*.html/js/css`.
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

One JSON object, compact (no whitespace), UTF-8, at most 8 KiB (typical 3-5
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
- When the text would pass 8 KiB, `bag` becomes `null` and `"truncated":true`
  is added (after `bag`); nothing else is ever dropped.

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
struct companion_doc { uint32_t seq, size; char json[COMPANION_JSON_MAX]; };   /* 8 KiB */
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
| Memory | mirror 3 KiB x2 + server JSON buffers | 3 x 8 KiB mailbox + per-client 8 KiB (max 4) |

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
`seq` (coalescing: a slow client skips versions, never queues them), plus a
`: ping` comment every 15 s so dead peers show as write errors. At most 4
clients; the fifth gets `503`. No dynamic allocation after start: 4 x 8 KiB
send buffers and one 2 KiB request buffer per connection in the header phase.

HTTP surface, a fixed table (no path ever reaches a file system):

| Route | Answer |
|---|---|
| `GET /`, `/app.js`, `/app.css` | embedded bundle, `Content-Security-Policy: default-src 'self'` |
| `GET /api/state` | latest JSON, `Cache-Control: no-store` |
| `GET /api/events` | SSE |
| `GET /api/icon/<species>` | 1056 bytes: 32 B palette + 1024 B tiles, from RAM, `no-store` |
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

Later (not v1): front sprites (LZ77 straight from RAM, decoded in JS; v1.1),
the effectiveness chart for the foe (v1.1, same gate as the QoL icon), a QR
code of the address drawn by the host overlay (v1.1), the full Pokedex (seen
species only), the Hoenn map with the player's dot (decode `gRegionMap` tiles
in JS; v2), walkthrough hints (`docs/walkthrough`), Match Call, and **input
from the phone** (virtual buttons through an authenticated `POST` into a ring
that `input.c` reads at the frame boundary; v2, needs the token of 5.6).

### 5.2 Never reveal what the game does not show

- Foe: no IVs, EVs, nature, shininess, held item, ability, moves, PP, exact HP
  or stats; only name, level, gender, status and the 48-pixel bar. The foe is
  shown only after the game has drawn it (gate on `gMain.inBattle` and a
  main function past the intro, e.g. the first action prompt; UNVERIFIED which
  symbol, to be fixed in phase 2 with a replay), because `gEnemyParty[0]` is
  filled earlier. The trainer's unsent Pokemon are not listed.
- Eggs: no species, no moves, no hatch counter beyond the summary's four words.
- Your own Pokemon: species, level, HP, moves, PP, item, ability and nature
  are on the summary screen. **IVs and EVs are sent only while the QoL toggle
  `qol_summary_ivs` is ON** (and then only for your own Pokemon), under the
  JSON key `stats`; with it OFF the key is absent, not zero. **Hidden Power's
  real type is shown only with the same toggle ON** (as
  `pokemon_summary_screen.c:3595-3613` does); otherwise the move shows
  `gBattleMoves[move].type`, Normal, as the vanilla move menu does.
- Move effectiveness (and the foe's types it needs) only while
  `qol_move_effectiveness` is ON; it ignores abilities, as the QoL icon does.
- Status: until the badge or animation lands, hold the old value while
  `statusAnimActive` (UNVERIFIED), so the phone does not spoil the message.
- Friendship, personality, TID/SID, the clock, the RTC offset, save contents
  and the SD folder are never in the JSON.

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

### 5.4 Settings and the address

- `PORT_SETTING_COMPANION` (values `off`, `on`), key `companion`, default
  OFF, placed after `PORT_SETTING_QOL_PARTY_RELEARN` and before
  `PORT_BIND_A`; `kSettings` entry with an `apply` callback that calls
  `companion_set_enabled`. At OFF there is no thread, no `socketInitialize`,
  no nifm session, and the sampling call returns at its first line.
- It lives on the **PORT page** (page 2), not on the QOL page: QOL rows change
  the game, this is a service of the port, next to SCREEN, FILTER and
  LANGUAGE. Two rows: `COMPANION  OFF/ON`, then a display-only row (like
  EVENT TICKETS, `option_menu.c:1126`) showing `192.168.1.5:8765`, `NO
  NETWORK` or `STARTING`, refreshed from `companion_address()`. PT-BR label:
  `SEGUNDA TELA`. A one-line warning on the row's help text: anyone on the
  same Wi-Fi can watch.
- v1 shows the address as text. A QR code is v1.1: drawn by our own code (a
  small encoder such as Nayuki's QR Code generator, MIT, with attribution
  per `CLAUDE.md` rule 4) into the host overlay that already draws the speed
  digits (`platform/speed_overlay.h`, `nx_host.c:233`), not through the GBA
  screen, so it can be big enough to scan (6 px modules on a 720p frame).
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
- when input from the phone arrives (v2) a per-session token becomes
  mandatory (random at enable time, carried by the QR code and the URL's
  fragment, sent as a header), and writes are `POST` with that header only.

### 5.7 Logging

All through `nx_host_log` (boot.log) on the Switch and stderr on the host,
prefix `companion:`; the evidence scripts redact addresses.

```
companion: enabled port=8765 via=settings|boot
companion: net up (socket init ok, nifm ok)         companion: address a.b.c.d/24 (nifm)  | address none
companion: listening 0.0.0.0:8765                   companion: applet focus=1 mode=0
companion: client a.b.c.d connect path=/api/events clients=1/4
companion: client closed reason=eof|error|ping served=N bytes=B
companion: reject a.b.c.d reason=subnet|host|full|method|bad-request|timeout
companion: error op=accept errno=N; listener rebuilt (n=3)
companion: publish seq=412 bytes=3811 build_us=180   (first 20, then one a minute)
companion: stats 60s: requests=.. events=.. clients=.. build_us_p99=.. battery=87% charging=0
companion: disabled | stopped (joined rc=0x0 closed rc=0x0)
```

### 5.8 Charmap to UTF-8

A generated table (from the patched `charmap.txt` by
`tools/companion/gen_charmap.py`, so the accents and the game's `ã Ã õ Õ`
cannot be mistyped) maps one byte to one UTF-8 sequence; the converter stops at
0xFF, drops `F7..FD` control codes with their arguments (lengths from
`GetExtCtrlCodeLength`, `string_util.c:664`), and turns a Japanese-language
nickname (JPN/ENG wrapper, `pokemon.c:3772`) into `?`. It is game-thread only
code with no globals, so the unit test runs on the host over every name table.

## 6. Tests and evidence

`tools/perf-gates.sh` gets a `companion` group: `tests/companion/run.sh
[BUILD] [OUT]` (needs `ESMERALDA_ROM`), the same shape as `tests/qol-w2/run.sh`.

1. **Schema, no sockets.** Replays reach a party screen, a wild and a trainer
   battle, the bag and a no-save title; a new replay command
   `companion-dump PATH` writes the current snapshot. `tools/companion/
   check-schema.py` validates every dump against `docs/companion.schema.json`
   (standard library only), cross-checks species, level, HP, moves and money
   against the replay's own `log` facts, and checks the rules of 5.2: with the
   QoL toggles OFF no `stats`, no foe `moves`/`item`/`ability`/`ivs`, an egg has
   no species; with ON the player's `stats` is present and the foe's is not.
   Dumps are fixtures under `docs/evidence/companion/`.
2. **Sockets.** The group starts the host build with `--headless` and a replay
   that ends in a new `hold MS` command (a wall-clock pause once, headless
   only), reads the bound port from `companion: listening` (the test uses port
   0) and checks with `curl`: `/api/state` equals the dump; `/api/events` sends
   the state within 1 s and a `: ping`; the fifth client gets 503; a client
   that sends nothing does not delay another; `POST`, `/../x`, an over-long
   request line and a bad `Host` get 405, 404, 414 and 403 and the server
   keeps answering; the log has no `error`.
3. **OFF is the original game.** Every existing gate (`ppu`, `menus`,
   `saves`, `settings`, `qol*`, `wide-battles2`...) passes unchanged with the
   toggle at its default; the `settings` group's expected file gains one line
   (`companion=off`); and a run with it OFF has no `companion:` line and no
   listening socket (`ss -ltnp` shows none).
4. **Ryujinx.** `tests/companion/run-nx.sh` (under `flock
   /tmp/esmeralda-ryujinx.lock`) plays the same replay in the NRO with the
   toggle on, curls the guest from Linux (this probe already did), compares the
   dump to the host's byte for byte, and runs `frames.csv` through
   `tools/frame-stats.py`: G2 unchanged with the toggle ON and a 10 req/s
   client, and `companion_ms` p99 under 0.5 ms (accepted only on an idle host,
   `docs/NX_GAME.md`).
5. **Leak check.** `tools/dist/leak-check.py` with all five `--fail-on` flags
   stays at 0 bytes (the probe NRO already does).
6. **Page.** Phone-width (390x844) and tablet (820x1180) screenshots of the
   page rendered by a headless browser against the dump fixtures, EN and
   PT-BR, party/battle/bag/trainer, in `docs/evidence/companion/` (taken by a
   Haiku subagent, per the owner's rule for screenshots).

Evidence: `docs/evidence/companion/` with `gate.txt`, `*.json` dumps,
`ryujinx-curl.txt` (redacted), `frames-*.txt`, `phone-*.png`, regenerated by
`tools/evidence/companion.sh [--nx NRO]`.

## 7. Performance and power

- Per frame (always): one branch and, when sampling is due, an atomic load. At
  OFF: nothing.
- Per sample (about 10 Hz, only while a client is watching): 0.1-0.3 ms on the
  game thread (inferred; measured in phase 2 by `companion_ms`).
- Server thread: wakes every 250 ms to check the quit flag and the address
  (about 4 bsd calls a second, tens of us each) and once per new `seq` per
  client (one `send` of 3-5 KiB, under 0.1 ms): under 0.5% of one core with 4
  clients. It runs on core 2 at priority 0x32, below the render, worker and
  log threads there.
- Memory: 3 x 8 KiB mailbox, up to 4 x 8 KiB client buffers, 64 KiB thread
  stack, and the libnx socket transfer memory (16 KiB TCP buffers, one session,
  `sb_efficiency` 1, against the defaults of 0x8000/0x10000 with 0x40000
  maxima, `sb_efficiency` 4 and 3 sessions that the probe logged). The
  process-memory delta Ryujinx reported was 0, so the real figure is
  UNVERIFIED; check `heap probe` and the `memory N MiB` boot line on the
  console (Ryujinx gives 3,285 MiB; an applet-mode hbmenu start has less, and
  how much was not checked).
- Battery: the radio is already on whenever the Switch is connected; what
  changes is that it cannot idle deeply while a client holds an SSE
  connection (a ping every 15 s). UNVERIFIED. The server logs `battery N%`
  (psm) every minute so one 30-minute handheld test, toggle OFF against ON with
  a phone connected, measures it.

## 8. Phase plan (after this document)

Each step ends in a check, in this order:

1. Settings key, OPTION rows, `companion:` log, server skeleton grown from the
   probe, `/api/health` only. Check: `settings` gate, OFF byte-identical.
2. State builder for Party, Trainer, Where, Bag; JSON writer; charmap table;
   schema; `companion-dump`. Check: group 1 of section 6.
3. Battle panel and the hidden-information tests. Check: rules of 5.2.
4. Bundle (page, CSS, EN and PT-BR labels), icons, SSE and fallback. Check:
   groups 2 and 6.
5. NRO: Ryujinx run and `frames.csv` gate, then the OLED test of section 9.
6. v1.1: QR overlay, front sprites, effectiveness. v2: map, Pokedex, input.

## 9. OLED test script for the owner (read-only for the SD)

Build with the feature (or this probe, with `--companion-probe 8765` in
`args.txt`), push as usual (needs the owner's OK each session), then:

1. Start the game, open `http://<console address>:8765/` on a phone on the
   same Wi-Fi (the address is in the OPTION row; with the probe, in
   `boot.log`'s `companion: address` line over FTP). Expect `ok frame=N`.
2. Press HOME, wait 30 s, return: reload the phone page. Note whether it
   answers.
3. Put the console to sleep for 2 minutes, wake it: reload.
4. Turn airplane mode on for 10 s and off again: reload (the address may change).
5. Read `boot.log` over FTP (read only). Every transition is a `companion:`
   line: `address`, `applet focus`, `error ... listener rebuilt`, `beat`.

## 10. Open decisions for the owner

1. **No PIN in v1** (read-only, LAN-filtered, OFF by default, warning on the
   row). A token becomes mandatory with input from the phone (v2). Agree?
2. **Where the toggle lives:** PORT page (recommended) or QOL.
3. **Port 8765**, falling back to 8766-8774.
4. **Party icons in v1** (served from RAM, `no-store`, no game art in the
   bundle). They are the cut line if schedule slips.
5. **IVs/EVs and Hidden Power's real type** on the page only with
   `qol_summary_ivs` ON, own Pokemon only; **foe types and effectiveness**
   only with `qol_move_effectiveness` ON. Foe HP only as the 48-pixel bar.
6. **QR code** in v1 or v1.1 (recommended v1.1).
7. **Eggs** show as "Egg" with no species.
8. **Battery telemetry** (`battery N%` every minute in the log): fine?
9. Is **input from the phone** wanted at all (v2), given the QoL rule that the
   game's gates stay the original at defaults?

