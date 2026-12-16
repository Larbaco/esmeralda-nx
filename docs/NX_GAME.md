# The game on the Switch

`build/nx-game/esmeraldanx.nro` is the game itself: pret's C and data
cross-compiled for aarch64 with the platform layer, on the host from
`platform/switch/nx_host.h` (`docs/NX_SKELETON.md`).

## Build

```bash
tools/build-nx.sh            # needs docker, the host toolchain of README.md
tools/nx-sd-folder.sh        # ~/.cache/esmeralda-nx/sd/switch/esmeralda-nx/: NRO + README.txt, no ROM
```

The script builds pret's tools and assets on the host into
`build/nx-game/pret` (they are data and headers, the same for any target),
then configures `CMakeLists.txt` with devkitA64's `Switch.cmake` in the pinned
image (`tools/dk.sh`). The image rebuilds pret's `preproc`, because the host's
needs glibc 2.38 and the image has 2.36; `tools/pretcc` and `tools/asm/pretas`
take it from `PRET_PREPROC`, and the data is assembled with
`aarch64-none-elf-as` (`PRET_AS`). libnx's specs link a PIE NRO.

The NRO is a from-ROM build (`ESMERALDA_ASSETS_FROM_ROM`, on by default for
the Switch): it carries none of the INCBIN'd assets' bytes and copies them
from the checked ROM at boot (`docs/DISTRIBUTION.md`, D1).

## On the SD card

| Path | What |
|---|---|
| `sdmc:/switch/esmeralda-nx/esmeraldanx.nro` | the game |
| `sdmc:/switch/esmeralda-nx/*.gba` | the owner's ROM under any name: each `.gba` there is checked by SHA-1 and the first match (by name) is used; none opens the system error applet |
| `sdmc:/switch/esmeralda-nx/saves/<user>/<rom name>.sav`, `.sav.rtc` | the 128 KiB flash save (GBA layout) and the clock offset, one folder per Switch user (Profiles, below); the ROM's name with `.sav`, as mGBA names it, or an existing `emerald.sav` while no `<rom name>.sav` exists |
| `sdmc:/switch/esmeralda-nx/saves/<user>/profile.txt`, `imported.txt` | the user's nickname and first day, and what was copied into the folder when it was made; for people, the game does not read them |
| `sdmc:/switch/esmeralda-nx/<rom name>.sav`, `emerald.sav` | saves from before profiles: copied into each new user folder, never changed again |
| `sdmc:/switch/esmeralda-nx/settings.txt` | the port's settings (SCREEN, FILTER, LANGUAGE, SPEED STEP and button assignments), set in the game's OPTION menu, page 2 (`docs/NEXT.md`); written when one changes, apart from the save |
| `sdmc:/switch/esmeralda-nx/args.txt` | optional: the host build's options (`--press`, `--frames`, `--shot`, `--save`, `--settings`, `--headless`, `--replay`, `--narrow`, `--filter nearest\|sharp`; the last two for one run, over `settings.txt`), plus `--uncapped` for benchmarks |
| `sdmc:/switch/esmeralda-nx/logs/<run>/` | `boot.log`, `frames.csv`, `stdout.log`, `stderr.log`, `crash.txt`; `replay/` for a replay (run log, screenshots, save) |

A log with no `exit:` lines is not a crash: closing the game from HOME ends the
suspended process, so the log just stops, usually after a `pace: N ms behind,
resync` line (the HOME press, logged when the game ran again). Six of the
seven earlier runs of the NRO ended that way. A crash is a `crash:` line and
`crash.txt` (CPU exceptions only), and a hang is frames.csv ending while the
log's clock goes on (the writer flushes every 200 ms); frames.csv with normal
rows (`work_ms` under 1 ms) to its last line is a game that was running when it
was closed (`docs/NEXT.md`, QoL W3 items 1 to 8).

Pad: A, B, L, R, Plus = Start, Minus = Select, D-pad or left stick. X opens the
region map after getting the PokéNav and Y the bag in the free overworld.
ZL/ZR decrease/increase speed once per press, from 1× to 8×. The old
`--ff-mult` argument is ignored. The sound keeps its tempo at every speed
(patch 0180, `docs/NEXT.md`, "Music at every speed"). See
`docs/NEXT.md` for remapping and QUIT GAME. Earlier performance evidence
below predates these controls. While fast-forwarding the host draws at
most one frame per display refresh, and the frames it will not draw skip
the PPU (`frame_skip_next_picture`).

Audio: the 65536 Hz mix is resampled linearly to audren's 48 kHz
(`platform/switch/nx_sound.c`).

## Profiles

Each Switch user has their own save, chosen at launch as the owner's
dw3-switch does it (its `docs/PER_USER_SAVES.md`;
`platform/switch/nx_profile.c`):

1. `accountInitialize`. If the account service fails, the save folder is
   `saves/shared/`.
2. The preselected user (`accountGetPreselectedUser`): a HOME forwarder or
   an hbmenu started over a game (title override) passes the user picked on
   HOME, and no selector is shown.
3. Else the only user, when the console has one.
4. Else the system's profile selector (`pselShowUserSelector`). If the
   player cancels it, the game does not start: nothing is written and the
   NRO returns to where it was launched from.

The user's folder is `saves/<uid>/`, the account's 32 hex digits (uid[0]
then uid[1]), with `profile.txt` (`nickname=`, `first_seen=`) to tell the
folders apart. Another profile cannot see it in the game, but the files are
plain files on the SD: this separates players, it does not protect saves.

**The old save.** The first time a user's folder is made, the saves in
`sdmc:/switch/esmeralda-nx/` (`<rom name>.sav` and `emerald.sav`, each with
its `.rtc` and any `.tmp` a stopped write left) are copied into it, and
`imported.txt` records what was copied. They are copied, never moved: the
originals stay as they are, and every user who starts the game for the
first time gets a copy of them. The folder is filled under
`saves/<uid>.tmp` and renamed, so a stop half way copies again next time.
If the folder cannot be made, the game plays on the base folder, as before
profiles, and logs it.

The port's own settings stay one file for every user. `--save` (the
Ryujinx tools pass `--save sdmc:/switch/esmeralda-nx/emerald.sav`) and
`--replay` skip the whole step: no account call, no folder.

boot.log has a `profile:` line for each step: the applet type, the result
code of each call, the user count, why the user was chosen, the folder, each
file copied or `folder exists: no copy`, the save, and `account service
closed` at exit. The OLED's answers (preselected or not, from the Album and
from a forwarder; the selector's result on a cancel) are not checked yet.

Ryujinx (2026-12-14) starts an NRO as an Application and passes its
last-opened user as the preselected one (`accountGetPreselectedUser rc=0x0
valid=1`), with one user or two, so it never shows the selector and the
cancel path cannot be run there. A plain launch made
`saves/00000000000000010000000000000000/` (nickname RyuPlayer), copied the
base folder's `rom.sav` into it, continued it (Teros on the CONTINUE
screen) and saved there (counter 1 to 2), and the base `rom.sav` kept its
sha1; the next launch logged `folder exists: no copy`.

## Replays

`--headless --replay sdmc:/switch/esmeralda-nx/<script>` in `args.txt` plays
an input replay (`platform/replay.h`) as on Linux: no pacing, no sound
output, and the PPU draws only the frames a screenshot reads. Scripts name
pret's static functions and variables (`task:main_menu.c:Task_...`); the NRO
keeps no symbol table, so `tools/pretcc` gives each a global alias and
`tools/replay/symbols.py` links a table of them into both builds
(`platform/replay_symbols.h`). Without `--headless` the replay plays in the
window at 1x, with the pad still read.

`tests/route/run-nx.sh [--evidence]` plays `tests/route/first-gym.replay`
this way in Ryujinx (`$RYU_ROOT`, the ROM at `rom.gba`) and fails unless the
run log equals `docs/evidence/g1/run.log` and the screenshots equal those of
a Linux run of the same tree (`tests/route/run.sh`, `build/route/run1`). On
2026-12-12 they were equal: 390 lines, 12 screenshots, PASS at frame 191029
with `FLAG_BADGE01_GET` (`docs/evidence/g1-nx/`), at 284 wide. The guest
took 1418 s (135 frames/s, 83011 of 191029 frames drawn) with another
Ryujinx running beside it; the same route at 240 wide, before widescreen,
took 802 s (238 frames/s) with Ryujinx alone on the host.

## Evidence (Ryujinx)

`tools/nx-game-evidence.sh` runs a scripted new game to the player's house and
a save at 1×, then CONTINUE from that save, pad keys and 20 s of ZR, handheld
and docked, into `docs/evidence/nx-game/`.

| | handheld | docked |
|---|---|---|
| G2, 1×, 10580 frames (176 s) | 59.683 fps, p99 18.55 ms (fail) | 59.641 fps, p99 18.73 ms (fail) |
| G5, ZR held 20 s | 179.18 fps (3.00×) | 179.18 fps (3.00×) |

The G2 row above is a build before widescreen and before the PPU work
below, on another segment; G2 now passes (Performance).

## Performance (G2)

`tools/nx-g2.sh [--docked] <label>` measures G2 in Ryujinx. It continues
the owner's Route 101 save with the keys in `tests/g2/presses.txt`: three
wild battles in the grass and the walks between them. It judges frames
1400-8899 (7500 frames, 125.6 s) with `tools/frame-stats.py`, and fails a
run whose `--trace` differs from `tests/g2/host-trace.txt`. frames.csv has
`late_ms`, the frame boundary minus its pacing deadline, so frame-stats
splits the frames over 17.5 ms into those whose work took over a frame and
those that woke late.

| G2 segment, Ryujinx | handheld | docked |
|---|---|---|
| fbea368 (before) | 58.551 fps, p99 25.80 ms, work p50 16.0 ms (fail) | not run |
| now | 59.727 fps, p99 16.746 ms in 3 of 3 runs, work p50 2.93 ms (pass) | 59.727 fps, p99 16.747-16.750 ms in 3 of 3 runs, work p50 2.95 ms (pass) |

`docs/evidence/g2/` has every run (`runs.txt`, host load included) and the
report, boot.log and trace of one handheld and one docked run. With the
whole wait slept (`--pace-spin-us 0`) docked runs gave p99 17.12, 18.33
and 17.30 ms. The NRO's screenshots at 10 frames of the segment equal the
host build's pixel for pixel, and G5 still holds: 179.18 fps (3.00x) with
ZR held.

What changed, in the order measured (`docs/GOAL.md`, iteration 11):

- **Lines drawn after the frame, on three cores.** `frame.c` captures each
  line's registers at its moment (`ppu_capture_line`) and draws all 160
  lines after line 159 (`ppu_draw_captured_line`). H-Blank code in pret
  writes I/O registers only, which the capture holds;
  `ESMERALDA_PPU_CHECK=1` draws every line both ways and counts the frames
  that differ (0 on the G2 segment). On the Switch the game's thread and
  workers on cores 1 and 2 share the lines (`platform/switch/nx_lines.c`).
  Work p50 17.5 to 6.1 ms.
- **Cheaper dots.** Text BGs decode a tile row at a time; a dot whose
  window turns effects off takes the top pixel alone; windows mark spans;
  OAM is read once a frame. Work p50 6.1 to 3.0 ms.
- **Pacing that spins the last 1.5 ms.** With the work at 3 ms, most
  frames over 17.5 ms were late wakes from the sleep: `late_ms` p50
  0.06 ms but p99 0.7-1.5 ms, 51-83 frames a run against a budget of 75.
  The wait now sleeps to 1.5 ms before the deadline and spins on the tick
  (`--pace-spin-us N` in args.txt; 0 sleeps the whole wait).

Discarded: composing the top-only dots back to front, layer by layer, gave
no measurable gain on the host profile.

`tools/ppu-gates.sh` is the pixel gate for PPU and frame-loop changes: p1
and g3 reproduce their evidence, the first-gym route logs
`docs/evidence/g1/run.log` with screenshots whose center 240 columns equal
`docs/evidence/g1`, and the G2 segment passes `ESMERALDA_PPU_CHECK`.

Host load decides Ryujinx runs. A run during which other jobs held the
host at 95% busy for tens of seconds fails either way (41-57 fps); runs on
an idle host are the ones compared. The OLED is not measured.

## Per-frame work (G6)

frames.csv splits each frame's `work_ms` into stages (`platform/frame.h`,
`tools/frame-stats.py`): `game_ms` (pret's code since the last host hook),
`lines_ms` (lines 0-159: their handlers, H-Blank DMA and the line
captures), `ppu_ms` (the game thread's part of drawing the lines), `vblank_ms`
(with `m4a_ms`, the m4a mixer, inside it), `mix_ms` (the frame's sound),
`draw_ms` (the hand-over to the render thread), `workers_ms` (the line
workers' CPU time) and `render_ms` (the render thread's upload, render and
present), the last two not in `work_ms`, and `shown_ms` (a shown frame's
start to the end of its present). `tools/nx-g2-ab.sh [--args --uncapped]`
runs NROs interleaved on the G2 segment, gives each run's CPU a frame on
all threads, and keeps the runs on an unsaturated host with no Ryujinx pause (a frame over 100 ms: Ryujinx
stopped every guest thread, seen while the host's swap was full).
`tools/perf-gates.sh` runs the host gates a change must pass.

| G2 segment, Ryujinx, work_ms | handheld mean | handheld p50 | docked mean | docked p50 |
|---|---|---|---|---|
| 278fe85 (3 and 2 runs) | 3.213 | 2.942 | 3.212 | 2.951 |
| 13de4f8 (2 clean of 3, and 2 runs) | 1.560 (48.6%) | 1.405 (47.8%) | 1.524 (47.4%) | 1.385 (46.9%) |

Every run of both kept 59.727 fps with p99 16.745-16.748 ms (one final
handheld run, with a pause, 59.654 fps). Mean stage times, handheld:

| ms | game | lines | PPU | V-Blank (m4a) | mix | draw | other | render thread |
|---|---|---|---|---|---|---|---|---|
| 8bf0697 (278fe85's code, timed; 4 runs) | 0.089 | 0.072 | 1.81 | 0.092 (0.042) | 0.252 | 0.99 | 0.10 | none |
| 13de4f8 (2 runs) | 0.096 | 0.042 | 1.03 | 0.092 (0.049) | 0.223 | 0.013 | 0.07 | 0.80 |

Where it went, in the order measured (`docs/evidence/g6/runs.txt` has
every run, the profiled ones and the dropped ones):

- **The picture leaves the game thread.** The line workers convert each
  line for the texture as they draw it, and a render thread on core 2 owns
  the SDL renderer: the game thread hands each picture over (0.01 ms) and
  paces while the render thread uploads (0.31 ms), renders (0.15) and
  presents (0.31) it. Two picture buffers keep the workers and the render
  thread apart. Work mean 2.72 to 1.99 ms in the render thread's A/B.
- **The PPU, eight dots at a time** (GCC vector types, NEON on the Switch):
  a line's top dots and, on lines that can blend, the pixel under them,
  composed back to front instead of a front-to-back walk per dot; a text
  BG's 4bpp tile row decoded with one shuffle of its palette bank; an
  OBJ's row read a tile row at a time and merged eight dots at a time.
  Each was checked against the code it replaces on every dot of the G2
  segment, the first-gym route and the menus replay (0 differences).
- **The lines are drawn while V-Blank and the sound mix run.** After line
  159 the frame copies VRAM and palette RAM (97 KiB, 0.02 ms) and starts
  the workers; the game thread runs V-Blank and the mix, then helps with
  the lines left. The field's wide maps have two sets for this.
- **Smaller:** the platform at -O3 (pret's code stays -O2), the frame log
  row without printf, VRAM and palette bases held in registers.

Dropped: -O3 for pret's code too (no gain over the platform alone), LTO
over the platform (PPU -0.07 ms but mix +0.07 ms), the OBJ row read per
tile without the eight-dot merge (no measurable change on its own).

Uncapped (`--uncapped`, the same segment): 436 to 678 fps, 1.56x. The host
presents at most every 16.6 ms, so uncapped the base pays its 0.95 ms
present on one frame in seven and the render thread's share of the 1x gain
is absent; the 1.56x is the rest (`docs/evidence/g6/uncapped.txt`).

On 13de4f8 the rest still holds: the first-gym route in the NRO logs
the same 390 lines and draws the same 12 screenshots as the host (158 s of
guest wall time, 222 s before), 10 screenshots of the G2 segment equal the
host's, `tools/check-saves.sh --nro` passes 23/23, and ZR runs at 179.18 fps
(3.00x). `tools/perf-gates.sh` also runs `ESMERALDA_PPU_CHECK` on the
first-gym route and the menus replay (0 frames differ), which before ran
only on the G2 segment.

## Throughput (G6b)

Uncapped (`tools/nx-g2-ab.sh --args --uncapped`) the segment runs as fast as
the game thread goes, with the PPU still drawing every frame (`--trace`)
and one picture shown a display refresh. In one interleaved session, 3 runs
each:

| | fps | CPU a frame, all threads | game thread | line workers |
|---|---|---|---|---|
| 278fe85 | 415.1 (413-431) | 5.77 ms (its code with `workers_ms`, 419 fps) | 2.38 ms | 3.39 ms |
| 421fbd6 | 886.2 (817-887) | 3.65 ms | 1.13 ms | 2.02 ms |

2.13x by the medians (the final run at 817 fps had the host 46% busy). The
render thread adds 0.50 ms a frame of wall time on core 2 (one present in
about 15 frames, slowed by sharing the core with a worker). What gave it,
after 13de4f8's 1.56x:

- **Frames pipelined.** The PPU keeps two frames of what the lines read
  (captured lines, the OAM table, the view, the VRAM and palette copy):
  frame N is drawn by the workers while the game thread runs V-Blank and
  frame N+1, which finishes N's lines, helping, before starting its own. A
  hook that reads the pixels (a screenshot, a replay) waits for them
  first. The workers convert a line for the texture only when the host
  will show it, and the render thread waits for a picture's last row.
  655/680 to 737/770 fps.
- **Per-line overheads:** OBJs listed by pointer, no colour clear on lines
  without OBJ dots, whole tile rows decoded inline: 737/756 to 775/782 fps.
- **BG lines with no visible dot left out** of the composition: 757/792/721
  to 889/896/880 fps; the workers' CPU 2.37 to 2.01 ms a frame. Which BGs
  those lines are was not measured.

Dropped: the tile row's nibbles with 128-bit vectors. Fewer aarch64
instructions than GCC's 256-bit vector built on the stack, but 3 runs each
in Ryujinx gave 783/789/778 to 749/745/753 fps.

At 1x the same code moves the PPU off the game thread: work_ms handheld
mean 3.224 to 0.708 ms, p50 2.958 to 0.478 ms (docked 3.323 to 0.585,
3.035 to 0.473), so work_ms no longer measures the frame's cost. The CPU a
frame on all threads does: 6.67 ms (278fe85's code, timed) to 4.63 ms
handheld, 4.37 ms docked. A frame is shown 2.35-2.42 ms after its start
(p50; p99 6.0-13.6 ms), inside its 16.74 ms slot, against about 2.14 ms
(p99 5.5) at 13de4f8 (`docs/evidence/g6/g6b-latency.txt`). G2 still
passes: 59.647-59.727 fps, p99 16.746-16.773 ms.

On 421fbd6 G1 (`run-nx.sh`: 390 lines, 12 screenshots, 141 s of guest wall
time), the 10 G2 screenshots, G4 (`check-saves.sh --nro` 23/23) and G5
(179.18 fps, 3.00x) hold.

The limit at 13de4f8 was the PPU: 1.0 ms of the game thread's 1.5 ms, about 3 ms
of CPU a frame over three cores (BGs about half of it, OBJs, the top
pass and blends the rest, in a profiled run). Game code, the lines and the
frame log are 0.2 ms the PPU cannot overlap.
