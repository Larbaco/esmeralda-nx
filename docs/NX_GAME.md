# The game on the Switch

`build/nx-game/esmeralda-nx.nro` is the game itself: pret's C and data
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

## On the SD card

| Path | What |
|---|---|
| `sdmc:/switch/esmeralda-nx/esmeralda-nx.nro` | the game |
| `sdmc:/switch/esmeralda-nx/rom.gba` | the owner's ROM, checked by SHA-1 only; a missing or wrong file opens the system error applet |
| `sdmc:/switch/esmeralda-nx/emerald.sav`, `.rtc` | the 128 KiB flash save (GBA layout) and the clock offset |
| `sdmc:/switch/esmeralda-nx/args.txt` | optional: the host build's options (`--press`, `--frames`, `--shot`, `--save`, `--headless`, `--replay`, `--narrow`), plus `--ff-mult N` and `--filter nearest\|sharp` |
| `sdmc:/switch/esmeralda-nx/logs/<run>/` | `boot.log`, `frames.csv`, `stdout.log`, `stderr.log`, `crash.txt`; `replay/` for a replay (run log, screenshots, save) |

Pad: A, B, L, R, Plus = Start, Minus = Select, D-pad or left stick. ZR held
fast-forwards at 3× (`--ff-mult`). While fast-forwarding the host draws at
most one frame per display refresh, and the frames it will not draw skip
the PPU (`frame_skip_next_picture`).

Audio: the 65536 Hz mix is resampled linearly to audren's 48 kHz
(`platform/switch/nx_sound.c`).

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

Why G2's p99 fails in Ryujinx: a 1× frame's work is p50 8.7 ms and p99
15.6 ms, of which the PPU is about 7 ms (measured by wrapping
`ppu_render_line`; the game's own code is under 0.2 ms). The same build's
native x86-64 frame is about 1 ms, so the cost is Ryujinx's JIT on the
per-dot PPU code. Of the 210 frames over 17.5 ms, 61 had work over a frame;
the other 144 finished early and woke late from the sleep, which is the
host jitter the skeleton showed alone (p99 17.35–17.55 ms). Spinning the
last 2 ms of each wait made p95 exact but p99 worse (20.3 ms): the spinning
thread slowed the frame work. The OLED is not measured.
