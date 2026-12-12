# Prior art: native (non-emulated) ports of pret GBA decomps, aimed at a Switch Emerald port

Goal: a private, ROM-gated (sha1 f3ae0881...) native Nintendo Switch port of Pokémon Emerald built from pret/pokeemerald C, compiled for aarch64 with devkitA64 + SDL2. This file collects what already exists so the plan reuses ideas instead of rediscovering them.

Research date: 2026-12-12. Labels:
- **[V]** verified. I read the source file, doc, or page myself (shallow clones under `prior-art/src_*` and `prior-art/full_*`, or `gh api` metadata).
- **[R]** reported. Secondhand: a project's claim about itself or another project, a search snippet, or a news article. Not checked against code.
- **[I]** inferred. My own conclusion from verified facts.

"Last push" is the GitHub `pushed_at` date. License is the repo license file as read.

---

## 1. Ranked projects (most reusable approach for our target first)

"Reusable" weighs three things: (a) whether the approach fits aarch64 PIE on Horizon, (b) how well it is documented, (c) whether its license lets us copy code. Every row is ranked on its approach. Only rows marked *copyable* allow taking code.

| # | Project | Last push | License | Platforms | Bitness / pointer strategy | Why it ranks here |
|---|---|---|---|---|---|---|
| 1 | [uehlbran/pokeemerald-expansion-native](https://github.com/uehlbran/pokeemerald-expansion-native) | 2026-11-30 | **MIT, scoped** to `platform/`, tests, docs, build glue [V] | Linux, Windows (x86, 32 and 64) [V] | 64-bit. GBA regions mapped at their real addresses, executable linked at 0x40000000 (non-PIE). Struct pointers in data widened to 8 bytes (19,208 words); bytecode pointers kept 4-byte absolute (41,946 words). A relocation check enforces the split [V] | The only permissively licensed platform layer, written clean-room from GBATEK, and it has the best write-ups (`docs/RESEARCH.md`, `docs/DECISIONS.md`, 3,321 lines). Pure modules such as BIOS, PSG, DMA, timers, RTC and the flash container are *copyable*. Its fixed-address memory model does not carry to Switch [I] |
| 2 | pokeemerald-native ("vanilla"). Original fuddlesworth/pokeemerald-native returns 404; surviving copy at [alanb2305/pokeemerald-native@vanilla](https://github.com/alanb2305/pokeemerald-native/tree/vanilla) | 2026-09-27 | none [V] | Windows, Linux, macOS incl. arm64 via `tools/elf2macho` [V] | 64-bit by default. `ptrvalue`/`ptr_align` macros emit `.quad` [V]. **SaveBlock1 converter keeps the GBA save layout** (`src/save.c` `#ifdef VER_64BIT`) [V] | Closest to our build model: vanilla pret, single thread, 64-bit, GBA-compatible saves, `longjmp` soft reset, Python headless harness with per-frame hashes [V]/[R]. Ideas only |
| 3 | [OWCramer/pokeemerald-64bit](https://github.com/OWCramer/pokeemerald-64bit) | 2026-08-16 | none [V] | macOS arm64 (clang, SDL3), Linux, Android, iOS in progress [V] | **Self-relative 4-byte bytecode pointers** (`target - slot`). Works in a normal PIE with no fixed base and no post-link patcher. Struct pointers in data become real `.quad` [V] | Only documented scheme that fits a PIE NRO on aarch64 [I]. `PORTING.md` and `docs/POINTER_MIGRATION.md` list the 64-bit pitfalls [V]. Ideas only |
| 4 | [brunocastro-trindade/PokeEme](https://github.com/brunocastro-trindade/PokeEme) | 2026-10-12 | none [V] | Linux, **Switch NRO** (release `switch-v1.0`) [V]/[R] | Kurausukun 64-bit lineage (`VER_64BIT`, `.quad`) built with `aarch64-none-elf-` and `-fPIE -mtp=soft`, data in RomFS [V] | Shows that pret C plus 64-bit `ptrvalue` data builds as a devkitA64 NRO [V]. Whether it runs well is unverified [R]. Ideas only |
| 5 | [eonlynx/emerald-nx](https://github.com/eonlynx/emerald-nx) (fork of ZallaxDev/emerald-3ds) | 2026-11-30 | **CC BY-NC-SA 4.0** port code (via Emerald 3DS) [V]/[R] | **Switch** [V]. Plan says it "runs on hardware" [R] | Keeps **32-bit pointers**. A two-stage NRO loader reserves a low gap (128 MiB to 2 GiB), maps the game NRO there with `svcMapProcessCodeMemory`, and gives it a low heap and stack. Only `R_AARCH64_ABS32` relocations in `.gamedata` are allowed [V] | A working Switch answer to the 32-bit problem, plus solid Horizon notes (audout feeder, applet lifecycle, dock mode, packaging) [V]. Copying requires NC-SA. The release notes say emulators without `svcMapProcessCodeMemory` won't boot it [R] |
| 6 | [HayatoG/tmc@switch-port](https://github.com/HayatoG/tmc/tree/switch-port), Minish Cap; base [999sian/tmc](https://github.com/999sian/tmc) "Project Picori" | 2026-07-03 / 2026-10-20 | none / **GPL-3.0** [V] | **Switch NRO** (libnx, switch-sdl2), PC [V] | 64-bit. GBA memory as arrays with a `gba_MemPtr(u32)` address translator. **ROM loaded at runtime** from the user's `baserom.gba`, packed ROM pointers resolved via `Port_ReadPackedRomPtr` [V] | The closest *ROM-gated* model, and the only shipped decomp-on-Switch with a measured perf write-up [V]. GPL, so ideas only |
| 7 | [Kurausukun/pokeemerald@pc_port](https://github.com/Kurausukun/pokeemerald/tree/pc_port) (NTx86 maintains it, mirror at [NTx86/pokeemerald-sdl2pc](https://github.com/NTx86/pokeemerald-sdl2pc)) | 2026-11-26 (branch head 2026-08-22) [V] | none [V] | Windows, Linux (32/64) [V] | 64-bit added Aug 2026: `ptrvalue` → `.quad`, `ScriptReadPointer` reads 8 bytes, **`SECRET_BASES_COUNT` cut from 20 to 10 on 64-bit** so SaveBlock1 still fits flash. That breaks save compatibility [V] | The 2021 root of almost every Emerald port [R via uehlbran]. Contains code adapted from VBA-M, NanoBoyAdvance and mGBA (comments in source) [V]. Ideas and bug list only |
| 8 | [Pokemon-PC/pokeemerald-pc](https://github.com/Pokemon-PC/pokeemerald-pc), [pokeruby-pc](https://github.com/Pokemon-PC/pokeruby-pc) | 2026-12-08 / 12-09 | none [V] | Windows, Linux x86-64 [V] | Low fixed image base 0x10000000, no ASLR, GBA RAM reserved at real addresses. Clang `__ptr32 __uptr` (`-fms-extensions`) keeps 32-bit pointer fields in asm-shared structs [V] | Fresh, clean-structured HAL (`src/platform_pc/*`): `m4a_1.s` transcribed routine by routine to C, a 59-check `ctest` autotest, timers emulated [V]. `__ptr32` is an x86 MS extension and is unusable on aarch64 [I]. Ideas only |
| 9 | [sonsegajp/PokeRecomp](https://github.com/sonsegajp/PokeRecomp) (FireRed, Emerald) | 2026-10-14 | none [V] | Windows i686 [V] | 32-bit only. Data `.s` assembled by the **real ARM assembler**, then `tools/elf2x86.py` rewrites the objects as i686 (same bytes, relocations converted). Game runs on a fiber, C mixer at 48 kHz [V] | The ELF-to-ELF data conversion trick is worth knowing for an aarch64 data path [I]. Ideas only |
| 10 | [SAT-R/sa2](https://github.com/SAT-R/sa2) (Sonic Advance 1/2) | 2026-11-17 | none. Bundled gbagfx is MIT, `gpsp_renderer.cc` is GPL-2+ [V] | SDL 64-bit Linux/macOS/Windows, PS2, PSP [V] | 64-bit SDL port maintained inside the decomp repo [V] | Shows an in-repo multi-target port. Its audio/CGB code comes from Kurausukun's branch "with permission" (a private grant, not a license) [V] |
| 11 | [gradenGnostic/pokeemerald-multiplatform](https://github.com/gradenGnostic/pokeemerald-multiplatform) → [HctrRB/pokeemerald-vita-3ds](https://github.com/HctrRB/pokeemerald-vita-3ds), [ZallaxDev/emerald-3ds](https://github.com/ZallaxDev/emerald-3ds), [marcoscodas/bravely-emerald](https://github.com/marcoscodas/bravely-emerald) | 2026-08 to 12 | MIT **scoped to the fork's own modifications only**. Emerald 3DS is CC BY-NC-SA [V] | Windows, Linux 32-bit, Android ARMv7, Vita, 3DS [V]/[R] | 32-bit only ("The game data contains 32-bit pointers") [V] | Shows that 32-bit-only lineages need a 32-bit target or a low-mapping loader. Code provenance is mixed, so do not copy [I] |
| 12 | pokefirered-native variants (xinpw8, mistermc556-create, capituloextra2026-del) | 2026-03 to 12 | not checked | PC [R] | not checked | Listed for completeness only [R] |

No pret GBA decomp other than Emerald, FRLG, R/S, TMC and SA1/2 turned up with a native port. Pinball R/S and others were searched without results [V for the search, R for the absence].

---

## 2. Existing Switch homebrew of these decomp ports (task 2)

| Project | Game | Pointer model on Switch | Notes |
|---|---|---|---|
| eonlynx/emerald-nx | Emerald | 32-bit, two-stage low-mapping loader | v0.5.0-switch. Audout feeder, applet lifecycle, per-frame dock check, `emerald3ds.pak` data. CC BY-NC-SA [V]. Hardware status is self-reported [R] |
| brunocastro-trindade/PokeEme | Emerald | 64-bit `.quad` data, `-fPIE` | `make switch`, data in RomFS, save at `sdmc:/switch/pokeemerald/` [V]. Runtime quality unknown [R] |
| HayatoG/tmc switch-port | Minish Cap | 64-bit, address-translated GBA memory, ROM at runtime | Real-hardware perf numbers and pitfalls, see §4 [V] |
| "Alek's Ultimate NX Edition" | Minish Cap | unknown | GameBrew listing only [R] |

None of them is the owner's design (64-bit, PIE, ROM-gated, own code), so a gap exists [I].

---

## 3. What we can adopt, per hardware subsystem

Every Emerald port shares one base [R, uehlbran RESEARCH.md; spot-checked V in Kurausukun]:
- `crt0.s`, `m4a_1.s`, `libgcnmultiboot.s` and `rom_header.s` are not built.
- Hardware memory is C arrays.
- BIOS SWIs become C functions linked in place of `libagbsyscall`.
- A scanline renderer runs once per frame.
- `data/*.s` is assembled with the host assembler after a sed pass.
- Flash is a 128 KiB image.
- The RTC is replaced at the `SiiRtc*` API.

### Memory map and pointers (the hard part)
- **Facts in pret [V]:**
  - `SetWordTaskArg` splits a u32 across two s16 task `data[]` slots (12 files use this or the halfword helpers).
  - `struct ObjectEventTemplate.script` (×64) and `Berry2.description1/2` (inside `EnigmaBerry`) are pointers that live in **SaveBlock1**, which is written raw to flash.
  - Bytecode (event, battle, AI, contest, anim and song scripts) embeds `.4byte` pointers and is walked with hardcoded strides.
  - `m4a.c` has `asm("swi 0x2A")` and `script.c` has `asm("svc 2")`.
- **Options seen:**
  1. 32-bit target (`-m32`). Not available on aarch64/devkitA64 [I].
  2. Keep 4-byte absolute pointers with everything below 4 GiB: a low image base (Pokemon-PC, uehlbran on x86, non-PIE) or a low-mapping loader on Switch (emerald-nx).
  3. 8-byte `.quad` everywhere, with strides rewritten (Kurausukun, PokeEme). uehlbran counts ~42k bytecode words that must stay 4 bytes, and OWCramer counts ~300 stride sites [V].
  4. **Self-relative 4-byte bytecode pointers plus 8-byte struct pointers** (OWCramer). PIE-safe and needs no loader tricks [V].
- **Recommendation [I]:** option 4 for bytecode, 8-byte for struct-typed data, and an explicit SaveBlock1 converter as in pokeemerald-native and uehlbran, so `.sav` stays GBA/mGBA-compatible. Task `data[]` pointer splits need a handle table or anchor-relative encoding. OWCramer keeps a `gScriptBase` anchor (`PTR_REBASE32`) for those [V].
- **Pitfalls to encode as build checks [V, OWCramer PORTING.md / uehlbran DECISIONS.md]:**
  - Widen only symbolic pointers. A blanket `.4byte`→`.quad` corrupted `MapLayout` width/height.
  - Assert the emitted size of every struct a macro produces. Voicegroup bases used GBA `sizeof(ToneData)`, and two `_voice_square` macros were half-size.
  - When two structs alias, compare field offsets, not just sizes (`SoundInfo` vs `SoundMixerState`).
  - ARM `.align N` means 2^N. On x86 it is a byte count, so use `.p2align`.
  - The 8-byte `INTR_VECTOR` store overruns IWRAM.
  - `RecordedBattleSave` has a `u64` that x86-64 aligns to 8.
  - Test width with `__SIZEOF_POINTER__ == 8`, not `UINTPTR_MAX`.
  - A relocation check at link time should fail if any must-widen symbol has a 4-byte relocation.

### Video (PPU)
- **Universal approach:** a per-scanline software renderer runs once per frame. Between lines it fires VCount and HBlank IRQs and HBlank DMA, from `gIntrTable` [V in Kurausukun `gba_easy_draw.c`]. Emerald uses only modes 0 and 1 [R uehlbran]. That covers text BGs, one affine BG, 128 OBJ, windows, blending and mosaic.
- Kurausukun has two renderers, "easy" and "fast" (936 and 2,717 lines), both "heavily borrowed from NanoboyAdvance" (GPL-3) [V].
- Known shared bugs [R uehlbran]: WIN1 reads WIN0's registers, and the blend coefficient is not clamped to 16.
- **Adopt:** write our own scanline renderer from GBATEK in the uehlbran style, with pure-function unit tests (tile and map decode, affine stepping, window masks, blend). uehlbran's MIT renderer (`platform/ppu.c`, `ppu_bg.c`, `ppu_obj.c`, `ppu_window.c`, `ppu_blend.c`) is *copyable* with attribution [V tree + license scope].
- **Switch perf warning [V, TMC PERF_DOSSIER]:** a single-threaded software PPU on one Cortex-A57 reached only ~43-44 fps for TMC. The fix there is parallelizing the 160 lines across the 3 application cores. Their `std::thread` was unreliable on devkitA64, so they used a libnx `threadCreate` work-stealing loop. Design the renderer as "snapshot IO per line, then render lines independently" from day one [I].

### Audio (m4a / MP2K)
- `m4a.c` is C already. The ARM `SoundMainRAM` mixer and the `MPlayMain`/`ply_*` sequencer live in `m4a_1.s` [V].
- Kurausukun-lineage ports replaced it with `sound_mixer.c` + `music_player.c` + `cgb_audio.c` (Pokemon-PC calls the provenance undocumented) [V/R].
- Pokemon-PC transcribed `m4a_1.s` to C routine by routine (`sound_pc.c`), including DPCM cries and the 8-bit overflow behaviour, and synthesized the 4 PSG channels from NR10-NR52 [V doc].
- uehlbran's plan: translate pret's own `m4a_1.s` (same status as game code), pin layouts with static asserts against `m4a_internal.h`, and output on a 65536 Hz grid with `SDL_QueueAudio` and no callback thread [V doc].
- uehlbran ships that translation as `platform/m4a/` (sequencer, mixer, note, commands) with a `difftest/` harness against a C reference [V tree]. It is MIT-scoped, but it translates Nintendo's `m4a_1.s`, so the grant covers only their expression [I].
- **Adopt:** our own C translation of `m4a_1.s` (or uehlbran's `platform/m4a/` with attribution), a PSG written from GBATEK, a WAV-dump knob for ground truth (OWCramer `EMERALD_DUMP_WAV`), and an mGBA A/B comparison.
- Pitfalls: PSG aliasing and the sweep-overflow write-back (OWCramer) [V]. Sanitize NaN samples (multiplatform) [V README].
- On Switch, emerald-nx feeds libnx audout directly from its own thread. TMC uses the SDL2 audio callback [V].

### DMA / interrupts / main loop
- In every port DMA is routed through a function by modifying `DmaSet` in `include/gba/macro.h`. Immediate DMA runs at once, HBlank DMA per line, VBlank DMA at VBlank [V/R].
- **Main loop:** `VBlankIntrWait()` is the frame boundary. It renders lines 0-159, runs IRQ handlers, mixes audio, presents, polls input and paces, and `REG_VCOUNT` is left at 160 or 161 so `SetGpuReg` writes through [V Kurausukun `sdl2.c`/`main.c`, V uehlbran doc].
- Single thread (pokeemerald-native, uehlbran) beats the two-thread semaphore design (multiplatform), which has data races and busy-spins [R uehlbran].
- PokeRecomp runs the game on a fiber [V doc].
- Pokemon-PC found that `REG_VCOUNT` and timers polled in loops need advancing, so it emulates timers [V doc].
- uehlbran runs timers per frame (280,896 cycles). That fixes the trainer-ID seed, which reads `REG_TMxCNT_L`, and gives a real IE/IF/IME controller [V doc]. It paces at 59.7275 Hz where the others use 60 Hz [V doc].
- **Adopt:** single-threaded game loop with the PPU fanned out inside `VBlankIntrWait`, an interrupt controller that honours IME/IE/IF, frame-granular timers, and `SoftReset` via `longjmp`, never `exit()`.

### BIOS SWIs (libagbsyscall)
- Needed: CpuSet, CpuFastSet, LZ77UnComp{Wram,Vram}, RLUnComp{Wram,Vram}, HuffUnComp, BitUnPack, BgAffineSet, ObjAffineSet, ArcTan, ArcTan2, Sqrt, Div, DivArm, Mod, RegisterRamReset, SoftReset, VBlankIntrWait, IntrWait, Halt, MidiKey2Freq, MultiBoot (stub) [V uehlbran list].
- Kurausukun `bios.c` is "based on VBA-M" (GPL-2+), with ArcTan "taken from mGBA" (MPL-2.0) [V].
- **Bug [V]:** `RLUnCompWram`/`RLUnCompVram` take `const u32 *src` and do `src++` per byte, advancing 4 bytes each time.
- uehlbran has clean-room BIOS modules (`platform/bios_*.c`) under MIT, unit-tested at boundaries. These are *copyable* [V tree, license].
- **Adopt:** write from GBATEK, or copy uehlbran's with attribution. For tests, use real `.lz` blobs from the ROM (Pokemon-PC does this) [V doc].

### Save (flash)
- All ports replace the flash driver at the `FlashSetupInfo` table level with a 128 KiB image [V].
- **Bug [V]:** `EraseFlashSector_DUMMY` uses `u8 clearBuffer[0x1000] = { 0xFF }`, so only the first byte is 0xFF and the rest erase to 0. uehlbran says two of three ports carry this [R].
- **Adopt:** erase to 0xFF, write a temp file, fsync, rename, check size and sector footers on load, and persist every write path (`TryWriteSpecialSaveSector`, link saves) [V uehlbran doc].
- On 64-bit, add the SaveBlock1 GBA-layout converter (pokeemerald-native `src/save.c`, about 300 lines) so `.sav` files move between mGBA, cart and port [V].
- Do not follow Kurausukun's `SECRET_BASES_COUNT` 10 shortcut [V].
- TMC on Switch writes to `sdmc:/switch/tmc/` [V]. Atomic rename on the FAT SD card needs a test [I].

### RTC
- All ports replace `siirtc.c` at the API level (`SiiRtcGetDateTime` → host `localtime`) [V Kurausukun].
- Pokemon-PC keeps a persisted offset in `save.rtc`, BCD. uehlbran models S-3511A register semantics and unit-tests rollover [V doc].
- **Adopt:** an API-level replacement with a persisted offset. On Switch use `time()`/libnx time services [I].

### Assets and the data build
- Every Emerald port builds assets from pret's checked-in PNG/JSON/MIDI, so **no ROM is needed** [V].
- TMC (Picori and the Switch port) instead reads assets from the user's ROM at first run and caches them, pre-baked into RomFS for Switch because on-device extraction is slow and single-threaded [V].
- Host assembling of `data/*.s` [V]:
  - `@` comments must be stripped.
  - `.align` means 2^N on ARM.
  - `.word` is 2 bytes on x86 gas, so use `.int` or `.4byte`.
  - Clang's integrated assembler cannot evaluate `.if label == .`, so use GNU as. devkitA64 ships GNU as [I].
  - On Mach-O there is a whole catalogue of `;` and macro-nesting traps (OWCramer).

---

## 4. Known pitfall write-ups (task 3)

There are no blog posts. The useful write-ups live in the port repos [V for each read]:
- **uehlbran `docs/RESEARCH.md`** compares the three reference ports and lists their shared bugs. **`docs/DECISIONS.md`** gives the measured 64-bit inventory: 61,154 address words, of which 19,208 widen and 41,946 stay 4 bytes. Only SaveBlock1 changes layout, by two members (templates 24→28 bytes, Enigma Berry 52→64).
- **OWCramer `PORTING.md` and `docs/POINTER_MIGRATION.md`** cover struct-size probes, alias offsets, the clang-vs-GNU-as catalogue, the audio layout bugs, PSG aliasing, and a present-without-draw black flicker.
- **Pokemon-PC `PORTING_ROADMAP.md`** (French) covers `struct ListMenu` placed on `gTasks[].data` (48 bytes > 32 on 64-bit), seven pointers loaded via `(u32*)&ptr`, `Clear64byte(mplayInfo)` with a hardcoded size, and `librfu` offsets.
- **TMC `platforms/switch/PERF_DOSSIER.md`, `README.md`, `DEVELOPMENT.md`** (Switch):
  - Needs Application-mode memory. Launch by holding R or via a forwarder, not the album applet.
  - `std::thread` is unreliable on devkitA64.
  - The single-core PPU gives ~43 fps.
  - Eden/yuzu crash on the Mesa shaders switch-sdl2 emits, while Ryujinx and hardware work.
  - devkitPro ships only SDL2 (they shim SDL3).
  - Log unbuffered to the SD so the log survives a freeze.
- **emerald-nx `switch_port/SWITCH_PORT_PLAN.md`, `FINAL_AUDIT_*.md`** [V; Horizon claims R]:
  - hbloader maps an NRO at a random address in the alias-code region, possibly above 4 GiB.
  - The low-mapping loader works.
  - Covers the audout feeder, `appletGetOperationMode()` per frame for dock and handheld, and `appletMainLoop`/focus handling.
- **pret upstream:** UB is tracked under `UBFIX`, and PR #2328 (open) marks genuine-UB bugs [V search]. There are no 64-bit discussions in pret issues [V search].

---

## 5. pret's own "modern" build and what it implies (task 4)

All [V] against `third_party/pokeemerald` @ `c2dcc629f`:
- `MODERN=0` (default) uses `agbcc` with `-std=gnu89` and `-nostdinc`, plus `COMPARE` against the sha1. `make modern` (`MODERN=1`) uses `arm-none-eabi-gcc` with `ld_script_modern.ld` (EWRAM 0x2000000 256K, IWRAM 0x3000000 32K, ROM 0x8000000 32M).
- `include/config.h`: `MODERN` or `BUGFIX` turns on `UBFIX`. There are about 143 `MODERN`/`UBFIX`/`BUGFIX` guards in `src` and `include`.
- **There are no `NONMATCHING` blocks left in `src`** (grep count 0). The decomp is fully C apart from four `.s` files: `crt0.s`, `m4a_1.s`, `libgcnmultiboot.s`, `rom_header.s`. Inline asm remains in `m4a.c` (`swi 0x2A`), `script.c` (`svc 2`), `libisagbprn.c`, `multiboot.c` and `librfu_intr.c`.
- Implication [I]:
  - Build natively from the **MODERN + UBFIX** configuration (as every port does with `-DMODERN=1 -DUBFIX -DNONMATCHING`).
  - Replace exactly the four `.s` files plus the five inline-asm sites.
  - Keep `make modern`/`make compare` working as an oracle ROM. uehlbran's CI checks the GBA ROM stays unchanged and enforces that every edit sits under one guard macro listed in `UPSTREAM_MODIFICATIONS.md` [V doc].
  - `ld_script_modern.ld` places `ewram_data` at 0x2000000. Natively this becomes either a fixed mapping (x86 only) or plain arrays with address translation (TMC). Anything that range-checks against `EWRAM_START`/`ROM_START` (`malloc.c` location encoding, `field_name_box.c`, per uehlbran's open question [R]) needs a guarded edit.

---

## 6. License constraints for reuse

Rule: own implementation. Copy only from permissive sources, with attribution.

| Source | Status | Can we copy? |
|---|---|---|
| pret/pokeemerald | no license. Game code and assets are © Nintendo/Creatures/GF [V] | It is the game itself, used under the owner's ROM gate. Not "copying from a port" |
| uehlbran platform layer (`platform/`: ppu*, psg*, m4a/, dma, interrupt, timer, rtc*, flash, save_convert, bios_*) | **MIT (scoped)**, written clean-room from GBATEK [V] | **Yes**, with the MIT notice. Check each file is inside the scope list |
| gbagfx (in sa2 `include/platform/ext/gbagfx`) | MIT, © YamaArashi [V] | Yes (LZ/RL host-side helpers) |
| pokeemerald-multiplatform, HctrRB Vita | MIT covers **only the fork's own modifications** and excludes upstream and the Kurausukun base [V] | Practically no. Per-line provenance is unknowable |
| Kurausukun/NTx86 pc_port, pokeemerald-native, OWCramer, PokeEme, Pokemon-PC, PokeRecomp, SAT-R sa2 | no license [V] | **No.** Ideas only |
| Kurausukun BIOS (VBA-M GPL-2+, mGBA MPL-2.0) and renderer (NanoBoyAdvance GPL-3) | carries the upstream copyleft [V comments] | No |
| Emerald 3DS, emerald-nx | CC BY-NC-SA 4.0 [V/R] | No (NC-SA would bind our code) |
| Project Picori (999sian/tmc), agbplay | GPL-3.0, LGPL-3.0 [V] | No |
| VirtuaPPU / VirtuaAPU | no license [V] | No |
| SAT-R `gpsp_renderer.cc` | GPL-2+ [V] | No |

---

## 7. Open questions for the plan

1. **Pointer scheme on Horizon.** Is a PIE NRO with self-relative bytecode (OWCramer) enough, or should we keep 32-bit absolutes behind an emerald-nx-style low loader? The first needs no special SVCs and runs on Ryujinx. The second avoids touching about 300 stride sites. A spike should settle it [I].
2. **Address space claims.** Can an NRO reserve fixed low VA such as 0x02000000 so we could mirror GBA regions as uehlbran does? emerald-nx says hbloader's NRO placement is random and only a 128 MiB-2 GiB gap was usable [R]. Needs a `minprobe`-style test on the owner's Switch (<switch-ip>).
3. **What does ROM-gating mean?** (a) a sha1 check only, with assets built from pret's checked-in files (all Emerald ports), or (b) assets extracted from the user's ROM at first run or build time (TMC model). (b) keeps Nintendo assets out of anything we ship [I].
4. **Save interop.** Must `.sav` files round-trip with mGBA and a real cart? If yes, build the SaveBlock1 converter and test it both ways from the start.
5. **Renderer threading.** Plan for 3-core line-parallel rendering from day one, given TMC's 43 fps single-core figure on A57 [V].
6. **Audio backend.** SDL2 queue on Switch, or a direct libnx audout feeder (emerald-nx)? Measure latency and CPU.
7. **Repo placement.** EmeraldRecomp's CLAUDE.md forbids decomp C entering that repo. The new port must live in its own private repo, not under `EmeraldRecomp/` [V CLAUDE.md].
8. **Upstream sync policy.** Use a single guard macro plus an `UPSTREAM_MODIFICATIONS.md` ledger with a CI check that the GBA ROM still matches (uehlbran's model), or fork freely?

---

## Sources

Repos inspected (clones in this directory; `gh api` for metadata):
- https://github.com/uehlbran/pokeemerald-expansion-native (`docs/RESEARCH.md`, `docs/DECISIONS.md`, `CREDITS.md`, `LICENSE`)
- https://github.com/alanb2305/pokeemerald-native/tree/vanilla (`src/save.c`, `INSTALL_PC.md`, `tools/elf2macho`). Original https://github.com/fuddlesworth/pokeemerald-native returns 404.
- https://github.com/OWCramer/pokeemerald-64bit (`PORTING.md`, `docs/POINTER_MIGRATION.md`, `include/global.fieldmap.h`)
- https://github.com/brunocastro-trindade/PokeEme (`Makefile`, `hd2d/scripts/build-switch.sh`)
- https://github.com/eonlynx/emerald-nx (`switch_port/SWITCH_PORT_PLAN.md`, `FINAL_AUDIT_2026-11-25.md`) and its release page https://github.com/eonlynx/emerald-nx/releases/tag/v0.5.0-switch
- https://github.com/HayatoG/tmc/tree/switch-port (`platforms/switch/*.md`, `port/port_gba_mem.h`, `port/port_rom.h`, `.gitmodules`) and https://github.com/999sian/tmc (LICENSE)
- https://github.com/Kurausukun/pokeemerald/tree/pc_port (`src/platform/*`, `asm/macros/bit_width.inc`, `include/global.h`, `src/agb_flash_dummy.c`, `src/siirtc.c`, `src/script.c`, `Makefile`, `INSTALL_PC.md`) and https://github.com/NTx86/pokeemerald-sdl2pc
- https://github.com/Pokemon-PC/pokeemerald-pc (`CMakeLists.txt`, `PORTING_ROADMAP.md`) and https://github.com/Pokemon-PC/pokeruby-pc
- https://github.com/sonsegajp/PokeRecomp (`docs/DESIGN.md`)
- https://github.com/SAT-R/sa2 (`README.md`, `src/platform/**`, gbagfx LICENSE, `gpsp_renderer.cc` header)
- https://github.com/gradenGnostic/pokeemerald-multiplatform (README, LICENSE), https://github.com/HctrRB/pokeemerald-vita-3ds (LICENSE, NOTICE.md), https://github.com/ZallaxDev/emerald-3ds, https://github.com/marcoscodas/bravely-emerald
- https://github.com/ipatix/agbplay, https://github.com/MatheoVignaud/VirtuaPPU, https://github.com/MatheoVignaud/VirtuaAPU (license metadata)
- Local pret checkout `third_party/pokeemerald` @ c2dcc629f (`Makefile`, `ld_script_modern.ld`, `include/config.h`, `include/global*.h`, `src/task.c`, `src/save.c`)

Search and news (reported only):
- https://gbatemp.net/posts/10883415/ (multi-platform Emerald port thread; fetch returned 403)
- https://www.gamebrew.org/wiki/The_Legend_of_Zelda:_The_Minish_Cap_-_Alek%27s_Ultimate_NX_Edition
- https://www.timeextension.com/news/2026/05/zelda-minish-cap-gets-natively-ported-to-pc
- https://androidauthority.com/zelda-minish-cap-pc-port-3663482/
