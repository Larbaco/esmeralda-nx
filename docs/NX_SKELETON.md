# Switch skeleton NRO and Ryujinx harness

Status: built and measured in Ryujinx (Ryubing). Not run on the OLED.

The Switch side of PLAN P8, built without the game: the host layer the game
will call (`platform/switch/nx_host.h`), a skeleton NRO that exercises it, and
the tools that run and measure it in Ryujinx. The game drops in by linking
the `nx_host` target from `cmake/switch.cmake` and calling the same API.

## Build

```sh
tools/build-nx-skeleton.sh
# -> build/nx-skeleton/esmeralda-nx-skeleton.nro (+ .elf for crash lookups)
```

It runs CMake in the pinned image through `tools/dk.sh`
(`devkitpro/devkita64@sha256:1fc388c3…`, devkitA64 r29.2, gcc 15.2, libnx 4.12,
SDL2 2.28.5 portlib for video; audio is libnx audren directly). Any other
command runs the same way: `tools/dk.sh aarch64-none-elf-addr2line …`.

## The host API (`platform/switch/nx_host.h`)

| Call | What it does |
|---|---|
| `nx_host_init(name)` | log folder, stdout/stderr capture, crash handler, window, audio, pad |
| `nx_host_present(gba555, w, h)` | the frame boundary: draw, wait for the deadline, write the CSV row, pump applet and pad |
| `nx_host_queue_audio(stereo, frames)` | s16 stereo at 48 kHz; returns the frames accepted, drops the rest once 64 ms is queued |
| `nx_host_poll_input()` | `keys` (GBA `REG_KEYINPUT` bit order, 1 = held), `fast_forward` (ZR), raw `buttons` |
| `nx_host_set_ff_multiplier(n)` | pacing while ZR is held: n x 59.7275 Hz, 0 = uncapped; default 3 |
| `nx_host_set_uncapped(b)` | 1x pacing off, for PERF runs |
| `nx_host_set_filter(f)` | `NX_FILTER_NEAREST` or `NX_FILTER_SHARP` (default) |
| `nx_host_should_quit()` | HOME / applet exit requested |
| `nx_host_log(fmt, …)` | a line in boot.log and in `svcOutputDebugString` |
| `nx_host_shutdown()` | closes audio and video, joins and `threadClose`s every thread, probes the heap |

Pixels use the GBA's own 15-bit layout (red in bits 0-4, blue in 10-14), so a
frame built from GBA palette values needs no conversion. Any width works; the
skeleton uses 284x160 (16:9 at 160 lines).

Pad mapping: A=A, B=B, L=L, R=R, Plus=Start, Minus=Select, D-pad or left stick
(dead zone 8192) = D-pad, ZR = fast-forward.

Pacing runs on the system tick, with the renderer's vsync off. Each frame
waits for an absolute deadline every 16.7427 ms (GBA 59.7275 Hz): it sleeps
to 1.5 ms before it and spins on the tick for the rest
(`nx_host_set_pace_spin`, `docs/NX_GAME.md` "Performance"), so the GBA
rate sets the game speed, not the panel's 60 Hz. More than 4 frames behind
(HOME, sleep, a host stall in the emulator) resyncs and logs `pace: … resync`.
Under fast-forward the deadline step is divided by the multiplier, and frames
are drawn at most once per 16.6 ms.

Sharp filter: the frame is scaled up with nearest to the next integer scale
in a render target, then bilinear down to the panel. At 4.5x (handheld), each
pixel edge gets one blended column. Nearest at 4.5x leaves uneven pixel widths.

## Logs

Each run gets `sdmc:/switch/esmeralda-nx/logs/<YYYYMMDD-HHMMSS>/`, and
`logs/latest.txt` names it:

| File | Content |
|---|---|
| `boot.log` | host lines: boot, video/audio setup, mode and filter changes, FF on/off, resyncs, exit steps, heap probes |
| `stdout.log`, `stderr.log` | the program's stdout and stderr (a devoptab hook) |
| `frames.csv` | one row per game frame |
| `crash.txt` | only after a crash |

`frames.csv` columns: `frame, dt_ms` (boundary to boundary), `work_ms`
(boundary to the start of the pacing sleep: pump, game and draw), `ff,
ff_mult, drawn, draw_ms` (upload, render and present, part of `work_ms`),
`audio_queued, underruns, audio_dropped, audio_played, keys`.

One writer thread (core 2) owns every file and appends with
open/append/close every 200 ms. Horizon allows one writer per file, and a
handle that stays open loses its tail on a crash. `latest.txt` is replaced by
removing the old file and then renaming, because FAT refuses rename over an
existing file. Host lines also go to `svcOutputDebugString`, which Ryujinx
logs immediately; its sdmc: mirror lags guest writes.

Audio runs on its own audren thread (core 1), following dw3-switch's OLED-proven
driver: 4 wavebufs of 512 frames, refilled as audren finishes each one. If the
voice stops, it is restarted and the restart is counted. SDL2's Switch audio
driver was dropped after it stopped taking samples for 55 s in a docked
Ryujinx run. An underrun is a refill (the moment the device needs samples)
that finds fewer than 512 frames queued; the gap plays as silence and the
queue re-primes to 21 ms. Holding ZL in the skeleton stops the tone and shows
the counter move.

## Crash reports

`crash.txt` holds `module_base`, the registers with `base+0x…` offsets and
the frame-pointer backtrace. hbl loads the NRO at a different address each
run, often above 4 GiB, so only the offsets are stable:

```sh
tools/symbolize-crash.sh crash.txt build/nx-skeleton/esmeralda-nx-skeleton.elf
```

Ryujinx does not deliver guest data aborts to the libnx handler (dw3
`docs/P5.4_CRASH.md`), so the `crash=sim@N` flag calls the handler with
live registers. The real fault path has not been exercised.

## Ryujinx runs

```sh
tools/ryu-run.sh [--docked] [--flags "frames=3800"] <label> <seconds> "<actions>"
tools/frame-stats.py --min-fps 59.5 --max-p99 17.5 \
  ~/.cache/esmeralda-nx/ryu-evidence/<label>/guest-logs/frames.csv
```

The runner uses its own Xvfb display, never the user's screen, and the
isolated root `$RYU_ROOT` (default `${TMPDIR:-/tmp}/esmeralda-ryu`). On first
use it seeds keys, firmware and config from `$RYU_SEED` (default
`${TMPDIR:-/tmp}/emerald-ryu`), without that root's SD card, which may hold
another project's ROM. `RYU_BIN` names the Ryujinx executable (default
`Ryujinx` on `PATH`). It copies the NRO to
`sdcard/switch/esmeralda-nx/`, writes the skeleton flags, runs the actions, and
ends when the guest logs `exit: done` or `CRASH:`, or when time runs out. Then
it copies the run's log folder to `<evidence>/guest-logs/`.

Actions: `sleep:N`, `key:K`, `down:K`, `up:K`, `shot:NAME`. `shot` saves
Ryujinx's F8 capture at guest resolution as `NAME.png` and the Xvfb screen
as `NAME-x11.png`.

Keyboard mapping (player 1 Pro Controller, from the isolated root's
Config.json; keys are X keysyms):

| Switch | Key | Skeleton use |
|---|---|---|
| A / B / X / Y | `z` / `x` / `c` / `v` | X toggles the filter |
| L / R | `e` / `u` | |
| ZL / ZR | `q` / `o` | ZL: stop audio (underrun test); ZR: fast-forward |
| Plus / Minus | `equal` / `minus` | both together quit |
| D-pad | arrow keys | |
| Left / right stick | `w a s d` / `i j k l` | |

Skeleton flags (`--flags`, written to
`sdmc:/switch/esmeralda-nx/skeleton-flags.txt`): `frames=N` (quit after N
frames), `ff=N`, `filter=nearest|sharp`, `uncapped`, `crash=sim@N`,
`width=N`.

Ryujinx's F8 capture stalls the guest while it encodes (one docked run had a
274 ms frame and 10 resyncs at the capture). Measured runs therefore take no
screenshots; `tools/nx-skeleton-evidence.sh` takes them in separate short runs.

The runner sets Ryujinx's audio backend to Dummy. Ryujinx's audio renderer
still runs on a real-time clock (`AudioProcessor.cs`), so the guest consumes
48 000 frames/s (measured 48 011) and underruns are real, but nothing plays on
the host. It also hides Ryujinx's `Kernel` log class: Ryubing logs "Unknown
ThreadType struct version" on every context switch of a libnx thread, about
12 lines per frame.

## Evidence

Final pass (`docs/evidence/nx-skeleton/README.md`): handheld 59.728 fps with
p99 17.352 ms; docked 59.728 fps with p99 17.548 ms, 0.05 ms over G2's
17.5 ms; FF x3 at 179.18 fps (3.00x). Audio had 0 underruns at 1x, and
consumption measured 47 987-47 995 frames/s.

## Known gaps

- Nothing has run on the OLED. Still to check there: whether presenting with
  vsync off tears, the real audren timing, HOME/sleep, and the hbl exit back
  to hbmenu and Sphaira.
- HOME exit is untested: Ryujinx has no HOME button for an NRO. The path is
  SDL's `appletMainLoop` producing `SDL_QUIT`. The scripted runs end through
  `frames=N` or Plus+Minus.
- The crash handler has run only through `crash=sim`. abort/assert/`fatalThrow`
  are not wrapped yet (dw3 wraps them with `-Wl,--wrap`).
- `shot:` waits 1 s for Ryujinx's F8 file. On a saturated host the capture
  can land later and be missed (the final docked screenshot run).
- No nxlink stdio, no NACP icon (libnx's default), no release workflow.
- Ryujinx runs have frame-time bursts: for a few seconds, frames take
  25-520 ms, and `draw_ms` carries most of each spike. The bursts line up with
  the host, not the guest. Before one burst, all 16 host cores were 98-99%
  busy for seconds, with CPU pressure avg10 at 34-38% (other work on the same
  machine). A run on a quiet host had no frame over 33 ms. Ryujinx's
  low-latency GC did not remove them. `ryu-run.sh` now records host CPU per
  run (`host-cpu.log`, and a `host cpu:` line in `summary.txt`), so judge a
  run's p99 against its load. The OLED numbers decide G2, not Ryujinx.
- Ryujinx has no time-zone archive in the isolated root, so the guest's local
  time is UTC there. Run folders are named in UTC (3 h ahead of the host).
- Audio rate drift is not handled. The game clock (system tick) and the audren
  clock are assumed equal. Over 60 s in Ryujinx consumption matched (see the
  evidence), but on hardware a slow drift would show up as rare underruns or
  drops. A resampler that follows the queue depth would fix it.
