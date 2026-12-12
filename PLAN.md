# esmeralda-nx plan

Goal: Pokémon Emerald runs natively on the Switch OLED at full speed (59.73 fps,
1×), with sound, saves and RTC. The code is compiled from pret/pokeemerald C
for aarch64, and the platform layer is our own.

What changes compared with EmeraldRecomp: there is no translated ARM code, no
per-instruction cycle accounting, and no dispatch. The game's C calls our
`platform/` layer, which stands in for the GBA hardware: memory, interrupts,
DMA, the PPU, audio, BIOS calls, flash and RTC.

## Decisions taken (owner can override)

| Question | Default | Why |
|---|---|---|
| Pointer model | Settled by the P2 prototype: slot-relative 4-byte script pointers vs a low-address loader | Prior art has both. Only a run on Horizon can settle it (see `docs/PRIOR_ART.md` §7) |
| Assets | Built from pret's checked-in files, with the build gated on the owner's ROM sha1 | This is what every Emerald port does. Extracting assets from the ROM can come later |
| Saves | GBA flash layout, round-trips with mGBA and a cart | The owner can import a cart save |
| Oracle | mGBA running the user's ROM with the same scripted input | pret's build is byte-identical to that ROM |
| Host first | Linux x86-64 with SDL2, then a Switch NRO | Faster iteration. 64-bit problems appear on both |
| Audio out on Switch | SDL2 first, libnx audout only if measured latency or underruns demand it | Do less |

## PRs in landing order

```
P1 build skeleton ──► P2 pointer prototype ──► P3 data conversion ──┐
                └──► P4 machine core (memory, IRQ, DMA, timers, BIOS) ┴─► P5 PPU ─► P6 audio ─► P7 save+RTC ─► P8 Switch NRO ─► P9 Switch perf
```

- P2 and P4 both branch after P1 and are independent of each other.
- P5 needs P3 (the game must reach the screens) and P4.
- P6 and P7 each need only P4 and P5's frame loop, so they can run in parallel after P5.
- P8 needs P5 through P7. P9 needs P8.

## P1. Build skeleton
- [ ] Depends on: nothing.
- [ ] Files: `CMakeLists.txt`, `cmake/`, `platform/include/` (GBA header shims), `tools/gen-pret.sh`.
- [ ] Change: CMake builds pret's host tools and generated headers, then compiles all 310 `src/*.c` for x86-64 with the shims and stubbed platform functions, and links.
- [ ] Result: a binary that links and exits at the first unimplemented platform call, naming it.
- [ ] Verify: 310/310 files compile (the build log is the evidence). The `-fsyntax-only` probe today fails 302/310 on missing GBA types and headers, so that is the baseline.

## P2. Pointer-model prototype (decision PR)
- [ ] Depends on: P1.
- [ ] Files: `docs/DECISIONS.md`, `proto/pointers/` (throwaway).
- [ ] Change: build two prototypes of the event-script reader on one map (Littleroot):
  - A: slot-relative 4-byte pointers, a normal relocatable build;
  - B: a fixed low-address load.
- [ ] Result: a written decision with measurements.
- [ ] Verify:
  - both prototypes walk every script reachable from that map to the same opcodes the ROM has;
  - B's low mapping is tested in Ryujinx and, with the owner's OK, on the OLED (a read-only FTP log).

## P3. Data conversion (scripts, maps, battle and anim scripts)
- [ ] Depends on: P2.
- [ ] Files: `tools/convert-data/`, build rules. pret stays untouched.
- [ ] Change: a converter turns `data/*.s` and their macros into the chosen pointer model. Every reader site (~375 `ScriptReadWord`/`T*_READ_PTR`) and the 29 `SetWordTaskArg`/`GetWordTaskArg` sites move to one accessor.
- [ ] Result: game data links natively.
- [ ] Verify: a walker visits every script entry point and checks that each pointer lands on an opcode boundary. Its opcode streams must match the ROM's (ROM-gated test).

## P4. Machine core
- [ ] Depends on: P1.
- [ ] Files: `platform/memory.c`, `irq.c`, `dma.c`, `timers.c`, `bios.c`, `main_loop.c`.
- [ ] Change:
  - EWRAM, IWRAM, VRAM, OAM, palette and IO as host arrays behind the `REG_*` shims;
  - IME/IE/IF and VBlank/HBlank/VCount interrupts;
  - immediate, HBlank and VBlank DMA;
  - timers;
  - the 15 BIOS calls written from GBATEK, or copied from uehlbran's MIT version with attribution;
  - `VBlankIntrWait` as the frame boundary, and `SoftReset` via `longjmp`.
- [ ] Result: the game runs headless to the title screen.
- [ ] Verify:
  - unit tests for each BIOS call against mGBA outputs (LZ77, RL, CpuSet, Div, ArcTan2, affine sets);
  - check the known RL source-advance bug and the 0xFF flash-erase bug;
  - VRAM, OAM and palette dumps at frames 300, 600 and 1200 equal mGBA's for a no-input run.

## P5. PPU
- [ ] Depends on: P3, P4.
- [ ] Files: `platform/ppu/`.
- [ ] Change:
  - a scanline renderer for modes 0, 1 and 2 (Emerald uses 0 and 1, and 2 is cheap): text and affine BGs, OBJ (affine and OBJ window), windows, blending and mosaic;
  - HBlank callbacks and HBlank DMA run between lines;
  - SDL2 presents.
- [ ] Result: the intro, title, new game, overworld, battle and menus look right.
- [ ] Verify: a scripted-input run captures frames and compares them with mGBA. Pass: 0 differing pixels on a checkpoint set (intro, title, Birch intro, Littleroot, first battle, start menu, bag). Every mismatch gets a cropped diff image.

## P6. Audio
- [ ] Depends on: P4, P5.
- [ ] Files: `platform/audio/` (m4a mixer in C, four PSG channels).
- [ ] Change: translate pret's `m4a_1.s` to C, write PSG from GBATEK, run the timer/DMA FIFO path, and output through SDL2.
- [ ] Result: music and SFX match.
- [ ] Verify: a WAV dump of the title theme and one battle compared with mGBA's (sample-aligned RMS, threshold set from mGBA run-to-run noise).

## P7. Save and RTC
- [ ] Depends on: P4.
- [ ] Files: `platform/flash.c`, `platform/rtc.c`.
- [ ] Change:
  - 128 KiB flash with sector semantics, written atomically (temp file, fsync, rename);
  - the `SiiRtc*` API backed by the host clock plus a saved offset.
- [ ] Result: save, reload and berry growth work.
- [ ] Verify: a save made here loads in mGBA, and the other way round. Kill the process during a save, and the previous save must survive.

## P8. Switch NRO
- [ ] Depends on: P5, P6, P7.
- [ ] Files: `platform/switch/`, `cmake/switch.cmake`.
- [ ] Change:
  - devkitA64 build (pinned docker image);
  - the libnx applet lifecycle (HOME, sleep, exit);
  - handheld and dock sizes;
  - a filter choice;
  - logs to `sdmc:/switch/esmeralda-nx/logs/<run>/`.
- [ ] Result: boots on the OLED.
- [ ] Verify: Ryujinx first, then the OLED with the owner's OK, logs collected over read-only FTP.

## P9. Switch performance
- [ ] Depends on: P8.
- [ ] Change: only what the device measurements call for. Candidates: split the 160 lines across the three app cores (with libnx threads, not `std::thread`), and SIMD for the mixer.
- [ ] Verify:
  - the PERF build runs 1800 frames uncapped, with frame time p50/p95/p99 per stage;
  - pass: p99 < 16.7 ms handheld and docked;
  - baseline: the first P8 PERF run.

## Not proven yet
- Whether an NRO can map game data below 4 GiB on the owner's firmware (P2-B). The prior art has it only secondhand.
- The single-core scanline renderer's speed on the A57. The Minish Cap port measured about 43 fps, so P9 may be needed.
- Link cable, wireless, e-Reader and the Berry Fix program are out of scope.
