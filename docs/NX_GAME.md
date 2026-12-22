# The game on the Switch

`build/nx-game/esmeraldanx.nro` is the game itself: pret's C and data
cross-compiled for aarch64 with the platform layer. The Switch side of the
platform is `platform/switch/` (the host layer `nx_host.h`, audio, logs, crash
reports, profiles, the PPU's line workers). A skeleton NRO
(`platform/switch/skeleton/`, `tools/build-nx-skeleton.sh`) exercises
`nx_host.h` without the game and is a test bench for the host layer.

## Build

```bash
tools/build-nx.sh            # needs docker, the host toolchain of README.md
tools/nx-sd-folder.sh        # ~/.cache/esmeralda-nx/sd/switch/esmeralda-nx/: NRO + README.txt, no ROM
```

The script builds pret's tools and assets on the host into `build/nx-game/pret`
(data and headers, the same for any target), then configures `CMakeLists.txt`
with devkitA64's `Switch.cmake` in the pinned image (`tools/dk.sh`:
`devkitpro/devkita64@sha256:1fc388c3…`, devkitA64 r29.2, gcc 15.2, libnx 4.12,
SDL2 2.28.5 for video; audio is libnx audren directly). Any other command runs
the same way: `tools/dk.sh aarch64-none-elf-addr2line …`. The image rebuilds
pret's `preproc`, because the host's needs glibc 2.38 and the image has 2.36;
`tools/pretcc` and `tools/asm/pretas` take it from `PRET_PREPROC`, and the data
is assembled with `aarch64-none-elf-as` (`PRET_AS`). libnx's specs link a PIE NRO.

The NRO is a from-ROM build (`ESMERALDA_ASSETS_FROM_ROM`, on by default for the
Switch): it carries none of the assets' bytes and copies them from the checked
ROM at boot (`docs/DISTRIBUTION.md`).

## On the SD card

| Path | What |
|---|---|
| `sdmc:/switch/esmeralda-nx/esmeraldanx.nro` | the game |
| `sdmc:/switch/esmeralda-nx/*.gba` | the owner's ROM under any name: each `.gba` there is checked by SHA-1 and the first match (by name) is used; none opens the system error applet |
| `sdmc:/switch/esmeralda-nx/saves/<user>/<rom name>.sav`, `.sav.rtc` | the 128 KiB flash save (GBA layout) and the clock offset, one folder per Switch user (Profiles); named as mGBA names it, or an existing `emerald.sav` while no `<rom name>.sav` exists |
| `.../saves/<user>/profile.txt`, `imported.txt` | the user's nickname and first day, and what was copied into the folder when it was made; for people, the game does not read them |
| `sdmc:/switch/esmeralda-nx/<rom name>.sav`, `emerald.sav` | saves from before profiles: copied into each new user folder, never changed again |
| `sdmc:/switch/esmeralda-nx/settings.txt` | the port's settings (`docs/FEATURES.md`); written when one changes, apart from the save |
| `sdmc:/switch/esmeralda-nx/args.txt` | optional: the host build's options (`--press`, `--frames`, `--shot`, `--save`, `--settings`, `--headless`, `--replay`, `--narrow`, `--filter nearest\|sharp`; the last two for one run, over `settings.txt`), plus `--uncapped` and `--pace-spin-us N` for benchmarks |
| `sdmc:/switch/esmeralda-nx/logs/<run>/` | `boot.log`, `frames.csv`, `stdout.log`, `stderr.log`, `crash.txt`; `replay/` for a replay (run log, screenshots, save) |

Pad: A, B, L, R, Plus = Start, Minus = Select, D-pad or left stick (dead zone
8192). X, Y, ZL and ZR are the port's (`docs/FEATURES.md`, "Controls"). Audio:
the 65536 Hz mix is resampled linearly to audren's 48 kHz
(`platform/switch/nx_sound.c`).

## The host layer (`platform/switch/nx_host.h`)

| Call | What it does |
|---|---|
| `nx_host_init(name)` | log folder, stdout/stderr capture, crash handler, window, audio, pad |
| `nx_host_present(gba555, w, h)` | the frame boundary: draw, wait for the deadline, write the CSV row, pump applet and pad |
| `nx_host_queue_audio(stereo, frames)` | s16 stereo at 48 kHz; returns the frames accepted, drops the rest once 64 ms is queued |
| `nx_host_poll_input()` | `keys` (GBA `REG_KEYINPUT` bit order, 1 = held) and the raw `buttons` |
| `nx_host_set_filter(f)` | `NX_FILTER_NEAREST` or `NX_FILTER_SHARP` (default) |
| `nx_host_should_quit()` | HOME / applet exit requested |
| `nx_host_log(fmt, …)` | a line in boot.log and in `svcOutputDebugString`; any thread |
| `nx_host_shutdown()` | closes audio and video, joins and `threadClose`s every thread, probes the heap |

Pixels use the GBA's own 15-bit layout (red in bits 0-4, blue in 10-14); any
width works (284×160 is 16:9 at 160 lines).

**Pacing** runs on the system tick with the renderer's vsync off. Each frame
waits for an absolute deadline every 16.7427 ms (GBA 59.7275 Hz): it sleeps to
1.5 ms before it and spins on the tick for the rest (`--pace-spin-us N`; 0 sleeps
the whole wait), so the GBA rate sets the game speed, not the panel's 60 Hz. More
than 4 frames behind (HOME, sleep, a host stall in the emulator) resyncs and logs
`pace: … resync`. Under fast-forward the deadline step is divided by the
multiplier and the host draws at most one frame per 16.6 ms; the frames it will
not draw skip the PPU (`frame_skip_next_picture`).

**Sharp filter:** the frame is scaled up with nearest to the next integer scale
in a render target, then bilinear down to the panel. At 4.5× (handheld) each
pixel edge gets one blended column; nearest at 4.5× leaves uneven pixel widths.

**Audio** runs on its own audren thread (core 1) following dw3-switch's
OLED-proven driver: 4 wavebufs of 512 frames, refilled as audren finishes each
one. If the voice stops it is restarted and the restart is counted. An underrun
is a refill (the moment the device needs samples) that finds fewer than 512
frames queued; the gap plays as silence and the queue re-primes to 21 ms.
SDL2's Switch audio driver was dropped after it stopped taking samples for 55 s
in a docked Ryujinx run. Audio rate drift is not handled: the game clock (the
system tick) and the audren clock are assumed equal (they matched over 60 s in
Ryujinx); a resampler that follows the queue depth would fix a drift on hardware.

## Logs

Each run gets `sdmc:/switch/esmeralda-nx/logs/<YYYYMMDD-HHMMSS>/`, and
`logs/latest.txt` names it (replaced by removing the old file and then renaming,
because FAT refuses rename over an existing file).

| File | Content |
|---|---|
| `boot.log` | host lines: boot, video/audio setup, mode and filter changes, speed, resyncs, `scene:`, `qol:`, `companion:` and `profile:` lines, exit steps, heap probes |
| `stdout.log`, `stderr.log` | the program's stdout and stderr (a devoptab hook) |
| `frames.csv` | one row per game frame |
| `crash.txt` | only after a crash |

`frames.csv` columns: `frame, dt_ms` (boundary to boundary), `work_ms` (boundary
to the start of the pacing sleep), `ff, ff_mult, drawn, draw_ms` (the hand-over
to the render thread), `audio_queued, underruns, audio_dropped, audio_played,
keys, late_ms` (the frame boundary minus its pacing deadline), then the stages
`game_ms` (pret's code since the last host hook), `lines_ms` (lines 0-159: their
handlers, H-Blank DMA and the line captures), `ppu_ms` (the game thread's part of
drawing the lines), `vblank_ms` (with `m4a_ms`, the m4a mixer, inside it),
`mix_ms` (the frame's sound), `workers_ms` (the line workers' CPU time) and
`render_ms` (the render thread's upload, render and present; the last two are not
in `work_ms`), `shown_ms` (a shown frame's start to the end of its present) and
`companion_ms` (the companion's sample). `tools/frame-stats.py` reads it and splits
the frames over 17.5 ms into those whose work took over a frame and those that
woke late.

One writer thread (core 2) owns every file and appends with open/append/close
every 200 ms: Horizon allows one writer per file, and a handle that stays open
loses its tail on a crash. Host lines also go to `svcOutputDebugString`, which
Ryujinx logs at once (its `sdmc:` mirror lags guest writes, so a log read while it
runs can look like a hang).

**Reading a log.** A log with no `exit:` line is not a crash: closing the game from
HOME ends the suspended process, so the log just stops, usually after a `pace: N
ms behind, resync` line (the HOME press, logged when the game ran again). A crash
is a `crash:` line and `crash.txt` (CPU exceptions only). A hang is `frames.csv`
ending while the log's clock goes on; `frames.csv` with normal rows (`game_ms`
about 0.02 ms on an idle screen, `work_ms` under 1 ms) to its last line is a game
that was running when it was closed. A "Y bag pressed" line is `input.c` logging the
key on any screen; only the field's start menu acts on it. A run's log has no
`LZ77` warning: trainer back pics are not compressed and start with a zero word
(size 0), so the GBA, mGBA and the port write nothing.

## Crash reports

`crash.txt` holds `module_base`, the registers with `base+0x…` offsets and the
frame-pointer backtrace. hbl loads the NRO at a different address each run, often
above 4 GiB, so only the offsets are stable:

```sh
tools/symbolize-crash.sh crash.txt build/nx-game/cmake/esmeralda.elf
```

Ryujinx does not deliver guest data aborts to the libnx handler, so the skeleton's
`crash=sim@N` flag calls the handler with live registers; the real fault path has
not been exercised, and abort/assert/`fatalThrow` are not wrapped (dw3 wraps them
with `-Wl,--wrap`).

## Profiles

Each Switch user has their own save, chosen at launch as the owner's dw3-switch
does it (`platform/switch/nx_profile.c`):

1. `accountInitialize`. If the account service fails, the save folder is
   `saves/shared/`.
2. The preselected user (`accountGetPreselectedUser`): a HOME forwarder or an
   hbmenu started over a game passes the user picked on HOME, and no selector shows.
3. Else the only user, when the console has one.
4. Else the system's profile selector (`pselShowUserSelector`). If the player
   cancels it, the game does not start: nothing is written and the NRO returns to
   where it was launched from.

The user's folder is `saves/<uid>/`, the account's 32 hex digits, with
`profile.txt` (`nickname=`, `first_seen=`). Another profile cannot see it in the
game, but the files are plain files on the SD: this separates players, it does not
protect saves.

**The old save.** The first time a user's folder is made, the saves in
`sdmc:/switch/esmeralda-nx/` (`<rom name>.sav` and `emerald.sav`, each with its
`.rtc` and any `.tmp` a stopped write left) are copied into it, and `imported.txt`
records what. They are copied, never moved: every user who starts the game for the
first time gets a copy. The folder is filled under `saves/<uid>.tmp` and renamed,
so a stop half way copies again next time. If the folder cannot be made, the game
plays on the base folder and logs it. The port's settings stay one file for every
user. `--save` (the Ryujinx tools pass `--save sdmc:/switch/esmeralda-nx/emerald.sav`)
and `--replay` skip the whole step.

boot.log has a `profile:` line per step: the applet type, each call's result code,
the user count, why the user was chosen, the folder, each file copied or `folder
exists: no copy`, the save, and `account service closed` at exit. Ryujinx starts an
NRO as an Application and passes its last-opened user as the preselected one, so it
never shows the selector and the cancel path cannot be run there. **Not verified on
the OLED:** preselected or not from the Album and from a forwarder; the selector's
result on a cancel.

## Replays

`--headless --replay sdmc:/switch/esmeralda-nx/<script>` in `args.txt` plays an
input replay (`platform/replay.h`) as on Linux: no pacing, no sound output, and the
PPU draws only the frames a screenshot reads. Scripts name pret's static functions
and variables (`task:main_menu.c:Task_...`); the NRO keeps no symbol table, so
`tools/pretcc` gives each a global alias and `tools/replay/symbols.py` links a
table of them into both builds (`platform/replay_symbols.h`). Without `--headless`
the replay plays in the window at 1×, with the pad still read.

`tests/route/run-nx.sh [--evidence]` plays `tests/route/first-gym.replay` this way
in Ryujinx (`$RYU_ROOT`, the ROM at `rom.gba`) and fails unless the run log equals
`docs/evidence/g1/run.log` and the screenshots equal those of a Linux run of the
same tree (`tests/route/run.sh`, `build/route/run1`): the route is deterministic
across x86-64 and aarch64. `tools/nx-esmeralda.sh` runs the NRO under Ryujinx with
the Linux build's command line (`--save` and `--shot` mapped to the emulated SD);
`tools/check-saves.sh --nro` uses it.

## Running in Ryujinx

```sh
tools/ryu-run.sh [--docked] [--nro FILE] [--flags "frames=3800"] [--args "OPTIONS"] <label> <seconds> "<actions>"
tools/frame-stats.py --min-fps 59.5 --max-p99 17.5 ~/.cache/esmeralda-nx/ryu-evidence/<label>/guest-logs/frames.csv
```

The runner uses its own Xvfb display, never the user's screen, and the isolated
root `$RYU_ROOT` (default `${TMPDIR:-/tmp}/esmeralda-ryu`). On first use it seeds
keys, firmware and config from `$RYU_SEED` (default `${TMPDIR:-/tmp}/emerald-ryu`),
without that root's SD card, which may hold another project's ROM. `RYU_BIN` names
the Ryujinx executable. It copies the NRO to `sdcard/switch/esmeralda-nx/`, writes
the skeleton flags or `args.txt`, runs the actions, and ends when the guest logs
`exit: done` or `CRASH:`, or when time runs out. It records the host CPU per run
(`host-cpu.log`, and a `host cpu:` line in `summary.txt`): judge a run's p99
against its load. It sets Ryujinx's audio backend to Dummy (the audio renderer
still runs on a real-time clock, so the guest consumes 48,000 frames/s and
underruns are real, but nothing plays) and hides Ryujinx's `Kernel` log class
(Ryubing logs "Unknown ThreadType struct version" about 12 lines per frame).
Only one agent uses Ryujinx at a time (`flock /tmp/esmeralda-ryujinx.lock`).

Actions: `sleep:N`, `key:K`, `down:K`, `up:K`, `shot:NAME` (Ryujinx's F8 capture at
guest resolution as `NAME.png`, and the Xvfb screen as `NAME-x11.png`). F8 stalls the
guest while it encodes (a 274 ms frame and 10 resyncs once), so measured runs take no
screenshots. Keys are X keysyms; player 1's Pro Controller:

| Switch | Key | Switch | Key |
|---|---|---|---|
| A / B / X / Y | `z` / `x` / `c` / `v` | ZL / ZR | `q` / `o` |
| L / R | `e` / `u` | Plus / Minus | `equal` / `minus` (both together quit the skeleton) |
| D-pad | arrow keys | left / right stick | `w a s d` / `i j k l` |

Skeleton flags (`--flags`, written to `skeleton-flags.txt`): `frames=N`, `ff=N`,
`filter=nearest|sharp`, `uncapped`, `crash=sim@N`, `width=N`.

Things Ryujinx gets wrong or cannot show: its time zone archive is missing, so the
guest's local time is UTC and run folders are named in UTC; frame-time bursts of 25
to 520 ms line up with host load, not with the guest (a run on a quiet host had no
frame over 33 ms); a run during which other jobs held the host at 95% for tens of
seconds fails either way (41-57 fps); HOME and sleep do not exist for an NRO there
(the exit path is SDL's `appletMainLoop` producing `SDL_QUIT`, so the scripted runs
end through `frames=N`, `exit: done` or Plus+Minus); nxlink stdio and the HOME exit
back to hbmenu and Sphaira are untested; whether presenting with vsync off tears and
the real audren timing need the OLED. **The OLED decides G2, not Ryujinx.**

## Performance (G2, G6, G6b)

How the frame is built, so a change does not undo it (`docs/GOAL.md` has the pass
criteria). All of it keeps the pixels: `tools/ppu-gates.sh` and `tools/perf-gates.sh`
must pass, and `ESMERALDA_PPU_CHECK=1` draws every line both ways and counts the
frames that differ (0 on the G2 segment, the first-gym route and the menus replay).

- **Lines drawn after the frame, on three cores.** `frame.c` captures each line's
  registers at its moment (`ppu_capture_line`) and draws all 160 lines after line
  159 (`ppu_draw_captured_line`). H-Blank code in pret writes I/O registers only,
  which the capture holds. The game's thread and workers on cores 1 and 2 share the
  lines (`platform/switch/nx_lines.c`). After line 159 the frame copies VRAM and
  palette RAM (97 KiB) and starts the workers; the game thread runs V-Blank and the
  mix, then helps with the lines left. The field's wide maps have two sets for this.
- **The picture leaves the game thread.** The line workers convert each line for
  the texture as they draw it, and a render thread on core 2 owns the SDL renderer:
  the game thread hands each picture over and paces while the render thread uploads,
  renders and presents it. Two picture buffers keep the workers and the render
  thread apart.
- **Frames pipelined.** The PPU keeps two frames of what the lines read (captured
  lines, the OAM table, the view, the VRAM and palette copy): frame N is drawn by the
  workers while the game thread runs V-Blank and frame N+1, which finishes N's lines
  before starting its own. A hook that reads the pixels (a screenshot, a replay)
  waits first. The workers convert a line for the texture only when the host will
  show it. So at 1× `work_ms` no longer measures the frame's cost: use the CPU a
  frame on all threads (`tools/nx-g2-ab.sh` prints it) and `shown_ms`.
- **Cheaper dots.** Text BGs decode a tile row at a time (one shuffle of the palette
  bank); a dot whose window turns effects off takes the top pixel alone; windows mark
  spans; OAM is read once a frame; a line's top dots and, where it can blend, the
  pixel under them are composed back to front eight dots at a time (GCC vector types,
  NEON on the Switch); an OBJ's row is read a tile row at a time and merged eight dots
  at a time; OBJs are listed by pointer; no colour clear on lines without OBJ dots;
  BG lines with no visible dot are left out of the composition.
- **Smaller:** the platform at -O3 (pret's code stays -O2), the frame log row
  without printf, VRAM and palette bases held in registers.
- **Tried and dropped:** composing the top-only dots layer by layer (no gain on the
  host profile), -O3 for pret's code (no gain over the platform alone), LTO over the
  platform (PPU -0.07 ms but mix +0.07 ms), the OBJ row per tile without the
  eight-dot merge, the tile row's nibbles with 128-bit vectors (fewer instructions
  but slower in Ryujinx).

**Measuring.** `tools/nx-g2.sh [--docked] <label>` measures G2: it continues the
owner's Route 101 save with the keys in `tests/g2/presses.txt` (three wild battles
and the walks between them), judges frames 1400-8899 with `tools/frame-stats.py` and
fails a run whose `--trace` differs from `tests/g2/host-trace.txt`. `tools/nx-g2-ab.sh
[--rounds N] [--args "--uncapped"] base=OLD.nro new=NEW.nro` runs NROs interleaved on that segment, gives each
run's CPU a frame on all threads and keeps the runs on an unsaturated host with no
Ryujinx pause (a frame over 100 ms: Ryujinx stopped every guest thread). A single run
of a fast host means nothing; compare interleaved runs. Anchors: at 1× the segment
passes G2 at 59.727 fps with p99 16.75 ms; fast-forward at ZR held is 179.18 fps
(3.00×); uncapped it runs at about 880 fps.

A Ryujinx frame-time spike shows up the first time a game state is reached (the
emulator translates guest code on first use); the console runs native code.

## Known gaps

- Nothing here has been verified on the OLED except what the owner's runs showed
  (59.726 fps with no frame over 17.5 ms in battles at 284 wide).
- No nxlink stdio. `shot:` waits 1 s for Ryujinx's F8 file, which can land later on a
  saturated host and be missed.
