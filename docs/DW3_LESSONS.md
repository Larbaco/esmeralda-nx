# What esmeralda-nx should take from dw3-switch

Goal: esmeralda-nx (native Switch port of pret/pokeemerald, plan in
`~/Jogos/esmeralda-nx/PLAN.md`) should reuse what the owner's
shipped DW3NX port (`<games-dir>/dw3-switch`, MIT, same owner) already
proved, and avoid what it had to undo.

All dw3 paths below are relative to `<games-dir>/dw3-switch`.
Labels: **[read]** = stated in the cited file; **[hw]** = measured on the
owner's OLED per the cited file; **[inf]** = my inference, not in dw3.
Read-only review: nothing was built or run.

---

## 0. The one-paragraph answer

dw3 never ran game code in a low 4 GiB window. It made the 32-bit game
64-clean by **rewriting the source** (literal sizes to `sizeof`, `u32`-held
pointers to `void *`, heap-address compares to offsets), enforced with
`-Werror=pointer-to-int-cast -Werror=int-to-pointer-cast -Werror=int-conversion`,
and relied on the saved data holding no pointers. Its OLED crash reports also
show that **hbl loads the NRO at a different address every run, often above
4 GiB**, while Ryubing loads it low at a fixed address. So dw3's experience
favors **P2 option A** (slot-relative 4-byte pointers, normal relocatable
build), and shows that a Ryujinx run cannot validate option B.

---

## 1. 64-bit pointers (PLAN P2, P3)

### What dw3 did [read]

| Hazard | dw3 fix | Source |
|---|---|---|
| Literal struct sizes (`createTask(.., 0x24)`, `HEAP.zero(&PAD, PAD_DATA_SIZE)`) | `sizeof(...)`, "match-neutral" so the PS1 build stays byte-identical | `docs/SURVEY.md` §5; `port/patches/0006-match-neutral-engine-sizeof-sizes.patch`, `0014-…`, `0015-…` |
| Pointer to/from int casts (~19 lines: `(u32)slot->data`, `(s32)table`) | stored as `void *` | `port/patches/0007-match-neutral-engine-pointer-casts.patch`, `0018-match-neutral-overlay-64bit-audit.patch` |
| Heap compared against a literal PS1 address (`0x8015C674`) | offset from host heap base | `port/patches/0019-PORT_HOST-field-file-cache-watermark.patch`, `docs/P3.1_64BIT_AUDIT.md` |
| `MemBlock` header 12 B on PS1, 24 B on AArch64; split size `size + 20` | recompute from `sizeof` | `docs/SURVEY.md` §5 |
| Fixed PS1 overlay addresses (`OVERLAY_VRAM 0x80082448`) | one static image, per-overlay symbol prefixing, restore `.data` / zero `.bss` on id change (no `dlopen` on libnx) | `docs/ARCHITECTURE.md` "Hard constraints", `tools/prefix_stage_obj.py`, `tools/rename_ovl_sections.py`, `port/overlays/` |
| PS1 heap 1.33 MB | 8 MiB host arena in BSS | `port/patches/0012-PORT_HOST-host-heap.patch`, `docs/P5.1_MEMORY.md` |
| Saves | none needed: "the saved part of `GameState` holds **no pointers**" | `docs/SURVEY.md` §5 |

Enforcement: an OBJECT target compiles every game TU with the three `-Werror`
cast flags: 432/432 objects (`docs/P3.1_64BIT_AUDIT.md` "Evidence").
Patch policy: build-copy only, pinned submodule, `Upstream-bound: yes|no`
header (`docs/PATCHES.md`, `tools/apply_patches.sh`).

### It did not catch everything [read]

`port/patches/0198-PORT_HOST-battle-wireframe-64bit-tag.patch` (patch number
198, long after the audit) fixed `(u_long)state.prim.ptr & 0xFFFFFF`: a mask,
not a cast, so `-Werror` saw nothing. The primitive at `0x555556ff5b20` became
`0x56ff5b20` and crashed on both PC and OLED, only in the rarely reached
Digivolve animation. Masks, shifts and `u32` arithmetic on addresses survive
the warning flags. [inf] For Emerald, grep pret for `& 0x[0-9A-F]{6,8}` and
`>> 24` near pointers, and for `SetWordTaskArg`/`GetWordTaskArg` (PLAN P3
already lists the 29 sites).

### Does an NRO get low memory? Evidence from real Horizon [hw]

dw3's crash reporter logs the main module's base (`svcQueryMemory` on its own
code, `platforms/switch/psyz_backend/nx_crash.c`). Bases seen:

| Run | Launcher | `module_base` | Below 4 GiB? | Source |
|---|---|---|---|---|
| OLED, US forced crash, 2026-10-23 | hbmenu | `0x366a60000` | **no** (~13.6 GiB) | `docs/P5.4_CRASH.md` lines 482-486 |
| OLED, EU forced crash, same night | hbmenu | `0x743f5000` | yes | same table |
| OLED, preview.26 real crash | Sphaira forwarder | pc `0x0000000b01b21ad0` | **no** (~44 GiB) | `docs/PREVIEW26_CRASH_RECORDS.md` lines 66-76 |
| OLED, preview.30-rc6 crash | hbmenu (nxlink) | creport base `0xb697c2000` | **no** | `docs/P5.4_CRASH.md` line 330 |
| Ryubing, simulated crash | emulator | `0x0000000008500000`, sp `0x08108cf0` | yes | `docs/P5.4_CRASH.md` lines 238-262 |

Reading:
- The hbl load address is randomized per run and lands above 4 GiB in 3 of 4
  hardware samples. Image-relative or BSS-resident data (where a statically
  linked port puts EWRAM/IWRAM arrays) has no stable 32-bit address. This is
  first-hand support for emerald-nx's [R] claim in `docs/PRIOR_ART.md` §7 q2.
- Ryubing put the image at `0x8500000`. [inf] An option-B prototype that
  "works in Ryujinx" proves nothing about the OLED. PLAN P2's verify step
  ("tested in Ryujinx and, with the owner's OK, on the OLED") must treat the
  OLED run as the only deciding one.
- `docs/P6.5_NRO_FORMAT.md` records Atmosphere 1.12 notes for FW 23 ("42-bit
  address space"). [inf] A larger space makes a low placement less likely, not
  more.
- dw3 never tried `svcMapMemory`/`virtmemFind*` to reserve a fixed low range,
  so dw3 has **no** evidence for or against B's explicit-mapping variant. It
  does have evidence of a hazard there: `svcMapMemory` leaves the source heap
  pages `Perm_None`/borrowed until unmapped, and hbl crashes (`0xD401`) when it
  reads that heap after the NRO exits (`docs/SPHAIRA_EXIT.md` "Most likely
  cause"). A B loader must unmap its window before `main` returns. [inf]

### Verdict for P2

dw3 favors **A**. Reasons: (1) the rewrite approach shipped; the PC sweep loads 238/238
stages on both regions and the OLED sweep passed 237 (`docs/P5.5_STAGE_SWEEP.md`); (2) hardware shows no
stable low placement; (3) the emulator hides the problem. B stays a spike, and
its only valid evidence is an OLED log line printing the mapped address
across several launches (hbmenu, Sphaira full app, forwarder), each also
exiting cleanly back to the loader.

---

## 2. Platform pieces to reuse (PLAN P4, P5, P6, P7, P8)

All Switch files are libnx-native, not SDL. dw3 picked native libnx over SDL3
because devkitPro ships no SDL3 package and SDL3-Switch had no GPU backend
(`docs/SWITCH_BACKEND.md` "Why native libnx"). SDL2 **is** in the image
(same doc, "Experiment A"), so esmeralda's SDL2-first plan is viable. [inf]

| Piece | dw3 path (lines) | Take | Notes |
|---|---|---|---|
| Applet lifecycle: HOME/exit drain per vsync, `appletLockExit` 15 s window, flush saves, focus/sleep | `platforms/switch/source/boot_main.c` (1239; the pump is ~L100-200), `docs/P5.3_HOME_QUIT.md` (event map table) | **adapt** | hbl NROs are `AppletType_LibraryApplet`: no `appletSetFocusHandlingMode`, sleep messages 25-29 not delivered; owner's sleep test logged **no** focus line [hw] (`docs/P5.3_HOME_QUIT.md` top). Count frames, not wall time, for RTC deltas [inf] |
| Clean exit: join and `threadClose` every worker, final heap probe, `svcExitProcess` safety net | `platforms/switch/psyz_backend/nx_exit.c` (133), `nx_exit.h` | **copy** | Required before P9 adds render threads |
| Logging: stderr (nxlink) + SD file as raw `FsFile` + `svcOutputDebugString`; 5-run rotation; 64-line ring for crash reports | `platforms/switch/psyz_backend/nx_log.c` (449), `nx_log_ring.h` (89) | **adapt** | Rotation is `dw3.log`..`dw3.4.log`, not per-run folders; PLAN P8 wants `logs/<run>/`. Keep the three sinks |
| nxlink at run time in the release NRO (`__nxlink_host`) | `docs/NXLINK_DEBUG.md` "One file, run-time detection" | **copy** | One NRO for players and for live logs |
| Crash report: `__libnx_exception_handler`, no malloc/stdio/locks, module base + FP backtrace + build-id + last log lines, re-raise `svcBreak` for creport, next-boot notice | `platforms/switch/psyz_backend/nx_crash.c` (1071), `nx_crash_fmt.h` (365), `nx_crash_notice.c` (190), `tools/symbolize_crash.py` (429) | **copy** (swap mode/stage fields for map/callback names) | Proven on OLED US+EU [hw] `docs/P5.4_CRASH.md` "Done when" |
| Save atomic write: tmp, fwrite, fflush, **fsync**, `remove(dest)`, rename; boot-time `recover_tmp`; fault injection `DW3_MEMCARD_FAULT_STEP=1..5` | `port/memcard/memcard_host.c` L451-620 (file is 2043) | **copy** the two functions | FAT/exFAT rejects rename-over-existing with EEXIST [hw] (`docs/P5.3_FLAT_SAVE.md` "OLED preview.13"). Fault steps give PLAN P7's kill-during-save test for free |
| Input: hid to console pad, stick dead zone 8192 | `platforms/switch/psyz_backend/nx_input.c` (229), `nx_stick.h` (71), headless `tools/pad_host_test.c` | **adapt** | GBA has 10 buttons; map positional (B=GBA A? owner choice) |
| Video: EGL/GLES, docked 1920x1080 / handheld 1280x720 via `appletGetOperationMode`, tear down EGL before `nwindowSetDimensions`, `eglSwapInterval(1)` | `platforms/switch/psyz_backend/nx_gpu.c` (1255; L75, L208-272), `docs/P4.2_VIDEO.md` | **adapt** | Only if not using SDL2 video |
| 16-bit upload: RGB555 halfwords into `R16UI`, shader expands | `platforms/switch/psyz_backend/nx_present16.h` (246), `docs/P6.22_FIELD_CPU.md` pass 4 | **adapt** | GBA BGR555 is the same idea; cut CPU present cost 40-60 % in Ryubing [read] |
| Output filter: nearest / bilinear / sharp bilinear, `usampler2D` fetch in shader | `platforms/switch/psyz_backend/nx_output_filter.h` (107), `docs/OUTPUT_FILTER.md` | **copy** | 240x160 to 720p is 4.5x, to 1080p 6.75x [inf]; sharp bilinear fixes the non-integer case |
| Audio: libnx audren thread, 4 x 1024-frame wavebufs, on core 1 | `platforms/switch/psyz_backend/nx_audio.c` (581), `docs/P4.3_AUDIO_HW.md` | **learn-only / fallback** | Plan says SDL2 first; reuse its health line format and the underrun definition |
| Kernel sync: Mutex + CondVar instead of `eventCreate` | `platforms/switch/psyz_backend/nx_os.c` (298), `docs/NX_KERNEL_SYNC_OBJECTS.md` | **copy the pattern** | `svcCreateEvent` hit `LimitReached 0x10801` at boot in the hbl process [hw] |
| Memory HUD / `mem dbg:` line, PC soak + LD_PRELOAD malloc audit | `platforms/switch/psyz_backend/nx_mem_budget.c` (204), `platforms/pc/src/mem_sampler.c`, `tools/memaudit/` | **adapt** | |
| Debug HUD (Minus+L+R) | `platforms/switch/psyz_backend/nx_debug_overlay.c` (443), `docs/DEBUG_OVERLAY.md` | adapt | |
| devkitA64 docker pinned by digest | `tools/dk.sh` (107), `tools/build_switch_game.sh` (349): `devkitpro/devkita64@sha256:1fc388c3…` | **copy** | AGENTS.md still says `:latest`; the scripts are pinned (doc drift) |
| NRO packaging: `nx_generate_nacp` + `nx_create_nro`, uncompressed NRO0 + ASET, no romfs; hbmenu version string max 15 chars | `platforms/switch/CMakeLists.txt` (540), `tools/dw3_nro_version.py` (418), `docs/P6.5_NRO_FORMAT.md` | **copy** | NSP was researched and dropped (`docs/NSP_PACKAGING.md`) |
| CI: docs-only skip job, ccache in Actions cache, shallow submodules, Switch build in the pinned image, release only via `workflow_dispatch`/tag with a "refusing to publish disc images" guard | `.github/workflows/ci.yml` (332), `.github/workflows/switch-release.yml` (144) | **adapt** | CI has no game data and runs no replay (AGENTS.md rule 13). Esmeralda's CI can't build pret assets without the ROM gate either [inf] |
| Build speed: ccache shared across worktrees, stamped incremental patch apply, `--changed` test selection | `docs/BUILD_SPEED.md`, `tools/get_ccache.sh`, `tools/dw3_ccache_env.sh`, `tools/cmake/dw3_ccache.cmake`, `tools/apply_patches.sh` (198) | **copy** | Switch rebuild 13 s to 1.0 s with warm ccache [read] |
| Doc link checker | `tools/check_doc_links.py` (92) | copy | |

---

## 3. Hardware abstraction (PLAN P4, P5, P6)

How dw3 stood in for the PS1 [read]:

- **Shim, don't reimplement** (AGENTS.md directive 1): PSY-Z provides
  libgpu/libgte/libsnd/libcd in C; dw3 wrote only the libnx backend
  (`gpu`, `input`, `audio`, `os`, `file`, `log`, `module`) under
  `platforms/switch/psyz_backend/`. Esmeralda has no PSY-Z equivalent for the
  GBA; its `platform/` is that layer. The split still transfers: portable
  machine core in one tree, a thin host per platform. [inf]
- **Main loop = VSync.** The game's `VSync(0)` maps to present plus
  `eglSwapInterval(1)`; the vsync callback (`Psyz_SetVSyncCb(dw3_nx_vsync_pump)`)
  services applet messages, logs `frame dt`, and runs replay hooks
  (`docs/P4.5_SD_SUITE.md` L47; `docs/P5.3_HOME_QUIT.md` "Where the loop and
  flush hooks live"). Timers (RCnt) existed but had zero callers. Maps directly
  to `VBlankIntrWait` as the frame boundary and the single place for host
  work. [inf]
- **CD → files.** Numeric file ids served from an extracted tree; CD pacing was
  removed except for movie streaming (`docs/STATIC_SD_LOAD.md`). GBA analogue:
  DMA and ROM reads need no pacing; only HBlank DMA and the sound FIFO are
  timed. [inf]
- **Audio is clock-driven, not frame-driven.** The mixer thread pulls samples
  (`nx_audio.c`); music tempo under turbo was moved to a wall-clock tick
  (`docs/P6.36_TURBO_MUSIC.md`). [inf] m4a renders one buffer per VBlank at
  59.73 Hz while the Switch panel runs 60 Hz: the host needs a small
  resampler or queue-depth control, or it drifts ~0.45 % (one underrun every
  few seconds).
- **CPU raster first, GPU only where measured.** Moving field triangles to a
  GLES mesh made field 60 → 41.8 Hz and added artifacts on the OLED; it was
  gated to battle only (`docs/P5.2_BATTLE_GPU.md`, "preview.9 OLED
  regression"). The software rasterizer was then made 4-5.4x faster with
  **0 differing pixels in 154 605 replay frames plus 6 M random ops**
  (`docs/P6.22_FIELD_CPU.md` "Result"). Model for PLAN P5/P9: a CPU scanline
  PPU, optimized under a pixel-exact replay gate.
- **Threads:** libnx `threadCreate` with an explicit core; mixer on core 1,
  helpers on core 2, game on its default core; fallback to `-2` if a core
  refuses (`nx_audio.c` L464-486, `docs/P6.22_FIELD_CPU.md` L161-165). PLAN P9's
  three-core line split should follow this, plus `nx_exit.c` cleanup.
- **No overclock** (AGENTS.md directive 7): preview.6 raised the CPU to
  1785 MHz and it was reverted (`docs/P5.2_BATTLE_GPU.md` "Stock clocks").

---

## 4. Verification (PLAN P4-P9)

| dw3 tool | What it does | Esmeralda use | Take |
|---|---|---|---|
| Replay runner `tools/replay/replay_tests.py` (1140), `port/replay/dw3_replay.c` (188), `docs/P6.15_REPLAY_TESTS.md` | `.rec` pad input keyed by game frame (`PadChkVsync` count), `shot <frame> <name>` checkpoints, Xvfb per scenario, crash/hang/memory verdicts apart from image diff, `--twice` determinism, `--changed` selection | Key on the VBlank count; checkpoint shots compared against **mGBA** instead of self-references | **adapt** (the parser and the runner structure) |
| Ryubing runner `tools/replay/ryubing.py` (490), `tools/replay_ryubing.sh` | Same `.rec` on the Switch build in Ryubing, judged on the guest log only (no pixel-stable output) | P8 smoke before the OLED | adapt |
| DuckStation pair harness `tools/compare_harness/` | Only 3 labeled pairs (title, field, battle); emulator speed forced via settings.ini | dw3's oracle was weak; mGBA-scripted is stronger | **learn-only** |
| Tolerance | 8/255 per channel, fail above 0.1 % pixels; two runs byte-identical (`docs/P6.15_REPLAY_TESTS.md` "Design") | PLAN P5 asks 0 px vs mGBA; keep 0 for the PPU, use tolerance only if a GPU filter is in the path | learn |
| Stage sweep `docs/P5.5_STAGE_SWEEP.md`, `tools/stage_sweep.py` (674) | In-game opt-in run that loads every stage and logs each; resumes after a crash; 238/238 | A warp-to-every-map sweep (pret has map ids and `SetWarpDestination`) [inf] | **adapt** |
| Frame time `platforms/switch/source/frame_dt.h` (35), `pace dbg:` line | Mean over 60 vsyncs | PLAN P9 wants p50/p95/p99: a 60-frame mean hides spikes [inf] | learn |
| Audio health line `docs/P4.3_AUDIO.md` "Audio health line" | underruns/min, queue depth, voices; first counter could not see underruns (`docs/P4.3_AUDIO_HW.md`) | Define the underrun signal first | adapt |
| Memory soak `tools/memaudit/soak.py`, `report.py`, `malloc_audit.c` | 2 h PC soak, slopes, per-frame alloc audit | P9 / long-play check | adapt |
| OLED test plan `docs/OLED_TEST_PLAN.md`, `tools/oled_open_rows.py` (98) | Ordered checklist, each row names the log line that proves it, PASSED/PARTIAL/NOT TESTED | P8/P9 | **copy the format** |

---

## 5. Process

- **AGENTS.md conventions** worth copying: docs updated in the same commit as
  the roadmap step; "trust code, fix docs"; vendor untouched, patches applied
  to a build copy with a pinned SHA (`docs/PATCHES.md`); evidence folder
  outside git; GUI tests under Xvfb, never the owner's session; crash
  evidence copied with a timestamp before rerunning (rules 3, 4, 9).
- **"Logs answer the test plan"** (AGENTS.md rule 12): every OLED row names the
  log line that proves it; features log decisions once per event, not per
  frame. This is what made remote OLED triage work.
- **Destructive test steps** need backup + guard log line + restore
  (rule 14). Directly relevant to save import from a cart.
- **Every deviation from the original game gets an Options row** (directive 8),
  with exemptions for crash/64-bit fixes and host plumbing. Esmeralda can
  adopt it for QoL later.
- **Phase-doc style:** `docs/P<phase>.<n>_<TOPIC>.md` with Status line on top,
  dated hardware sections ("OLED preview.N, date: what was seen, log lines"),
  "Out of scope", and history moved out of ROADMAP.md into the phase doc
  (e.g. `docs/P5.3_FLAT_SAVE.md`, `docs/P5.1_MEMORY.md`).
- **Release flow** (`docs/RELEASES.md`): SemVer tags, prereleases until the
  beta gate, one NRO plus the matching `.elf` zip for crash symbolization plus
  README; release workflow refuses to publish disc images.
- **Asset gating.** dw3 ships **code only**: first boot extracts the owner's
  BIN from the SD to `sdmc:/switch/dw3/<region>/`, checked by SHA-1
  (`docs/DISC_SETUP.md`, `docs/STATIC_SD_LOAD.md`, `port/cdfs/runtime_extract.c`).
  [inf] Esmeralda's default (assets built from pret's checked-in files, ROM
  sha1 checked at build) puts Nintendo assets inside the NRO. That is fine for
  the owner's own console, but under dw3's own rule (AGENTS.md directive 5,
  "never upload original game files") a public release would need the
  TMC-style extract-at-first-boot from the user's ROM. Decide before P8, not
  after.
- **Switch FTP**: Sphaira FTP on 5000, anonymous, PASV only (EPSV rejected),
  read-only; `curl --max-time 5 --ftp-pasv ftp://<ip>:5000/`
  (`docs/SWITCH_OLED_NETWORK.md`). Never probe TCP 28280 before `nxlink -s`
  (breaks NetLoader, `err=11`).

---

## 6. Mistakes and dead ends to avoid

1. **Trusting the emulator for memory layout and logs.** Ryubing loads the NRO
   at `0x8500000`; hardware randomizes it, often above 4 GiB (section 1).
   Ryubing's `sdmc:` mirror lags guest writes, so a log read while it runs
   looks like a hang; dw3 added `svcOutputDebugString` for that
   (`platforms/switch/psyz_backend/nx_log.c` header comment).
2. **Leaving threads unclosed at exit.** Finished-but-not-`threadClose`d
   threads leave their stacks `Perm_None`; hbl then crashes with `0xD401`
   loading the next NRO (Sphaira full app, relaunch). Took two preview cycles
   and a `svcExitProcess` safety net (`docs/SPHAIRA_EXIT.md`).
3. **Kernel events in an hbl process.** `eventCreate` failed with
   `LimitReached` at every boot and the code silently tolerated NULL
   (`docs/NX_KERNEL_SYNC_OBJECTS.md`). Use Mutex+CondVar; log every failed
   kernel object.
4. **POSIX rename on FAT.** Rename-over-existing returns EEXIST on the SD;
   the first in-game save after the fix shipped failed and locked the card for
   the session (`docs/P5.3_FLAT_SAVE.md` "OLED preview.13"). Remove dest, then
   rename, and recover `.tmp` at boot.
5. **Changing a resource limit changes behaviour elsewhere.** The heap went
   from 1.33 MB to 8 MiB, LRU eviction stopped firing, 64 cache slots filled
   after ~2 h, NULL slot, crash (`docs/P5.1_MEMORY.md` "File cache slots").
   [inf] Emerald's `gHeap` and fixed-size arrays will grow with 8-byte
   pointers; check every "full" path when resizing.
6. **Pointer masks escape the compiler.** `& 0xFFFFFF` on a pointer passed all
   `-Werror` cast flags and crashed 190 patches later (`0198`).
7. **Measurements that can't see the failure.** The first audio underrun
   counter could not observe a starved pass (`docs/P4.3_AUDIO_HW.md` "Why the
   current counter is not a measurement"); `frame dt` is a 60-frame mean.
8. **GPU path before measuring.** Mesh-for-everything halved field fps on the
   OLED (`docs/P5.2_BATTLE_GPU.md` preview.9). Overclocking was tried and
   reverted (preview.6).
9. **Assuming HOME/sleep messages arrive.** As a LibraryApplet, no focus line
   was logged through a real sleep [hw] (`docs/P5.3_HOME_QUIT.md`). Design
   RTC and timing so a missed sleep event is harmless.
10. **Doc drift.** AGENTS.md says `devkita64:latest`; `tools/dk.sh` pins a
    digest. dw3 needed a doc-link CI job and roadmap hygiene PRs to keep up.

---

## 7. Mapping onto PLAN.md

| esmeralda-nx phase | Take from dw3 (path) | Mode |
|---|---|---|
| P1 build skeleton | `tools/apply_patches.sh` + `docs/PATCHES.md` (pinned, build-copy patches); `-Werror` cast flags OBJECT target (`docs/P3.1_64BIT_AUDIT.md`); ccache scripts (`tools/get_ccache.sh`, `tools/dw3_ccache_env.sh`, `tools/cmake/dw3_ccache.cmake`); CI skeleton `.github/workflows/ci.yml` | copy / adapt |
| P2 pointer decision | OLED `module_base` evidence (`docs/P5.4_CRASH.md`, `docs/PREVIEW26_CRASH_RECORDS.md`); rewrite approach (`docs/SURVEY.md` §5); crash-reporter base print as the B probe (`nx_crash.c`) | learn |
| P3 data conversion | `0198` masking lesson; `-Werror` flags; "saves hold no pointers" check | learn |
| P4 machine core | VSync-pump-as-frame-boundary pattern (`boot_main.c`, `docs/P4.5_SD_SUITE.md`); `frame_dt.h`; `nx_os.c` Mutex/CondVar | adapt / learn |
| P5 PPU | CPU raster + pixel-exact replay gate (`docs/P6.22_FIELD_CPU.md`); replay runner (`tools/replay/`, `port/replay/dw3_replay.c`) | adapt |
| P6 audio | audren thread + health line + underrun definition (`nx_audio.c`, `docs/P4.3_AUDIO*.md`); wall-clock music under turbo (`docs/P6.36_TURBO_MUSIC.md`) | learn / fallback |
| P7 save + RTC | `atomic_write_file` + `recover_tmp` + fault steps (`port/memcard/memcard_host.c` L451-620); HOME flush within `appletLockExit` | copy |
| P8 Switch NRO | `tools/dk.sh` digest pin, `platforms/switch/CMakeLists.txt` NRO/NACP, `nx_log.c`, `nx_crash*.c` + `tools/symbolize_crash.py`, `nx_exit.c`, applet pump, `nx_output_filter.h`, `nx_present16.h`, run-time nxlink, `switch-release.yml`, `docs/OLED_TEST_PLAN.md` format, `tools/replay/ryubing.py` | copy / adapt |
| P9 Switch perf | thread-per-core pattern + exit cleanup; no overclock; `mem dbg`/soak tools; per-frame percentiles (not dw3's 60-frame mean) | adapt / learn |
