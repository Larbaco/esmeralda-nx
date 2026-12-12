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
| Pointer model | **A**: a normal relocatable NRO. Script bytecode keeps slot-relative 4-byte pointers, and C structs use real 8-byte pointers. `-Werror` on pointer/int casts holds this in place. | dw3's OLED crash reports put the NRO load base above 4 GiB in 3 of 4 launches, so a low-address layout (B) has no stable base. Ryujinx always loads low, so it cannot validate B (`docs/DW3_LESSONS.md` §1) |
| Assets | Built from pret's checked-in files, with the build gated on the owner's ROM sha1. Only private builds; nothing is published | Every Emerald port does this. A public release would contain Nintendo assets, so it would need dw3's model: ship code only and extract the assets from the user's ROM on first boot. That is the owner's call before any release |
| Saves | GBA flash layout, round-trips with mGBA and a cart | The owner can import a cart save |
| Oracle | mGBA running the user's ROM with the same scripted input | pret's build is byte-identical to that ROM |
| Host first | Linux x86-64 with SDL2, then a Switch NRO | Faster iteration. 64-bit problems appear on both |
| Audio out on Switch | SDL2 first, libnx audout only if measured latency or underruns demand it | Do less |

## PRs in landing order

```
P1 build skeleton ──► P3 data conversion ─────────────────────────────┐
                └──► P4 machine core (memory, IRQ, DMA, timers, BIOS) ┴─► P5 PPU ─► P6 audio ─► P7 save+RTC ─► P8 Switch NRO ─► P9 Switch perf
```

- P2 was dropped: dw3's device evidence settled the pointer model (option A, recorded in `docs/DECISIONS.md` during P1).
- P3 and P4 both branch after P1 and are independent of each other.
- P5 needs P3 (the game must reach the screens) and P4.
- P6 and P7 each need only P4 and P5's frame loop, so they can run in parallel after P5.
- P8 needs P5 through P7. P9 needs P8.

## P1. Build skeleton
- [ ] Depends on: nothing.
- [ ] Files: `CMakeLists.txt`, `cmake/`, `platform/include/` (GBA header shims), `tools/gen-pret.sh`, `tools/apply_patches.sh`, `patches/`, `docs/DECISIONS.md`.
- [ ] From dw3: the build-copy patch series (`tools/apply_patches.sh`, `docs/PATCHES.md`), the devkitA64 image pinned by digest (`tools/dk.sh`), ccache (`tools/get_ccache.sh`), and CI that skips docs-only changes.
- [ ] Change: CMake builds pret's host tools and generated headers, then compiles all 310 `src/*.c` for x86-64 with the shims and stubbed platform functions, and links. Game files compile with `-Werror=pointer-to-int-cast -Werror=int-to-pointer-cast -Werror=int-conversion`, as in dw3. pret changes are a patch series applied to a build copy.
- [ ] Result: a binary that links and exits at the first unimplemented platform call, naming it.
- [ ] Verify: 310/310 files compile (the build log is the evidence). The `-fsyntax-only` probe today fails 302/310 on missing GBA types and headers, so that is the baseline.

## P3. Data conversion (scripts, maps, battle and anim scripts)
- [ ] Depends on: P1.
- [ ] Files: `tools/convert-data/`, build rules, patches. pret stays untouched.
- [ ] Watch for: masks like `ptr & 0xFFFFFF` get past every `-Werror` flag (dw3 patch 0198). Grep for masked pointers separately. SaveBlock1 holds 64 object-event `script` pointers and the Enigma Berry descriptions, and these go through the save converter in P7.
- [ ] Change: a converter turns `data/*.s` and their macros into the chosen pointer model. Every reader site (~375 `ScriptReadWord`/`T*_READ_PTR`) and the 29 `SetWordTaskArg`/`GetWordTaskArg` sites move to one accessor.
- [ ] Result: game data links natively.
- [ ] Verify: a walker visits every script entry point and checks that each pointer lands on an opcode boundary. Its opcode streams must match the ROM's (ROM-gated test).

## P4. Machine core
- [ ] Depends on: P1.
- [ ] Files: `platform/memory.c`, `irq.c`, `dma.c`, `timers.c`, `bios.c`, `main_loop.c`.
- [ ] From dw3: the vsync callback is the frame boundary and the only place host work runs (`platforms/switch/source/boot_main.c`). Use Mutex+CondVar, not kernel events (`nx_os.c`, `docs/NX_KERNEL_SYNC_OBJECTS.md`).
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
- [ ] From dw3: the frame-keyed replay runner (`tools/replay/replay_tests.py`, `port/replay/dw3_replay.c`), keyed on the VBlank count. Also the CPU rasterizer tuning under a pixel-exact gate (`docs/P6.22_FIELD_CPU.md`).
- [ ] Verify: a scripted-input run captures frames and compares them with mGBA. Pass: 0 differing pixels on a checkpoint set (intro, title, Birch intro, Littleroot, first battle, start menu, bag). Every mismatch gets a cropped diff image.

## P6. Audio
- [ ] Depends on: P4, P5.
- [ ] Files: `platform/audio/` (m4a mixer in C, four PSG channels).
- [ ] Change: translate pret's `m4a_1.s` to C, write PSG from GBATEK, run the timer/DMA FIFO path, and output through SDL2.
- [ ] From dw3: the libnx audren thread and its one-line health log, plus an underrun counter that can actually see an underrun (`nx_audio.c`, `docs/P4.3_AUDIO_HW.md`). m4a renders at 59.73 Hz against a 60 Hz panel, so the host needs rate control.
- [ ] Result: music and SFX match.
- [ ] Verify: a WAV dump of the title theme and one battle compared with mGBA's (sample-aligned RMS, threshold set from mGBA run-to-run noise).

## P7. Save and RTC
- [ ] Depends on: P4.
- [ ] Files: `platform/flash.c`, `platform/rtc.c`.
- [ ] Copy from dw3: `atomic_write_file` and `recover_tmp` with fault-injection steps 1–5 (`port/memcard/memcard_host.c`). On the SD card, rename over an existing file fails with EEXIST, so remove first, then rename (`docs/P5.3_FLAT_SAVE.md`).
- [ ] Change:
  - 128 KiB flash with sector semantics, written atomically (temp file, fsync, rename);
  - the `SiiRtc*` API backed by the host clock plus a saved offset.
- [ ] Result: save, reload and berry growth work.
- [ ] Verify: a save made here loads in mGBA, and the other way round. Kill the process during a save, and the previous save must survive.

## P8. Switch NRO
- [ ] Depends on: P5, P6, P7.
- [ ] Files: `platform/switch/`, `cmake/switch.cmake`.
- [ ] Copy from dw3:
  - logging (`nx_log.c`: nxlink, an SD file and `svcOutputDebugString`);
  - crash reports that print the load base (`nx_crash*.c`, `tools/symbolize_crash.py`);
  - exit cleanup (`nx_exit.c`: every thread `threadClose`d, or hbl crashes with 0xD401 on the next launch);
  - output filters (`nx_output_filter.h`, `nx_present16.h`);
  - NRO/NACP rules and `switch-release.yml`;
  - the row format of `docs/OLED_TEST_PLAN.md`;
  - the Ryubing runner (`tools/replay/ryubing.py`). Ryubing's `sdmc:` mirror lags guest writes, so a log read mid-run can look like a hang.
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
- [ ] From dw3: one libnx thread per core with an explicit core id. Never overclock (tried in preview.6 and reverted). Measure on the device before moving rendering to the GPU, because in dw3 that halved field fps on the OLED. Use per-frame percentiles, not 60-frame means. Check every "full" path when the heap grows; in dw3 an 8 MiB heap disabled cache eviction.
- [ ] Change: only what the device measurements call for. Candidates: split the 160 lines across the three app cores (with libnx threads, not `std::thread`), and SIMD for the mixer.
- [ ] Verify:
  - the PERF build runs 1800 frames uncapped, with frame time p50/p95/p99 per stage;
  - pass: p99 < 16.7 ms handheld and docked;
  - baseline: the first P8 PERF run.

## Not proven yet
- The single-core scanline renderer's speed on the A57. The Minish Cap port measured about 43 fps, so P9 may be needed.
- Link cable, wireless, e-Reader and the Berry Fix program are out of scope.
