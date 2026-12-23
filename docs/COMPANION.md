# The companion app

A web page, served by the running game to a phone or tablet on the same
Wi-Fi, in the style of the 3DS's second screen: the party, the battle, the
place, the trainer card, the bag and the Hoenn map, live. With PHONE CONTROL
on, the phone also plays the battle menus. It is off by default, and with it
off no thread, no socket and no nifm session exists: every other gate plays the
same game.

Citations are to this repo; `pret/...` is the patched pret copy in the build
tree. "Measured" is a run, "inferred" is read from code, "UNVERIFIED" was not
checked on a console.

## 1. Using it

START, OPTION, R (PORT OPTION), scroll to COMPANION (SEGUNDA TELA), RIGHT sets
it ON. The ADDRESS line under it shows `192.168.x.y:8765` (or STARTING, or NO
NETWORK). While the cursor is on COMPANION the header warns that anyone on the
Wi-Fi can watch, and a QR code of the address shows at the right of the game's
picture. On a phone on the same Wi-Fi open `http://ADDRESS/`.

The page has six tabs: Party, Battle (it opens by itself in a battle), Where,
Trainer, Bag and Map (once the PokéNav is the player's). It follows the game's
language (English or Português) and has four themes. The panels wear the
game's own window frame (the player's FRAME TYPE), and the party, the battle,
the bag and the trainer card show the game's pictures, all read from the
game's RAM. An open party card has the contest condition graph (with the
PokéNav) and, with SUMMARY IV/EV on, the IVs/EVs hexagon. Battle plates show
stat-stage chips. Where has the trail of the last six places and the Area
strip (species of this place the Pokédex has seen).

PHONE CONTROL, PIN and NEW PIN are three more PORT rows; section 9 has them.

## 2. Architecture

Shape: **the game thread builds the wire text, the server thread only moves
bytes.** No pret code runs off the game thread.

| State | Owner | Others |
|---|---|---|
| Game state (pret globals) | game thread | nobody reads it |
| The snapshot text (JSON, UTF-8, names already in the chosen language) | game thread builds it | the server reads the published copy |
| Sockets, clients, per-client send state | server thread | nobody |
| Address and link state | server thread (nifm poll) | the game thread reads one atomic for the OPTION row |
| Settings | `settings.c` on the game thread | the server never reads them; the snapshot carries what it needs (`lang`) |
| Log | `nx_host_log` (any thread) | |

The game thread writes into a free slot of a wait-free triple buffer and
publishes with one release store; it never waits for the network. Phone
control adds two small wait-free rings (section 9).

| Part | Files |
|---|---|
| Lifecycle, sampling, host options (`--companion-port`, `--companion-log`, `--companion-hold`, `--companion-cap N`, `--companion-theme`, `--companion-pace-us`, `--companion-stall-ms`) | `platform/companion.c`, `companion.h`, `main.c` |
| The mailbox (the triple buffer, 12 KiB slots) | `platform/companion_mailbox.c` |
| Server thread: HTTP/1.1 and SSE, non-blocking, no pret | `platform/companion_net.c`, `companion_net.h`; the request parser is `companion_request.c` |
| OS layers: sockets, address, thread, applet, battery, random | `platform/companion_os_host.c`, `platform/switch/companion_os_nx.c` |
| Snapshot builder (game thread; the only file with pret headers), JSON writer, charmap | `platform/companion_state.c`, `companion_json.c`, `companion_text.c`, `tools/companion/gen_charmap.py` |
| Pictures: LZ77 decoder (a pure function) | `platform/companion_lz.c` |
| QR code | `platform/companion_qr.c`, `platform/qr_overlay.h`, `platform/qrcodegen.c` (Nayuki, MIT, unchanged), patch 0272 |
| Phone control | `companion_control.c` (executor), `companion_auth.c` (PIN, tokens, limits), the POST code of `companion_net.c`, `input_synthetic` in `platform/input.c` |
| The page (HTML, CSS, JS; no game art, no game text) | `web/companion/`, embedded in the NRO by `tools/companion/embed.py` (`BUNDLE_MAX` 224 KiB) |
| Settings and OPTION rows | patches 0270 and 0271 (companion), 0273 and 0274 (phone control), `platform/settings.c` |
| Contract | `docs/companion.schema.json`, `tools/companion/check-schema.py` |

The API of the platform layer (`companion.h`): `companion_init` (after
`load_rom_assets`; starts nothing when off), `companion_frame(frame)` (game
thread, in `host_frame`), `companion_shutdown` (before `frame_shutdown`: stops,
joins, `threadClose`s), `companion_set_enabled` (the settings apply callback;
stop is asynchronous), `companion_address` (for the OPTION row).

**Facts that shape it.**
- One game thread runs `AgbMain`; the frame boundary is `VBlankIntrWait` ->
  `frame_run` -> lines, V-Blank, the sound mix, then the host hook
  (`host_frame` in `platform/main.c`, which runs once per frame at every speed
  step). The sampler runs there, next to `trace_frame`; the callbacks and tasks
  of that loop have returned. Exceptions are set-up loops that call
  `VBlankIntrWait` inside a callback (bag, party menu, summary, region map, the
  map load loop, the Rayquaza scene): party, bag and save data are not being
  edited there, but map, location and objects may be, so the builder tolerates
  a stale or NULL field and never acts on one.
- The ROM image is freed right after the assets are copied, so a server
  thread starts after `load_rom_assets` and reads only the filled arrays.
- Threads on the Switch: game core 0 (priority 0x2C), audio core 1 (0x2A), two
  line workers (cores 1 and 2), render core 2, log writer core 2 (0x30); the
  server runs on core 2 at 0x32, below them. A thread must be joined and
  `threadClose`d before exit, or hbloader fails with 0xD401 on the next launch.
- The host (Linux) build is single-threaded for the game and has no
  `frames.csv` (that file is the Switch host's).
- Sampling: every sixth frame at 1× (about 10 Hz, scaled by the speed step to
  stay near 10 Hz of wall time), from `host_frame`. A snapshot is published only
  when the text after `seq` changed. With no request in the last 5 s the game
  thread skips the sample; the server holds an `/api/state` or a new stream
  until the game has sampled after the request (at most 400 ms), so a first
  paint is never stale. `trainer.play` has seconds, so a snapshot differs every
  second while a client watches.
- A wait-free mailbox plus one non-blocking poll set was chosen over decoding
  on the server thread (`GetMonData` decrypts in place and can mark a live Pokémon
  a Bad Egg on a racing read, `PortText`'s lazy init is unsynchronised, and any
  pret patch could silently break a server-side decoder).

## 3. What the snapshot builder reads

All of it is plain RAM and none of it may be read from another thread.

| State | Read it with | Hazard |
|---|---|---|
| Party | `gPlayerParty[6]`, `gPlayerPartyCount`; never `gSaveBlock1Ptr->playerParty` (a stale save copy) | |
| Pokémon fields | `GetMonData` (game thread only) | it decrypts in place and re-encrypts, and can mark a live mon Bad Egg on a racing read |
| Species | `MON_DATA_SPECIES_OR_EGG` | `MON_DATA_SPECIES` returns an Egg's true species |
| Nature, ability | `personality % 25` (`GetNature`); `gSpeciesInfo[species].abilities[abilityNum]` | do not call `GetMonAbility` (writes `gLastUsedAbility`) |
| Save blocks | `gSaveBlock1Ptr`, `gSaveBlock2Ptr` | NULL until `SetSaveBlocksPointers`; **the blocks move** (random offset, re-keyed at battle start and map load): re-read the pointers every sample |
| Money, coins, bag counts | `GetMoney`, `BagGetItemIdByPocketPosition`, `BagGetQuantityByPocketPosition`, `gBagPockets` | XOR-encrypted |
| Pokédex | the `seen[]`/`owned[]` bits indexed `nationalDex-1` | `GetSetPokedexFlag` mutates on mismatch: read the bits |
| Map and position | `location.mapGroup/mapNum`, the player's object event | during `DoMapLoadLoop` location, header and objects can disagree |
| Map name | `GetCurrentRegionMapSectionId` then `GetMapName` | secret bases and `MAPSEC_NONE` special cases |
| Scene | `gMain.inBattle`; no save yet = `gSaveBlock1Ptr == NULL` | at the copyright screen the save is already in RAM, so the builder also checks the play-time counter and the main callback (`no_game_yet` in `companion_state.c`) |
| Battle | `gBattleMons[4]`, `gBattleTypeFlags`, `gBattlerPartyIndexes`, `gBattlersCount`, `gBattleMainFunc` | never read `gActiveBattler` (scratch); `gEnemyParty[0]` is filled before the foe is on screen; the foe is listed only while its health box sprite is in use and visible |
| Clock | `gLocalTime` | the game shows no time of day: leave it out |

What the player sees in battle (the snapshot never shows more): the player's
healthbox shows level, HP numbers, bar, nickname and status; the foe's shows
level, bar, nickname, gender and status, **no HP numbers**, and the bar is 48
pixels. HP does not run ahead of the bar, but status does (`SetMoveEffect`
writes `status1` before the animation), so a status is held back while
`healthBoxesData[b].statusAnimActive` is set and from `statusanimation` to its
end. A foe move is revealed when `Cmd_attackstring` runs.

**Names.** `PortText(source)` maps an English string's address to its
Portuguese one through a hash built on first use (`platform/language.c`; it is
game-thread only). Catalogued: moves, types (`gTypeNames`), abilities,
natures, items, map names, Pokédex texts. Not catalogued: species names (386 of
387 stay English), nicknames (stored data) and status words. Static tables
(`gSpeciesInfo`, `gBattleMoves`, `gItems`, `gTypeEffectiveness`) are immutable
after boot and safe to read from any thread once `rom_assets_fill` has run.

**Charmap to UTF-8.** A table generated from the patched `charmap.txt` by
`tools/companion/gen_charmap.py` maps one byte to one UTF-8 sequence. The
converter stops at 0xFF, drops `F7..FD` control codes with their arguments
(lengths from `GetExtCtrlCodeLength`) and turns a Japanese nickname into `?`.
It is game-thread code with no globals; its unit test runs on the host over
every name table.

**Graphics.** The ROM is read once and copied by `rom_assets_fill` into arrays
of the same names (D1); after that they are never written, so a thread may read
them. The server sends the **raw bytes already in RAM** (icons: `gMonIcon_*`,
two 32x32 frames of 4bpp tiles, 1024 bytes, plus a 32-byte palette from
`gMonIconPalettes`; Unown letters through `GetIconSpecies`; an Egg is species
412) or the LZ77 stream decoded by `companion_lz.c`, and a JavaScript decoder
draws them on a canvas. No PNG is encoded.

**The leak check and the bundle.** `tools/dist/leak-check.py` compares text
encoded in the game's charmap, so UTF-8 in HTML or JS cannot match. The bundle
must hold no game-derived bytes: no icon sheets, no species or move name lists,
no sprite PNGs. Names, icons and palettes come from RAM at runtime. Web text
lives in `platform/` or `web/` and is never seen by `romtext`, `romassets` or
`pretcc`; do not add web strings as pret `_()` literals. `history-scan.py` flags
`*.bin`, `*.rtc`, `.lz`, `.4bpp` and path parts `graphics/` or `sound/`: name web
files `*.html/js/css`. The bundle's only third-party files are three OFL web
fonts with their licenses. The bundle is embedded in the NRO (a generated C file)
so the page and the API version always match and the leak check scans it.
Evidence logs of `companion:` lines hold the LAN address and the repo is public:
the scripts redact addresses (`s/[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+/a.b.c.d/`).

## 4. The snapshot (wire format)

One JSON object, compact, UTF-8, at most **12 KiB** (typical 3 to 7 KB; a full
bag with six full Pokémon and IVs is 10.4 KB), built on the game thread. `v` is
the major schema version (additive changes keep it; the page says "update the
page" on another major). `seq` counts published snapshots and is the SSE `id`.
A section the game cannot show yet is `null` (scene `title`: everything but `v`,
`seq`, `lang`, `scene`, `types` and, while phone control is ON, `ctl`). Numbers are integers. Strings are
the names the game itself shows, in the language of `lang`.

Abridged; whole ones that pass the schema are in `tests/companion/fixtures/`
(`control/c5-move-en.json` has `ctl`).

```json
{"v":1,"seq":412,"lang":"pt-BR","scene":"battle",
 "types":["NORMAL","LUTADOR", "..."],
 "trainer":{"name":"MAY","gender":"F","id":12345,"money":3200,"badges":[1,1,1,0,0,0,0,0],
            "play":[12,34,56],"dex":{"seen":87,"owned":42},"pic":72,"stars":1},
 "where":{"map":"ROTA 104","mapsec":24,"cell":[1,9],"marks":[{"s":0,"n":"LITTLEROOT TOWN","f":1}],"area":[{"s":263,"n":"ZIGZAGOON","c":1}]},
 "frame":10,
 "party":[{"slot":0,"icon":280,"egg":false,"species":280,"name":"RALTS","nick":"Kira","lv":12,
           "hp":34,"max":36,"status":"","gender":"F","item":"Oran Berry","iid":139,"types":[14],
           "ability":"Synchronize","nature":"Timid","stats":{"atk":14,"def":12,"spa":22,"spd":20,"spe":25},
           "moves":[{"n":"Growl","t":0,"pp":40,"max":40}],"cond":[10,3,5,2,4,3]},
          {"slot":1,"icon":412,"egg":true}],
 "battle":{"kind":"wild","double":false,
           "you":[{"b":0,"slot":0,"icon":280,"name":"RALTS","nick":"Kira","lv":12,"hp":34,"max":36,"status":"","gender":"F","moves":[]}],
           "foe":[{"b":1,"icon":263,"name":"ZIGZAGOON","lv":3,"bar":48,"status":"","gender":"M"}]},
 "bag":{"items":[{"n":"Potion","q":5,"id":13}],"balls":[],"tms":[{"n":"TM28","q":1,"id":316,"mv":"Dig"}],"berries":[],"key":[]},
 "ctl":{"q":14,"k":"move","b":0,"cur":2,"mv":4,"back":true,"last":{"n":58,"r":"done"}}}
```

- `scene`: `title` (no save blocks yet), `field` (the overworld and every menu
  over it) or `battle` (`gMain.inBattle`). `types` is the 18 type names indexed
  by type id; every other type field is an id into it.
- `trainer`: the card. `id` the 16 bits the card shows; `play` hours, minutes,
  seconds (`999,59,59` capped); `dex` as the card counts it, `null` until the
  player has the Pokédex; `pic` the card's picture (71 or 72); `stars` 0 to 4
  (Hall of Fame, every Hoenn species but Jirachi and Deoxys, the museum's
  paintings, every Frontier symbol).
- `where.map` the name the game's area popup shows, `mapsec` the section id. No
  tile coordinates (they change every step, which would push an event per step).
- `where.cell`, `where.marks`: the map (section 10). `where.area` (once the
  Pokédex is the player's): species of this place the Pokédex has SEEN, in the
  order of the encounter tables, `c` 1 when also caught, at most 24.
- `frame`: FRAME TYPE 0 to 19, `null` on the title screen.
- `party`: the live party, up to 6. An Egg has only `slot`, `icon` (412) and
  `egg`. A Pokémon has `species`, `name`, `nick` (equal to `name` when not
  renamed), `lv`, `hp`, `max`, `status` (`""`, `SLP`, `PSN`, `PAR`, `BRN`, `FRZ`;
  Toxic is `PSN`), `gender`, `item`/`iid`, `types`, `ability`, `nature`, `stats`
  (the five stats the summary shows) and `moves` (`{n, t, pp, max}`). `icon` is
  also the id of the front picture; `"pal":1` (only when set) says the game
  draws it with its other palette. With the PokéNav, `cond` is the five contest
  conditions in the graph's 32 steps (0-31) and the sparkles (0-9). Only with
  `qol_summary_ivs` ON, `ivs` and `evs` (`{hp, atk, def, spa, spd, spe}`); with
  it OFF the keys are absent.
- `battle` (only in a battle): `kind` `wild`, `trainer`, `safari` or `other`;
  `double`; `you` are the player's battlers (`b` the battler id, only while
  control is ON), `foe` each opposing battler the game has drawn (`bar` 0 to
  48, never HP numbers; `[]` until its health box is on screen). `st` on a
  battler, only while any is not 0: `[atk, def, spa, spd, spe, acc, eva]`, each
  -6 to +6, **as of the game's last question to the player** (the game writes a
  stage before the animation that announces it; both sides are listed). Only
  with `qol_move_effectiveness` ON each foe has `types` and each of your moves
  `eff`, one number per foe (0 neutral, 1 super effective, 2 not very, 3 no
  effect, 4 status; ignores abilities, as the in-game icon does).
- `bag`: the five pockets in the game's order, `{n, q, id}` (key items have no
  `q`; a TM has `mv`).
- `ctl`: only while phone control is ON (section 9).
- When the text would pass 12 KiB, `bag` becomes `null` and `"truncated":true`
  is added; nothing else is dropped (`--companion-cap N` reaches this path).

The schema is `docs/companion.schema.json` (a subset of draft-07);
`tools/companion/check-schema.py` checks every snapshot, rejects a `shiny` key
(the key is `pal`), and `MAX_BYTES` there is the 12 KiB limit.

## 5. Transport and routes

SSE with a polling fallback. The server sends the latest snapshot on connect,
then one `data:` event per new `seq` (a slow client skips versions, never
queues them), a `: ping` comment every 15 s (so dead peers show as write
errors) and a named `hb` event. `/api/state` is the first paint and the fallback
(the page polls every second if `EventSource` is missing or fails three times).
At most 4 clients; the fifth gets 503. Request line up to 1 KiB, headers up to
2 KiB, 2 s to finish them; all sockets are non-blocking, so one slow or silent
client cannot hold the rest. No dynamic allocation after start.

| Route | Answer |
|---|---|
| `GET /`, `/app.js`, `/app.css`, `/map.js`, `/fonts/*.woff2`, `/licenses.txt`, `/keepawake.*` | the embedded bundle, `Content-Security-Policy: default-src 'self'; img-src 'self' data: blob:; frame-ancestors 'none'` (`blob:` for the frame the page builds, `data:` for its inline favicon) |
| `GET /api/state` | latest JSON, `no-store` |
| `GET /api/events` | SSE |
| `GET /api/icon/<species>` | 1056 bytes: 32 B palette + 1024 B tiles, from RAM, `no-store` |
| `GET /api/frame/<0-19>` | 320 B: palette + the 9 tiles of a window frame |
| `GET /api/front/<id>[s]` | 2080 B: palette + 64x64 pixels; `s`: its other palette |
| `GET /api/item/<id>` | 320 B: palette + 24x24 pixels |
| `GET /api/trainer/<id>` | 2080 B: palette + 64x64 pixels |
| `GET /api/region` | 16,400 bytes, the Hoenn map (section 10); 404 when the ROM tables are not filled |
| `GET /api/health` | `{"v":1,"up":S}` |
| `POST /api/pair`, `/api/do`, `/api/unpair` | phone control (section 9); with control OFF every POST is 405 `Allow: GET` |
| other paths | 404; other methods 405 |

Routes are a fixed table of embedded buffers and RAM-backed pictures: the code
never opens a file for a request, so the save and the SD cannot be exposed by a
path bug. A 404 for a route the server has but an id it has no picture for is
logged with its route and id; a refused path is named in the log (`reason=path
path=...`).

**Security of the read-only pages** (no PIN): the toggle is OFF by default and
its row warns about shared Wi-Fi; a peer must be on the console's subnet (nifm
gives address and mask) or loopback, else 403 (`peer_trusted`); the `Host`
header must be the console's address, `localhost` or `127.0.0.1` (stops DNS
rebinding; `host_allowed`); there are no CORS headers. The value at risk is a
party list and a map name.

## 6. Never reveal what the game does not show

- Foe: no IVs, EVs, nature, held item, ability, moves, PP, exact HP or stats;
  only name, level, gender, status, the 48-pixel bar and, with EFFECTIVENESS,
  its types. The trainer's unsent Pokémon are not listed.
- Eggs: no species, no moves.
- Your own Pokémon: what the summary screen shows. **IVs, EVs and Hidden
  Power's real type only while `qol_summary_ivs` is ON**; otherwise Hidden
  Power shows `gBattleMoves[move].type` (Normal), as the vanilla move menu does.
- Move effectiveness (and the foe types it needs) only while
  `qol_move_effectiveness` is ON.
- Contest conditions only once the PokéNav is the player's, never for an Egg,
  quantized to what the graph can draw. The Area strip is the Pokédex's AREA
  screen read backwards: only SEEN species, only once the Pokédex is theirs,
  Wynaut hidden as the game hides it, the nine Altering Cave tables reduced to
  the current one; an unseen species is not named, counted or hinted.
- Stat stages are the running total of messages the player has read.
- Friendship, personality, TID/SID, the clock, the RTC offset, save contents
  and the SD folder are never in the JSON.

## 7. The game's pictures

Every picture is read from the game's RAM at runtime, sent `no-store`, and none
is in the bundle or the repo: the window frame (9 tiles; the page builds a 24x24
image, a blob URL, and the panels' `border-image` shows it at one CSS pixel per
game pixel), front pictures (64x64, LZ77 in the game's tables, decoded by
`companion_lz.c` on the server thread, so the page's decoder is the same for
every picture; seven species keep a two-frame still picture and
`companion_lz77_prefix` decodes the first frame), item icons (24x24), the
trainer's picture, party icons (two frames, animated with a CSS step animation).
`?art=off` on the page asks for none of them and draws its own bevel and
placeholders: **the committed screenshots are taken that way**, so the repo
holds no screenshot of the game's art. `COMPANION_PRIVATE_OUT=DIR` in
`tools/evidence/companion.sh` takes the same screenshots with the art into a
folder outside the repo.

Tested byte for byte against what pret's own `gbagfx` makes of the same PNG
(`tests/companion/art.py`: 25 pictures and the refusals; every one of the game's
437 front pictures in both palettes, 376 item icons, 93 trainer pictures and 20
frames decodes).

## 8. Settings, address and QR code

- `PORT_SETTING_COMPANION` (key `companion`, default OFF) sits after
  `PORT_SETTING_QOL_PARTY_RELEARN` and before `PORT_BIND_A`; its apply callback
  calls `companion_set_enabled`. At OFF there is no thread, no
  `socketInitialize`, no nifm session, and the sampling call returns at its first
  line. It lives on the PORT page (a service of the port, not a game change).
- Rows: `COMPANION OFF/ON` and a display-only ADDRESS row (the cursor skips it;
  `192.168.1.5:8765`, `STARTING`/`INICIANDO` or `NO NETWORK`/`SEM REDE`, redrawn
  four times a second when its text changes). Header warning on COMPANION:
  "ANYONE ON THE WI-FI CAN WATCH". The page scrolls (seven rows shown) and the
  list moves so the address stays under the toggle. Patches 0270 and 0271;
  at scroll 0 only the seventh line differs from the page before them.
- Port 8765, then 8766 to 8774 if taken (`BASE_PORT`, `PORT_TRIES` in
  `platform/companion.c`).
- **QR code:** while the PORT page's cursor is on COMPANION and the server
  listens, the host overlay that draws the speed digits (`platform/qr_overlay.h`,
  `draw_frame` in `nx_host.c`, `video_sdl.c`) draws
  `http://A.B.C.D:PORT/?theme=auto` at the right edge of the game's picture on a
  white quiet zone (6 px modules on a 720p frame, 8 px on 1080p, 1 px on the
  host's 284x160 target), never through the GBA screen. The page asks once a
  frame (`PlatformCompanionQrWanted`, patch 0272) and the code goes 250 ms after
  the last ask. The console has no theme setting, so the theme is `auto` unless
  `args.txt` or the host's command line says `--companion-theme day|night|sun`.
  The QR never carries the PIN.
- Language: `lang` is `PORT_SETTING_LANGUAGE` at sampling time; the page's own
  labels are two small tables in the bundle picked by `lang`.

## 9. Phone control

PHONE CONTROL (`companion_control`, OFF by default) lets the phone play the
battle menus. Its owner decision: **a PIN is mandatory the moment control
exists**; the read-only pages stay open to the subnet.

What is on the phone and what stays on the console:

| Part | Where | Why |
|---|---|---|
| Action menu: FIGHT, RUN (RUN asks a second tap within 3 s on the page) | phone | one cursor, one A |
| Move menu: four moves with type, PP, the effectiveness icon (QoL on) | phone | the same data the console's menu shows |
| Target choice in doubles, and B at the target choice, the move menu and the partner's action menu | phone | `HandleInputChooseTarget` has one cursor that RIGHT and LEFT cycle |
| BAG and POKéMON | the phone only opens the console's menu | they leave the battle controller for `CB2_BagMenu` and `CB2_PartyMenu`: their own tasks, lists and prompts |
| Text that waits for A | console (the page says "continue on the console") | a generic A would press whatever the game shows |
| Safari, Wally's tutorial, link and recorded battles | none | other controllers, or a link where an extra key can desync |
| Field control, any button but A, B and the D-pad | never | `input_synthetic` masks the rest (START, SELECT, L, R and the port's shortcuts) |

### The input path

**The phone's command becomes synthetic A, B and D-pad presses through the
input layer.** `host_frame` writes the next frame's KEYINPUT with
`input_write_keyinput(keys)`; `input_synthetic(actions)` ORs GBA actions into
that write, after the button remap and before KEYINPUT, and masks everything but
A, B and the D-pad. They are actions, so a player who swapped A and B must not
find FIGHT turned into RUN. The game cannot tell them from a thumb's. No pret
patch is needed: the three controller states are told apart by the address of
pret's own static `HandleInputChooseAction`, `HandleInputChooseMove` and
`HandleInputChooseTarget`, found by symbol name as `platform/replay_game.c` does
(looked up at the toggle, never in a frame: the first lookup costs 0.56 ms).
Calling the controller directly was rejected: `PlayerBufferExecCompleted` is
static, it would need a patch or a copy of the rules, and every pret bump or QoL
patch to those functions would have to be mirrored.

**The executor** (`companion_control_frame(frame)`, first in `companion_frame`,
every frame at every speed; one relaxed atomic load while OFF):
1. *Release.* If the last frame set keys, set none: a tap is one frame down, one
   up (`JOY_NEW` needs the edge).
2. *Observe.* The **question** is the first player-side battler `b` (0, then 2)
   below `gBattlersCount` whose `gBattlerControllerFuncs[b]` is exactly one of the
   three functions, while `gMain.inBattle`, the battle is not link, Safari,
   Wally's or recorded, and `gBattleMainFunc` is `HandleTurnActionSelectionState`
   (the engine is waiting; this guards against stale controller pointers). `q`, a
   16-bit counter, goes up at each entry into a question and never resets. The
   cursor is `gActionSelectionCursor[b]`, `gMoveSelectionCursor[b]` or
   `gMultiUsePlayerCursor`.
3. *Drain* the command ring and judge each command.
4. *Press*, if a command runs: re-check that the question is the one it was
   accepted at (else it ends `abort-state`) and that fewer than 120 frames have
   passed (else `abort-timeout`; `abort-stuck` for a cursor that does not move),
   then `toward(cursor, target)` on the 2x2 grid (0 1 / 2 3), A on it. Action
   targets: FIGHT 0, BAG 1, POKéMON 2, RUN 3; MOVE targets are the slot; TARGET
   presses RIGHT until `gMultiUsePlayerCursor` equals the battler asked (at most
   5), then A; BACK is B. The deciding A or B makes the command "final": the next
   frame without the question ends it `done`.

The reachable targets (`ctl.tg`) are the game's own rule: every battler below
`gBattlersCount` not in `gAbsentBattlerFlags` that is an opponent, or a partner,
or the user only when the move's flags include `MOVE_TARGET_USER_OR_SELECTED`.
The move at the cursor is read from the party Pokémon, as `HandleInputChooseTarget`
does (a Mimic or Transform would part it from `gBattleMons`).

Facts the tests proved: the GBA's RNG advances every frame, so a phone session
is not reproducible from its commands, only from its key log; **the game cannot
tell the phone's taps from buttons** (the key log of a run played back as plain
button presses gives the same keys, snapshots, trace and outcome frame for
frame, single and double); a battle needs A on the console between menus; in a
double battle the question moves between battler 0 and 2; B at the first action
menu is not a choice (with B TO RUN it only moves the cursor to RUN), so
`ctl.back` says where B is one and the executor refuses `back` elsewhere.

### Threads and rings

```
 server thread (companion_net.c)                      game thread (host_frame hook)
 POST /api/do ─► auth_token, rate limit, parse
              ─► companion_ctl_submit ─────ring A────► companion_control_frame: drain, judge, press
 holds the connection (≤ 500 ms)  ◄──────ring B────── result code of that ticket
 reply {"r":...}                                        snapshot ctl, where.cell, where.marks ─► mailbox
```

Ring A (commands: `{ticket, n, q, slot, born_ms, act, arg}`) and ring B
(`{ticket, code}`) are wait-free SPSC rings of 8 slots; a full ring A answers 503
`busy`, a result that does not fit ring B is dropped and the phone learns by
timeout. Tokens, PIN, lockouts and rate limits belong to the server thread
(`companion_auth.c`, pure, given `now`). The sequence memory (`last_n[slot]`),
`q` and the running command belong to the game thread, so "is this a duplicate"
and "is this the question" are decided in one place, in the order commands were
sent. `enabled` is one `atomic_bool` set by the settings apply callback. The
server never waits for the game (a held request is polled every 3 ms; at 500 ms
it answers `timeout`); the game never waits for the network. A pairing sends
`forget(slot)` through ring A so the game thread restarts that slot's sequence
memory. When control goes off the executor releases any held key the next frame.

### The routes of phone control

Present only while control is ON.

| Route | Auth | Body (JSON, `application/json`, at most 160 bytes) | Answers |
|---|---|---|---|
| `POST /api/pair` | none (the PIN is the credential) | `{"pin":"482916"}` | 200 `{"v":2,"tok":"<26 chars A-Z2-7>","ttl":43200}`; 401 `{"v":2,"e":"pin","left":N}` (every error body has `"v":2`); 429 `{"e":"locked","wait":S}` + `Retry-After`; 403 `{"e":"off"}` (killed, or no PIN); 503 `{"e":"random"}`; 400 `{"e":"json"}` |
| `POST /api/do` | header `X-Companion-Token: <tok>` | `{"n":7,"q":412,"a":"move","m":2}` | 200 `{"v":2,"n":7,"r":R}`; 401 `{"e":"token"}`; 429 `{"e":"rate"}`; 503 `{"e":"busy"}`; 400 `{"e":"json"}` |
| `POST /api/unpair` | token | `{}` | 200 `{"v":2}`; the token's slot is revoked |

Other refusals: 403 `origin` (an `Origin` header that is not `http://` + `Host`),
411 (no `Content-Length`), 413, 415 (not JSON), 408 (body not done in 2 s). The
JSON parser is flat and strict: an object of at most 6 keys of 1 to 3 lower-case
letters, values whole numbers of at most 9 digits or strings of letters and
digits (at most 18), no escapes, nesting, duplicate or unknown key; anything
else is 400, so the protocol cannot grow silently.

`/api/do` fields: `n` the token's sequence number (from 1, strictly increasing
per token), `q` the question number the page saw (0 to 65535), `a` one of `fight`, `bag`,
`mon`, `run` (kind `action`), `move` (with `m` 0 to 3), `target` (with `t` 0 to
3, a battler in `ctl.tg`), `back` (where `ctl.back` is true).

| `r` | Meaning | The phone should |
|---|---|---|
| `ok` | accepted; the presses follow; `ctl.last` = `{n, r}` of the end (`run` while pressing, then `done`, `abort-state`, `abort-timeout`, `abort-stuck`) | wait for the snapshot; disable the buttons until `ctl.q` changes or `ctl.last.n` is its `n` |
| `dup` | this `n` was seen: nothing done again | treat as `ok` |
| `stale` | no question, another question, or older than 1.5 s | refresh; ask again with a new `n` if the question is still open |
| `busy` | an earlier command is still being pressed | wait for `ctl.last` |
| `bad` | the action does not belong to the question, or its argument is not a choice | a bug of the page: log it |
| `timeout` | the game did not answer in 500 ms (paused, HOME) | resend the same `n` once the snapshot is live |

**Idempotency:** the game thread keeps, per token slot, the highest `n` it has
judged. A command at or below it is `dup`. Every command that reaches the game
thread with a higher `n` uses it up whatever the verdict (`ok`, `stale`, `bad`,
`busy`), except a command dropped as late, which uses nothing up. So "ask again"
always means a new `n`.

**`ctl`** in the snapshot (absent while control is OFF): `q` the question number;
`k` `"action"`, `"move"`, `"target"` or null (outside a question, in every
scene); with a question `b` the battler asking, `cur` the menu's own cursor, `mv`
how many moves the move menu offers, `tg` the battler ids the target cursor
reaches, `back` whether B is a choice; `last` the end of the last command.

### The judgement of a command (game thread, in this order)

1. slot out of range -> `bad`; **born more than 1,500 ms ago -> `stale` and
   nothing remembered** (the server stamps `born_ms` when it reads the request,
   so a pause of the whole console ages what was queued before it);
2. `n` at or below the slot's last -> `dup`; else remember `n`;
3. a command is running -> `busy`;
4. no question waits, or `q` is not the current one -> `stale`;
5. the action does not belong to the kind, or its argument is not a choice there
   (a move slot at or above `gNumberOfMovesToChoose`; a target outside the
   reachable set; `back` where B is not a choice) -> `bad`;
6. else accepted; the executor runs it.

The keys are down only while pret's controller stands at one of the three menus
(`PlayerHandleChoose*` enters them after the window is drawn), so a command
never lands in an animation or in text: between turns `k` is null and every
command is `stale`. A flood is cut: burst 20, then 10 a second (429). A move with
no PP or a disabled one is not greyed: the engine answers a refused choice with
its own message and a new move question (`q` moves on, `last.r` is `done`).

### The PIN

- **Setting:** `PORT_SETTING_COMPANION_CONTROL` (key `companion_control`, OFF),
  after `PORT_SETTING_COMPANION` and before `PORT_BIND_A`; with COMPANION off,
  control is off whatever this says. Patches 0273 (the setting,
  `PlatformCompanionPin`, `PlatformCompanionNewPin`) and 0274 (the rows).
- **The PIN is made by the console, never typed on it:** six digits from
  `companion_os_random` (`getrandom` on the host, libnx's `randomGet` on the
  console), a 32-bit value drawn again at 4,294,000,000 or more so the remainder
  is uniform, printed as `value % 1,000,000` with leading zeros. It is made when
  control is turned ON with none stored, or by NEW PIN.
- **Rows** after ADDRESS: `PHONE CONTROL` (`CONTROLE REMOTO`, 87 dots; the
  working name `CONTROLE CELULAR` is 93, over the 92 of the QOL rows), `PIN`
  (display only, skipped by the cursor; the digits show only while the cursor is
  on PHONE CONTROL or NEW PIN and control is ON, dots otherwise, nothing while
  OFF) and `NEW PIN` (`NOVO PIN`; A makes one, revokes every token and clears
  every lockout and counter; faded while control is OFF). The header on PHONE
  CONTROL warns `ANYONE WITH THE PIN CAN PLAY`. `NEW PIN NEEDED` shows after a
  kill. Labels are measured with `tools/translation/textlib.py`.
- **Stored in `settings.txt`, never the save**, as `companion_pin=482916`, written
  by the same replace as every setting, parsed only when exactly 6 digits,
  **in plain text**, like a router's Wi-Fi password: it must be shown again, and a
  hash of 10^6 values protects nothing from whoever holds the SD card (who holds
  the save too). The README says not to share the file. The `settings: PATH:
  key=value` start line prints `companion_pin=******`; a test greps `boot.log`
  and stderr for the digits.
- **Token:** 16 random bytes as 26 base32 characters, in a header (never a URL or
  a cookie), kept by the page in `localStorage` (`companion.tok`; try/catch, then
  sessionStorage, then memory). Four live tokens at most (a fifth pairing takes
  the one used longest ago); 2 h idle, 12 h in all (`ttl` 43200); RAM only: a
  restart, control OFF, COMPANION OFF or NEW PIN revokes all. Compared at its
  fixed length against every slot. A `401` makes the page forget it and show the
  PIN box again; "Forget this phone" calls `/api/unpair`.
- **The page's PIN box** (`inputmode="numeric"`, `autocomplete="one-time-code"`):
  401 "wrong PIN, N tries left"; 429 "locked, try in S s"; 403 "control was turned
  off after too many wrong PINs: turn it on again on the console".

Limits (all in `companion_auth.h`; `auth_test.c` checks each against a fake clock):

| Limit | Value | Effect |
|---|---|---|
| wrong PINs from one address | 5 in a row | locked 30 s; each further lockout doubles, up to 15 min; a right PIN resets the count, not the doubling |
| wrong PINs from anybody | 10 in 10 min | pairing refused for everyone for 15 min (NEW PIN clears it) |
| wrong PINs since the PIN was made | 30 | **control turns itself off** (`companion_control_kill`, from the server thread at once; the game thread turns the setting OFF at its next frame and drops the `companion_pin=` line), tokens revoked, the PIN void |
| commands per token | burst 20, then 10 a second; a refused body still costs one | 429 `rate` |
| body | 160 bytes; 6 keys | 413 / 400 |
| held command | 500 ms | `timeout` |
| late command | 1,500 ms | `stale` |
| tokens | 4 live; 2 h idle; 12 h | the oldest is replaced |

Why 6 digits: the best case for an attacker is 30 guesses before the PIN is
void (0.003%), and the other limits keep them from getting those quickly or
quietly. A control turned on with no PIN (a hand-edited file) makes one at boot.

### Threat model

Protected: **acting in the game**. Not protected, as in the read-only app: what
the page shows, to anyone on the console's subnet.

| Actor | Can | Cannot | By |
|---|---|---|---|
| someone else on the Wi-Fi who opens the page | read what it shows; try the PIN | act | the PIN, its limits, the toggle OFF by default |
| a web page in the owner's phone browser (CSRF) | send a cross-site POST | pair or act | `Origin` must equal `http://Host` or be absent; `application/json` and a custom header force a CORS preflight the server never answers; the token is in the console origin's `localStorage` |
| DNS rebinding | | | the `Host` check |
| a replay of a captured command | | act twice or late | `n`, `q` and the 1.5 s age |
| a flood or a slow client | fill sockets, rings, the log | stall the game thread | 4 clients, rings of 8, rate-limited `drop` lines, bounded held commands |
| **someone who can read the Wi-Fi's traffic** | read the PIN and the token | | **not protected**: plain HTTP on a LAN (`crypto.subtle` is unavailable there). The blast radius is "plays your battle menus". Signing each request with an HMAC of a key derived from the PIN would fix it (about a day); do it if the owner plays on a shared Wi-Fi |
| someone with the SD card | everything | | out of scope: they have the save |

### Phone control OFF

OFF is the read-only app, byte for byte: no new route (every POST is 405), no
`ctl` and no `b` in the snapshot, `input_synthetic` is never called with a
non-zero value, `companion_control_frame` returns at its first line, and the
PORT page's first seven lines at scroll 0, the header and the QOL page are
pixel-identical (the `settings` gate compares them). The `where.cell` and
`where.marks` of the map exist with COMPANION on and the PokéNav.

## 10. The Hoenn map

**What the PokéNav's map is** (`src/region_map.c`): the picture is
`sRegionMapBg_GfxLZ` (233 tiles of 8 bits, LZ77), `sRegionMapBg_TilemapLZ` (a 64
x 64 affine map of which the top left 32 x 20 holds the picture) and
`sRegionMapBg_Pal` (32 colours at colour 112). `sRegionMap_MapSectionLayout[15][28]`
is the grid of section ids under the cursor (offset `MAPCURSOR_X_MIN` 1,
`MAPCURSOR_Y_MIN` 2); `gRegionMapEntries[id]` has each section's `x, y, width,
height` in grid cells and its name; `GetMapsecType(id)` is the Fly map's rule
(CITY_CANFLY with the town's `FLAG_VISITED_*`, ROUTE, NONE for an unseen Battle
Frontier or Southern Island); `InitMapBasedOnPlayerLocation` places the player's
icon from the player's tile. The picture already has the towns' squares drawn
in it. The page shows what the game shows and no more.

**The data path: from the owner's ROM, at runtime, nothing in the repo.** The
arrays are the INCBIN arrays that D1 fills at start-up. `GET /api/region`
(`companion_state_region`) decodes the two LZ77 streams on the first request into
a static buffer and keeps it; the arrays are `static` and found by symbol name
(`replay_symbol_find("region_map.c:sRegionMapBg_GfxLZ")`), no pret patch. The
answer, little endian, 16,400 bytes:

```
0   "HRM1"    4 tiles_w=32 tiles_h=20 ox=1 oy=2     8 cols=28 rows=15 first_color=112 colors=32
12  u16 ntiles=233, u16 nsec=87
16  palette: 32 x u16 BGR555;  tiles: 233 x 64 bytes (a palette index, 112 + colour);
    map: 32 x 20 tile numbers;  grid: 28 x 15 section ids;  sections: nsec x (x, y, w, h) in grid cells (add ox, oy)
```

**The snapshot's part**, built on the game thread by `put_region`:
`where.cell` `[x, y]`, the tile of the picture where the PokéNav puts the
player's icon, comes from the game's own function: `region_cell` calls
`ShowRegionMapForPokedexAreaScreen` on a scratch struct and puts the static
`sRegionMap` pointer back (an open Fly map or Pokédex region screen keeps its
own). Absent before the PokéNav and while data is half-loaded. `where.marks` are
the sixteen towns and cities and the two landmarks the game marks: `s` the
section id (the game's list order: towns 0 to 15, Battle Frontier 58, Southern
Island 73), `n` the name in `lang`, `f` 1 when the Fly map lets the player land
there. A section the game does not mark is not listed (the Battle Frontier and
the Southern Island appear only with their landmark flags). Sixteen marks add
626 bytes.

**The page:** a Map tab (the sixth), shown when the snapshot has `where.cell`;
Where keeps the place name and the Area strip and gets a "Map" link. One canvas,
`touch-action: none`, drawn at a whole number of device pixels to a game pixel
with `image-rendering: pixelated` (fit `floor(min(viewport / 256, viewport /
160))`, at least 1, at most 12). Pan with one finger or the mouse, pinch with two,
wheel and double-click on a desktop, buttons **+**, **-**, **Fit**, **Me** (zoom 4
on the player); the picture cannot leave the view. The player is a dot with a
ring and a pulse (`prefers-reduced-motion` stops it); marks are a ring around
each marked section (red when `f`, grey when not, with text, not colour alone);
a tap on a mark opens a chip with its name and "can fly here" / "not visited"; no
always-on labels (they overlap at high zoom). `web/companion/map.js` is about 16
KB. `?art=off` draws a plain grid and the marks with no picture.

**The local area map (ORAS's AreaNav): assessed, not built (v2.2).** Feasible:
the current map's layout is `gMapHeader.mapLayout` (`width`, `height`, `map` the
grid of u16 metatile ids, `primaryTileset`, `secondaryTileset`); each tileset has
its LZ77 tiles, metatile table and palettes, all readable by the server. The page
would compose the metatiles into an atlas and blit the grid. From pret's data:
441 layouts, a grid of 432 bytes at the median and 12.8 KB at most, about 20 to
40 KB for a new secondary tileset when the map changes, nothing when only the
player moves; no game-thread work for the picture. The player's position (x, y,
facing) changes every step, which is why coordinates are not in the snapshot: it
would need its own small channel (a seqlock slot `{mapGroup, mapNum, x, y, dir}`
written at the hook only while a client has the local map open, sent as a named
SSE event `pos`). **It reveals what the game hides** (the whole map: caves' other
rooms, the far side of a cliff, puzzle floors), so it needs a **fog of war**: the
game thread marks, at each sample, the tiles inside the camera rectangle plus a
margin in a per-map bit grid kept in RAM (not saved, at most 2 KB a map, the last
8 maps) and the page draws only marked tiles. The map zoom-out changes the
visible rectangle, so the fog must be built after it.

## 11. The page

Tabs, one screen at a time (the 3DS's lower screen): **Party** (cards: icon,
nickname and species, level, gender, HP bar and numbers, status, held item,
ability, nature, four moves with type pill and PP; an open card adds the front
picture, the stats, the contest graph and the hexagon), **Battle** (your active
Pokémon as the healthbox shows it; the foe as the 48-pixel bar; the touch menu),
**Where** (the map name, the Area strip, the trail), **Trainer** (the card),
**Bag** (pockets with item name and count, TMs with their move) and **Map**.
HP bars have 48 hard steps with the game's thresholds (green above 24, yellow
10 to 24, red 1 to 9 with stripes and a LOW label, so colour is never the only
cue). The contest graph is the PokéNav's pentagon (Cool, Beauty, Cute, Smart,
Tough) in 32 steps with the sparkles; the IVs/EVs chart is a six-corner hexagon.

**Visual direction ("3DS shell, Gen 3 soul"):** a gem status light (live,
reconnecting, no game) with the place name; a rail or bar of six round
colour-coded tabs; slate-teal beveled panels (the game's window frame when the
art is on); Pixelify Sans and Silkscreen for names and numbers, Nunito for text;
four themes from one block of CSS tokens (Auto, which follows the system and never
forces dark, Day, Night, Sun for glare; `?theme=auto|day|night|sun`);
`prefers-contrast: more`, `forced-colors` and `prefers-reduced-motion` are
honored; the worst text pair is 5.02:1 in Day (`tools/companion/contrast.py`).
Fonts are self-hosted woff2 under SIL OFL 1.1, subset to Latin with the
Portuguese accents (`tools/companion/fonts.py`, pinned to a google/fonts commit and
checked by sha256), their licenses in `web/companion/licenses/` and
`/licenses.txt`; never a font extracted from a game. The bundle is 221,086 bytes
(`BUNDLE_MAX` 224 KiB in `tools/companion/embed.py`; it is static data in the NRO,
not copied to RAM).

**Resume:** one `EventSource`; a gap of over 35 s without a snapshot or `hb`
while the page is visible, or a return from hidden, `pageshow`, `focus` or
`online`, closes it, opens a new one and asks `/api/state`; three failures fall
back to polling. Plain HTTP on a LAN is not a secure context, so Screen Wake
Lock is unavailable: Keep screen on is a best-effort button (a muted looping
video as NoSleep.js does, `keepawake.mp4/webm` made by `tools/companion/keepawake.sh`),
labelled "not guaranteed"; iOS wants HTTP Range for video, which the server does
not do (UNVERIFIED on a phone). No service worker, no install prompt. The page
declares its own inline PNG icon so a browser has no reason to ask for
`/favicon.ico`.

**The touch menu** (Battle tab, control ON and paired) follows `ctl.k`:

| `ctl.k` | The menu | Buttons |
|---|---|---|
| `action` | "What will NAME do?" with the asking battler's plate highlighted | 2 x 2: FIGHT (largest), BAG, POKéMON ("(on the console)"), RUN (a second tap within 3 s); at least 56 x 56 CSS px; **Back** when `ctl.back` |
| `move` | the four moves of the asking battler | 2 x 2: name, type chip, PP `cur/max`, the effectiveness icon when `moves[].eff` exists (one per foe in a double battle); 0 PP is dimmed, not disabled; a slot beyond `ctl.mv` is not drawn; **Back** |
| `target` | "Which one?" | one button per `ctl.tg` entry drawn as the plates are, in the game's cursor order; **Back** |
| null, in a battle | "The battle is going: continue on the console" with a spinner | none |
| null, outside | not drawn | |

Not paired: the plates and under them "Play from the phone" with the PIN box.
A tap sends `{"n","q","a"...}`, then **all buttons go to "sent" (disabled)** until
`ctl.q` changes or `ctl.last.n` equals the `n`; `stale` refreshes silently; `bad`
flashes the button and logs; `timeout` shows "no answer from the console" and
retries the same `n` once the snapshot is live; `401` shows the PIN box;
`navigator.vibrate(10)` where it exists. Buttons are buttons, in order, with
`aria-label`s that say the move and the type; focus moves to the first button of
a new question; `aria-live="polite"` announces "Your turn: FIGHT, BAG, POKéMON,
RUN". Portuguese: `LUTAR`, `BOLSA`, `POKéMON`, `FUGIR`, `Voltar`, `(no console)`.
The page's strings are its own, never a ROM text.

### The layout system

The page is drawn for every screen shape, not a list of devices
(`web/companion/app.css`, `app.js`):

- **Pictures at whole device pixels.** One game pixel is `--g1`, `--g15` or
  `--g2` CSS px, each snapped by `app.js fitScreen()` to a whole number of device
  pixels (a screen with a ratio of 2.8125 draws 3, 4 and 6; 3.5 draws 4, 5 and 7).
  Party icons, front and item pictures, the trainer's picture, the window frame's
  border (`--fb`, 8 game pixels), the HP bar's steps and Silkscreen's size use
  them. The fallbacks in the stylesheet are 1, 1.5 and 2 px. A pixel-art page on a
  phone whose ratio is not a whole number is soft or uneven.
- **Fluid type and spacing:** every font size is a `--fs-*` token with a
  `clamp()`; no fixed heights on text, unitless line heights; names wrap.
- **Safe areas** (`env(safe-area-inset-*)`) in `--sat/--sar/--sab/--sal` and
  `--pl/--pr`; the real tab bar's and header's heights are measured (`measure()`,
  a `ResizeObserver`) so the page never ends behind the bar. `100dvh` with a
  `100vh` fallback.
- **Two named regimes** (end of `app.css`): where the tabs are (a bar at the
  bottom, or a rail at the left on a phone on its side, where height is scarce,
  and on a wide landscape screen; the rail below a height of 520 px or from 1100
  px wide in landscape; labels gone below 360 px of height, names kept for screen
  readers; the rail scrolls rather than lose a tab) and how many panes (one, or
  two: the party at the left and the open card, battle, place and trainer, bag or
  map at the right, from 720 px with a bar and 800 px with a rail). The two-pane
  block sets `--panes: 2`, which `app.js wide()` reads, so script and style cannot
  disagree. The pane at the right sticks and scrolls by itself if taller than the
  screen.
- **Container queries:** a card, a plate and the trainer card are containers: the
  front picture is 1.5 or 2 game pixels by the plate's width, an open card has two
  columns from 520 px.
- **Touch targets** of at least 44 x 44 CSS px (menu buttons 56); the tab names
  shrink together (`fitTabs()`) until the widest fits.

Why: the first working console test of v1.1 found the page "did not look good on
a Galaxy S23 Ultra" and the check below failed 244 of 448 cases on it: pictures at
5.625 device pixels per game pixel (uneven), two of five tabs unreachable on its
side with Chrome's toolbar shown (the rail was taller than the screen), names and
chips cut at Android's largest font size, content inside the notch's inset.

## 12. Sockets

The first console test of v1 (the phone's Chrome showed the page's text with no
style and nothing live; the log had one `connect path=/` per load and no
`reject` or `error`) was **not reproducible in Ryujinx**. The cause that fits
every line of the log: the console's socket driver was given buffers for one
socket (`SocketInitConfig.sb_efficiency = 1`, libnx: "number of buffers for each
socket", 1 to 8; the phase 1 probe ran in Ryujinx, which does not model a
budget). With one, the first connection of a page load takes it and the browser's
next connections (it opens its stylesheet and script together) are never accepted
at the TCP level: no accept, no reset, nothing in the log. This is inferred from
the log and libnx's header; **it is not verified on a console**.

The fix and the rule that stays: the server keeps its own open sockets under a
budget it states (`COMPANION_SOCKET_BUDGET` in `companion_net.h`: the listener, 4
clients, 2 connections lingering after their answer and the one being accepted:
8, libnx's standard maximum), and the Switch's driver is given buffers for that
many (`sb_efficiency = COMPANION_SOCKET_BUDGET`, 658 KiB of transfer memory).
Test that fails without it: `tests/companion/net/test_net.py budget`, where the
driver counts the sockets the server thread opens and closes
(`--wrap=socket,accept,close`) through page loads of seven parallel connections,
a burst of 200 idle connections and 200 that leave at once; the peak must not pass
the budget (22 with the old limits, 8 now). Real-browser tests that pass before
and after, so a page that does not come up cannot pass a gate: `tests/companion/e2e.py`
step 4 (host) and `tests/companion/browser-nx.py` (the NRO in Ryujinx), through
`browser_lib.py` and `tools/companion/browser-check.mjs`.

On the console's next `boot.log`: `companion: sockets: buffers for 8 ...` after
`net up`; one `connect path=` line per page load for each of `/`, `/app.css`,
`/app.js`, the fonts and `/api/*`; the minute's `stats` line has `accepts=N` and
`peak_sockets=P/8`. If the page is still unstyled with `accepts` equal to the
number of page loads, the browser's connections are not reaching the console (a
network or browser rule, not the server).

**What emulators do not model:** HOME, sleep and Wi-Fi loss (what happens to a
`bsd:u` listener when the process is suspended is UNVERIFIED), the radio's power,
a real A57's cost per request and the socket memory. The design assumes the worst:
connections die, the listener may die, the address may change on wake. It treats
any `poll`/`accept` error or address change as "rebuild the listener" and logs
every transition. The address is `gethostid()` (libnx; `INADDR_LOOPBACK` when
there is none) and `nifmGetCurrentIpConfigInfo` (address, mask). On Wi-Fi loss
the row says NO NETWORK and the old URL is dead until the address returns,
maybe different. A server that handles one connection at a time is delayed by a
client that connects and says nothing, so the real server is a non-blocking poll
set.

## 13. Log lines

All through `nx_host_log` (`boot.log`) on the Switch and stderr on the host,
prefix `companion:`; the evidence scripts redact addresses. The PIN and the token
are never in a line (pairing lines carry the token's slot, `#2`).

```
companion: enabled port=8765 via=settings|boot|option      companion: disabled
companion: net up (socket init ok, nifm ok)                 companion: sockets: buffers for 8 ...
companion: applet focus=1 mode=0                            companion: address A.B.C.D/N  |  address none
companion: listening 0.0.0.0:8766                           companion: client A.B.C.D connect path=/api/events clients=1/4
companion: client closed reason=eof|error|ping|stalled|server served=N bytes=B
companion: reject A.B.C.D reason=subnet|host|full|method|bad-request|timeout
companion: reject A.B.C.D reason=path path=/favicon.ico     (a 404: the path asked for, at most 40 characters)
companion: error op=accept errno=N; listener rebuilt (n=3)  companion: address changed; listener rebuilt
companion: publish seq=412 bytes=3811 build_us=180          (the first 20, then one a minute)
companion: stats 60s: requests=R events=E accepts=A clients=C peak_sockets=P/8 build_us_max=U battery=87% charging=0
companion: stopped: S served, E errors, R rebuilds          companion: thread joined (rc=0x0) and closed (rc=0x0)
companion: qr shown 29x29 modules                           companion: qr hidden
companion: pin made (control on)                            companion: control off: every token revoked
companion: pair ok peer=A.B.C.D token=#1 live=2             companion: pair wrong peer=A.B.C.D total=3 left=2
companion: pair peer-lock peer=... wait=30s total=5         companion: pair global-lock peer=... wait=900s total=10
companion: pair killed peer=... total=30; phone control is off until the owner turns it on again
companion: ctl accept n=58 q=14 act=move arg=3 at kind=2 q=14 -> ok
companion: ctl drop n=59 ... -> bad|stale|dup|busy          (first 20, then one a minute)
companion: ctl key A frame=7010 kind=2 q=14                 companion: ctl end n=58 act=move r=done frames=1
companion: ctl cost: 5927 frames with no question mean 148 ns, ...    (at shutdown)
```

Connect, reject and error lines are rate-limited per kind (the first 20, then
one a minute). `battery` is psm's on the Switch and `n/a` on the host. `ctl key`
lines are the frame log of the phone: the frame of every key it pressed, with the
question it pressed at. The host's `ESM_KEYLOG=PATH` environment variable writes
`frame keys phone-keys` for every frame the keys changed: the whole input of a
run.

## 14. Tests and evidence

`tools/perf-gates.sh` has a `companion` group: `tests/companion/run.sh [BUILD]
[OUT]` (needs `ESMERALDA_ROM`), which runs in this order:

1. **net** (`net.sh`, no ROM, no game build): the real server against a fake game
   thread, plain (counting allocations) and under ASan and UBSan: routes,
   headers and refusals (subnet by `127.0.0.2`, Host, 405, 404, 414, 431, 400,
   the fifth client's 503), freshness, event streams, slow, silent and stalled
   clients, address changes and listener rebuilds (`COMPANION_FAKE_ADDR_FILE`),
   the port fallback, stop in under 300 ms, 200 simultaneous connects, the
   parser fuzzed (150,000 inputs, every prefix), the socket budget, the four
   picture routes (sizes, headers, the `s` suffix, every malformed id a 404), and
   phone control: `auth_test.c` (every limit against a fake clock and a fake
   random source, no network), the POST parser fuzz, the scenarios `ctl-off`,
   `ctl-pair`, `ctl-lock`, `ctl-do`, `ctl-kill` against a fake game thread
   (`net/control_stub.c`; `COMPANION_FAKE_CONTROL=1` turns the routes on).
2. **state** (`state.sh`): replays with `--companion-log`; every published line is
   checked by `check-schema.py` against `docs/companion.schema.json` and section
   6's rules (title, continue, new game, field, wild, double, Safari, status, a
   maxed fixture that truncates, English and Portuguese, the two QoL toggles off
   and on), cross-checked against pret's source text, the save's bytes and the
   replay's own facts; the checker rejects 30 faults put into real snapshots; the
   charmap converter round-trips every name; the pictures (`art.py`); the Area
   strip (`expect_area.py`, against pret's `wild_encounters.json` and the save's
   Pokédex bits); the stat stages (`stages.replay`, and a gdb run that samples the
   builder mid-turn, with no `st`, and at the question, with it); the contest
   conditions; the LZ77 decoder and QR code (`lz_test.c`, `qr_test.c` under ASan
   and UBSan; `qr_check.py` decodes them with OpenCV when installed;
   `qr_overlay_test.c` draws the overlay on an SDL software renderer);
   `where.cell` against a gdb call of the game's own function at 30 positions and
   `where.marks` against the save's flags (`expect_region.py`); `region.py`
   (`/api/region` equals what `gbagfx` makes of pret's map files); and sampling
   changes nothing: `menus.replay` and `first-gym.replay` give the same run log,
   trace and pictures with and without it.
3. **e2e** (`e2e.py`): the game plays `hold.replay` with the server on while a
   client outside it checks, at three holds (field, Route 102, a wild battle),
   that `/api/state` is the snapshot the log wrote for that seq, that streams
   deliver every seq in order, that the bundle is `web/companion/`'s bytes with
   the CSP and no CORS, every picture served, the refusals and the fifth client;
   a real Chrome loads the page; then the same run with the server OFF has no
   socket, one thread, no `companion:` line and the same pictures, run log and
   trace as ON; `companion=on` in `settings.txt` starts it at boot.
4. **page**: the page's own fixtures (`tests/companion/fixtures/`, the control ones
   written by `make_ctl_fixtures.py`, which must reproduce the committed files) pass the
   schema. The page also has browser
   tests that need Chrome and are steps of `run.sh`: `tools/companion/page-test.mjs`
   (the pairing box and its errors, the touch menu per `ctl.k` against
   `tests/companion/fixtures/control/` made by `make_ctl_fixtures.py`, one
   `/api/do` per question however fast the taps, every answer of `/api/do`, the
   Map tab, the frame as a blob image, the pictures, stat chips, charts, the Area
   strip, the trail, `?art=off`), `map-test.mjs` (the module with real touch,
   wheel, mouse and key events through the DevTools protocol: decode and its
   refusals, fit, pinch about a point, pan clamps, + - Fit Me, the tap on a mark,
   reduced motion, resize; it uses `fake_region.py`, a made-up payload with the
   game's layout and tiles of its own, so no test holds the game's art) and
   `contrast.py`. `tools/companion/mock-server.py` serves `web/companion/` and the
   API for them.
5. **ctl** (`ctl.sh`, `ctl.py`): a wild battle and a double battle won from HTTP on
   the host build; the key stream of the run played back as plain buttons is the
   same game; every refusal of the judgement; keys only at a question (kind 1 to
   3); only A, B and the D-pad reach the game; a late command (`--companion-stall-ms
   2000`) is `stale`; a flood is 429; every command ends; the PIN and token are in
   no log line and the digits in no file of the run but `settings.txt`.
   `ctl-state.sh` (under gdb): at each of the three controller states the observed
   `kind`, `battler`, `cursor` and `tg` equal what pret's own functions act on, in
   Safari, Wally, link and recorded battles `kind` stays none, `reachable_targets`
   equals the set the game's cursor visits for every move target kind, and the kill
   half.
6. **layout** (`layout.sh`): the layout check below.

`tests/companion/run-nx.sh` (not a host gate; under the Ryujinx lock) plays the
same replays in the NRO with `companion=on` and the same clients on Linux: each
hold's `/api/state` is the host build's byte for byte after `seq`, the stream, the
bundle, a refusal, the clean thread exit, an empty heap probe, and the bytes of the
frame, front pictures (both palettes), item icon and trainer picture. It also
drives the real `curl` binary through loopback and the LAN address Ryujinx
reports. For phone control: the NRO pairs (`randomGet` gives a 26-character token),
a wrong PIN is 401 and five lock, a battle is won live from the host's HTTP client
at the console's own pace (`ctl-nx.py`), the host build's recorded key stream played
as plain buttons ends in the host's `/api/state` byte for byte, control OFF has no
`ctl` and POST is 405, `/api/region` is the host's bytes, and a real Chrome loads
the page styled and live (`browser-nx.py`).

**Evidence.** `tools/evidence/companion.sh BUILD_DIR OUT_DIR` takes the whole
set into a folder you name: screenshots of each tab at `phone-` (390x844),
`tablet-` (820x1180), `s23-` and `s23l-` shapes, in the field and in a battle, in
both languages and the four themes, the touch menus, the PIN box and the map,
all with `?art=off`, and `server-*.log` with addresses redacted.
`docs/evidence/companion/` keeps a dozen of those screenshots and the
`state-*.json` fixtures the state group checks against the schema; `COMPANION_FIXTURES=DIR
tests/companion/state.sh` writes the fixtures again.

### The layout check

`tests/companion/layout.sh` runs `node tools/companion/layout-check.mjs`: the
page in headless Chrome (DevTools protocol, no packages) against
`tools/companion/mock-server.py` at **28 viewports**, every tab, in the field, in a
battle and in the phone-control states, English and Portuguese (1,064 cases; about
7 minutes; `--list` prints the viewports):

| Shapes (CSS px, pixel ratio) | Cases |
|---|---|
| Galaxy S23 Ultra: 384 x 824 at 2.8125 (FHD+) and 412 x 883 at 3.5 (WQHD+), portrait and landscape, with Chrome's toolbars shown and hidden | 8 |
| the same at Android's largest font size (every font size x 1.3): FHD+ portrait and landscape, WQHD+ portrait, toolbar shown | 3 |
| small Android 360 x 640; iPhone 390 x 844 and 430 x 932 (insets 47-59 top, 34 bottom, 47-59 at the sides on their side); portrait and landscape | 6 |
| Galaxy Z Fold: cover 344 x 882 and inner 904 x 1104, portrait and landscape | 4 |
| tablets 768 x 1024, 820 x 1180, 1024 x 1366, portrait and landscape | 6 |
| desktop 1440 x 900 | 1 |

Per case: **hscroll** (the page scrolls sideways, or a visible box sticks out),
**clipped** (text cut by a box that hides overflow; the ink is measured, not the
line box; an ellipsis counts), **overflow** (text spilling out of its box),
**target** (a button, link or tab under 44 x 44 CSS px; menu buttons under 56),
**safe** (text, a button or a picture inside a safe-area inset), **rail** (the end
of the page behind the tab bar or the gesture area; anything under a side rail) and
**pixel** (a game picture at a non-integer number of device pixels per game pixel,
or the frame's `--fb`). A scroll container's content is the container's business.

What the emulation is, so nobody mistakes it for a phone: the viewport, pixel
ratio, safe-area insets and touch come from the DevTools protocol; the insets and
toolbars are **assumptions** written once at the top of the script (a status bar of
24 px, an address bar of 56, a gesture bar of 24, a camera cut-out of 32 at the left
on its side); the emulation snaps a border to whole CSS px where a console's Chrome
snaps to device pixels, so the frame is checked from what the stylesheet asks for;
and the font size is scaled the way Android's setting scales text. **Not verified on
a phone.**

**The check must fail on the page it was written to reject.** `layout.sh` runs it
again on the page of v1.1 taken from git (`--web-rev 13d607f`, S23 viewports only,
`--expect-fail`): it fails in all 176 S23 cases there, and a menu with 36 px buttons
fails too. `--only`, `--states`, `--eval`, `--shots DIR` and `--art off` are for
looking. The insets and toolbars it assumes are at the top of the script; the
regimes' widths are the media queries at the end of `app.css`.

## 15. Frame cost

The budget (the gate is the console's `frames.csv`; Ryujinx has its own
translation costs and the A57 is inferred 4 to 6 times slower per instruction than
the x86 host):

| Item | Host measurement | Budget on the console |
|---|---|---|
| control OFF, every frame | one relaxed atomic load | not measurable |
| control ON, every frame, no question | mean 29 to 49 ns | at most 2 µs mean, 20 µs max |
| control ON, a question waiting | mean 260 to 420 ns | at most 5 µs mean |
| the first control frame (symbol lookup) | 0.56 ms | **0**: done at the toggle |
| a snapshot sample (the `companion_ms` column) | p50 about 0.12 ms | p50 at most 0.15 ms, p99 at most 0.45 ms, max under 15 ms |
| `/api/region` | 16,400 bytes, two LZ77 decodes once per run | server thread; not a frame |
| memory | rings 8 x 32 bytes; executor state 120 bytes; region buffer 16.4 KB; auth 0.7 KB; 3 x 12 KiB mailbox, 4 x 12 KiB client buffers, a 64 KiB thread stack, the bundle in the NRO's data, 658 KiB of socket transfer memory | |

How to measure: `tools/nx-g2-ab.sh` runs NROs interleaved on the G2 segment in
Ryujinx (variants that differ only in the setting and in a load client,
`tools/companion/load-client.py`: one event stream and `/api/state` ten times a
second, with `--pin` and `--commands HZ` for phone control). Only clean runs count
(the host under 5 s at 95% CPU, no frame over 100 ms).

What the runs said (Ryujinx, handheld, 1×):
- The frame rate did not move (59.727) and G2's p99 limit (17.5 ms) holds with the
  feature ON in every clean run.
- The server costs jitter, not work: the p99 of the frame time is about 0.2 ms
  higher (16.75 against 16.95 to 17.1) with the server running, idle or not; it comes
  from the thread existing and waking, not from sampling or clients. Making the
  wake-ups rarer (idle poll 250 ms, with a stream 100 ms, address and applet once a
  second) took the rise from 0.6-1.0 to 0.3 ms; keep them.
- A sample costs p50 0.12 ms and 0.25 to 0.4 ms at p99. The maximum (10 to 17 ms, once
  72 ms) is the first sample of each new game state: Ryujinx translates guest code
  on first use. The console runs native code, so it should not appear there
  (UNVERIFIED).
- **Over budget, honestly:** with a phone paired and idle `companion_ms` p99 is 0.84
  to 1.04 ms (budget 0.45) and the frame time's p99 is +0.13 ms over the read-only app
  (+0.30 ms with ten commands a second; the budget was +0.1). Both stay under 17.5
  ms. It is a dozen frames of 1 to 2.6 ms in 1,250, not a steady cost, and the run
  with more work has the lower p99, so the cause is probably first-use translation,
  not the executor; this was not isolated. Only the console's `frames.csv`
  (`companion_ms` and `late_ms`) settles it.
- Battery: the radio is on whenever the Switch is connected; with a client an event
  stream keeps it from idling deeply (a heartbeat every 15 s). UNVERIFIED; the
  server logs `battery N%` every minute so a 30-minute handheld test, OFF against ON
  with a phone, measures it.

## 16. The owner's OLED checklists

The NRO is pushed as usual (the owner's OK each session). The phone must be on the
same Wi-Fi as the console, not on a guest network that isolates clients. Read
`boot.log` over FTP afterwards (read only); every transition is a `companion:` line.

**The read-only app and the page:**
1. START, OPTION, R (PORT OPTION), COMPANION: RIGHT. The ADDRESS line shows
   `A.B.C.D:8765` (8766 to 8774 if taken); note STARTING, then the address.
2. On the phone open `http://A.B.C.D:8765/`: the page, styled, with a green dot and
   the party. In `boot.log` a `connect path=` line for `/`, `/app.css`, `/app.js`, the
   fonts and `/api/state` or `/api/events`, and the minute's `stats` line with
   `accepts=` and `peak_sockets=` (section 12). Walk to another map, enter a battle
   (the Battle tab opens by itself), change LANGUAGE, open the bag.
3. With the cursor on COMPANION a QR code shows at the right of the picture; point
   the phone's camera at it. It goes when the cursor moves. If a picture is missing
   the page shows a grey placeholder and the log has the `connect path=/api/front/N`
   (or `item`, `frame`, `trainer`) line: say which.
4. Layout: look at the page on the S23 in portrait and on its side with Chrome's
   address bar shown and hidden, once with Android's font size at the largest step:
   all tabs reachable, a Pokémon's picture with square pixels, nothing under the
   gesture bar or the camera, nothing cut. Report a screenshot, the display size, the
   font size and Chrome's version. `boot.log` should have no `reject ... reason=path`
   line (the first test had three, 32, 64 and 111 s after the load and not with it;
   what asked is not established, and the `path=` of the next log says).
5. HOME, wait 30 s, return: does the page recover by itself ("Reconnecting", then
   live)? Sleep for 2 minutes and wake. Wi-Fi off for 10 s and on: the ADDRESS line
   says NO NETWORK, then shows an address, maybe different; does the old one answer?
6. Optional, battery: 30 minutes handheld with COMPANION OFF and 30 with it ON and a
   phone connected; compare the `battery` of the `stats 60s` lines.

**Phone control (v2.0):**
1. PORT page: COMPANION ON, then PHONE CONTROL (CONTROLE REMOTO) ON. The header warns
   ANYONE WITH THE PIN CAN PLAY and the PIN row shows six digits; write them down
   (they show only while the cursor is on PHONE CONTROL or NEW PIN). On CANCEL the
   row is dots. `boot.log` has `pin made (control on)` and no digits.
2. On the phone the Battle tab has "Play from the phone" and the PIN box. Type the
   PIN: the box goes away. Wrong PINs: the page says how many tries are left; the
   fifth locks the phone for 30 s.
3. A wild battle from the phone: FIGHT (the console's cursor moves and its move menu
   opens), a move, one turn with BAG (the console opens its own bag; B there comes
   back). RUN asks a second tap within 3 s; the first alone does nothing. Messages
   that wait for A (level-up box, "learn move?") wait on the console and the page
   says so. `boot.log`: `ctl accept`, `ctl key` (one per press, with the frame), `ctl end
   ... r=done`.
4. A double battle if possible: the target choice, Back at the target choice, Back at
   the second Pokémon's menu.
5. The Map tab (needs the PokéNav): Hoenn with your dot; pinch, drag, tap a town for its
   name and whether you can fly there.
6. HOME while a command is on its way (tap FIGHT and press HOME at once): the command is
   dropped, not played late (`ctl drop ... stale`). Sleep 2 minutes and wake: does the
   page still play (the token lives 2 h idle)? Wi-Fi off 10 s and on: same question.
7. NEW PIN on the console: the phone is unpaired. PHONE CONTROL OFF: the page loses the
   panel and the menus, and POST answers 405 again.
8. Send back which steps worked, the `companion:` lines (`pair ok/wrong/peer-lock`, `ctl
   accept/key/end/drop`, `ctl cost`, `stats 60s`) and the `companion_ms` columns of
   `frames.csv`.

Turn COMPANION (and PHONE CONTROL) OFF afterwards unless the Wi-Fi is yours alone:
while it is on anyone on that Wi-Fi can open the page, and whoever has the PIN plays
your battles. The PIN is in `settings.txt` in plain text.

## 17. Decisions in force

Each is one place to change.

| Decision | Where |
|---|---|
| The read-only pages have no PIN (subnet filter, OFF by default, header warning); **a PIN is mandatory for any input route** (owner, 2026-12-18) | `peer_trusted`, `host_allowed` in `companion_net.c`; `companion_auth.c` |
| The toggle is on the PORT page, before `PORT_BIND_A` | `PORT_SETTING_COMPANION` (patch 0270), the rows (0271), `settings.c` |
| Port 8765, falling back to 8766 to 8774 | `BASE_PORT`, `PORT_TRIES` in `companion.c` |
| Pictures come from RAM, `no-store`, none in the bundle; **no Nintendo art in the repo, the bundle or the page's source** (owner, 2026-12-18) | `companion_state_art`, `app.js` |
| IVs/EVs and Hidden Power's real type only with `qol_summary_ivs`; foe types and move effectiveness only with `qol_move_effectiveness`; the foe's HP only as the 48-pixel bar | `struct view` in `companion_state.c` |
| Eggs show as "Egg" | `put_party` |
| Battery telemetry, one `stats 60s` line a minute | `companion_os_battery`, `stats_step` |
| The snapshot limit is 12 KiB; the bundle limit 224 KiB | `COMPANION_JSON_MAX` (`companion_mailbox.h`), `MAX_BYTES` in `check-schema.py`, the mock's `JSON_MAX`; `BUNDLE_MAX` in `embed.py` |
| A rare palette is drawn as the game draws it (`pal`), foe included, no label | `put_pal` |
| Stat stages of both sides are listed, held to the game's next question | `put_stages`, `waiting_for_the_player` |
| The contest graph is the PokéNav's pentagon in 32 steps, with sparkles | `put_cond` |
| The Area strip is the Pokédex's AREA screen read backwards, seen species only | `read_area` |
| The QR code's theme is `auto` unless `--companion-theme` says otherwise; it shows only while the cursor is on COMPANION | `companion_qr.c`, patch 0272 |
| The committed evidence is taken with `?art=off`; real art only goes to a folder outside the repo | `SHOTS_QUERY` in `shots.mjs`, `tools/evidence/companion.sh` |
| Phone control is synthetic presses through the input layer, not a call into the battle controller; only A, B and the D-pad, as actions after the remap | `input_synthetic` in `input.c`, `companion_control.c` |
| A command applies only at the question it names, once, within 1.5 s | `q`, `n`, `LATE_MS` in `companion_control.c` |
| The PIN is 6 digits made by the console, in plain text in `settings.txt`; PHONE CONTROL is a separate toggle, OFF by default | `companion_auth.h`, `settings.c`, patches 0273 and 0274 |
| Plain HTTP: the PIN and token cross the Wi-Fi in clear; no HMAC | section 9, threat model |
| BAG and POKéMON only open the console's menu; no A button on the phone yet; RUN asks twice (client side) | `web/companion/app.js` |
| The map is read-only, part of COMPANION, from the game's tables by symbol name; the Map tab needs the PokéNav | `companion_state_region`, `put_region`, `/api/region` |
| The local area map waits for a fog of war and the zoom-out | section 10 |

## 18. Roadmap

- **v2.1:** the party menu from the phone (switching is the most useful), an A
  button for the prompts the game's scripts name (level-up, learn move, next
  POKéMON; each as its own safe state; the owner may change this), names of every
  section on the map (about 90 names, 1.4 KB, in the snapshot only while the Map tab
  is open).
- **v2.2:** the local area map with a fog of war, after the map zoom-out.
- Later: a Pokédex browser (seen species), the Match Call and rematch list, signed
  requests, phone commands during G2's key script (G2's script plays its own game, so
  a phone's commands cannot act there; the presses are measured in a live battle run).
- Known limits, not built: a theme setting on the console (the QR's theme is `auto`),
  HTTP keep-alive (a page load is several short connections, inside the socket
  budget), a screen-reader pass on the label-less rail (the names are in the page), and a
  landscape layout for the foldable's cover screen different from the phones'.
- Not planned: Amie/Refresh petting and friendship meters (hidden by the game),
  Rotom Dex chatter, Roto Loto, Poké Finder, the PSS and the GTS.
