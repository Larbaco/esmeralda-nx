# What esmeralda-nx takes from dw3-switch

esmeralda-nx reuses what the owner's shipped DW3NX port (`<games-dir>/dw3-switch`,
MIT, same owner, copying allowed) already proved, and avoids what it had to undo.
All dw3 paths below are relative to that repo. **[read]** = stated in the cited
file; **[hw]** = measured on the owner's OLED per the cited file; **[inf]** =
inference, not in dw3.

## 0. In one paragraph

dw3 never ran game code in a low 4 GiB window. It made the 32-bit game 64-clean by
**rewriting the source** (literal sizes to `sizeof`, `u32`-held pointers to `void *`,
heap-address compares to offsets), enforced with `-Werror=pointer-to-int-cast
-Werror=int-to-pointer-cast -Werror=int-conversion`, and relied on the saved data
holding no pointers. Its OLED crash reports also show that **hbl loads the NRO at a
different address every run, often above 4 GiB**, while Ryubing loads it low at a fixed
address. That is why esmeralda-nx is a normal relocatable NRO with slot-relative
bytecode pointers (`docs/DECISIONS.md`, D1).

## 1. 64-bit pointers

dw3's fixes [read]: literal struct sizes became `sizeof` (`docs/SURVEY.md` §5,
`port/patches/0006`, `0014`, `0015`, "match-neutral" so the PS1 build stays byte
identical); pointer casts (`(u32)slot->data`) became `void *` (`0007`, `0018`); a heap
compared against a PS1 address became an offset from the host heap base (`0019`,
`docs/P3.1_64BIT_AUDIT.md`); the PS1 heap of 1.33 MB became an 8 MiB host arena
(`0012`, `docs/P5.1_MEMORY.md`). An OBJECT target compiles every game file with the three
`-Werror` flags (432/432 objects); esmeralda-nx does the same.

**The flags did not catch everything** [read]. `port/patches/0198` fixed
`(u_long)state.prim.ptr & 0xFFFFFF`: a mask, not a cast, so `-Werror` saw nothing. A
primitive at `0x555556ff5b20` became `0x56ff5b20` and crashed on both PC and OLED,
only in the rarely reached Digivolve animation. Masks, shifts and `u32` arithmetic on
addresses survive the warning flags. For Emerald, grep pret for `& 0x[0-9A-F]{6,8}`
and `>> 24` near pointers, and for `SetWordTaskArg`/`GetWordTaskArg` (D3 in
`docs/DECISIONS.md` packs those).

**Does an NRO get low memory? No stable answer on real Horizon** [hw]. dw3's crash
reporter logs the main module's base (`platforms/switch/psyz_backend/nx_crash.c`):

| Run | Launcher | `module_base` | Below 4 GiB? | Source |
|---|---|---|---|---|
| OLED, US forced crash, 2026-10-23 | hbmenu | `0x366a60000` | **no** (~13.6 GiB) | `docs/P5.4_CRASH.md` |
| OLED, EU forced crash, same night | hbmenu | `0x743f5000` | yes | same |
| OLED, preview.26 real crash | Sphaira forwarder | pc `0x0000000b01b21ad0` | **no** (~44 GiB) | `docs/PREVIEW26_CRASH_RECORDS.md` |
| OLED, preview.30-rc6 crash | hbmenu (nxlink) | creport base `0xb697c2000` | **no** | `docs/P5.4_CRASH.md` |
| Ryubing, simulated crash | emulator | `0x0000000008500000` | yes | `docs/P5.4_CRASH.md` |

The hbl load address is randomized per run and lands above 4 GiB in 3 of 4 hardware
samples, and Ryujinx always loads low, so a Ryujinx run proves nothing about a
low-address layout. dw3 never tried `svcMapMemory`/`virtmemFind*` to reserve a fixed
low range, but it did record the hazard: `svcMapMemory` leaves the source heap pages
`Perm_None`/borrowed until unmapped, and hbl crashes (`0xD401`) when it reads that heap
after the NRO exits (`docs/SPHAIRA_EXIT.md`).

## 2. Platform pieces taken or worth taking

All Switch files are libnx-native, not SDL (devkitPro ships no SDL3 and SDL3-Switch had
no GPU backend, `docs/SWITCH_BACKEND.md`). SDL2 is in the image, and esmeralda-nx uses
it for video and libnx audren for audio.

| Piece | dw3 path | State here |
|---|---|---|
| Applet lifecycle: HOME/exit drain per vsync, `appletLockExit` window, flush saves, focus/sleep | `platforms/switch/source/boot_main.c`, `docs/P5.3_HOME_QUIT.md` | adapted (`nx_host.c`). hbl NROs are `AppletType_LibraryApplet`: no `appletSetFocusHandlingMode`, sleep messages not delivered; the owner's sleep test logged no focus line [hw]. Count frames, not wall time, for RTC deltas |
| Clean exit: join and `threadClose` every worker, final heap probe | `platforms/switch/psyz_backend/nx_exit.c` | copied in spirit (`nx_host_shutdown`) |
| Logging: stderr (nxlink) + SD file + `svcOutputDebugString`; ring of the last lines for crash reports | `nx_log.c`, `nx_log_ring.h` | adapted: per-run folders instead of dw3's rotation |
| Crash report: `__libnx_exception_handler`, no malloc/stdio/locks, module base + FP backtrace, re-raise `svcBreak` for creport | `nx_crash.c`, `nx_crash_fmt.h`, `tools/symbolize_crash.py` | adapted (`nx_crash.c`, `tools/symbolize-crash.sh`); proven on OLED US+EU in dw3 [hw] |
| Save atomic write: tmp, fwrite, fflush, **fsync**, `remove(dest)`, rename; boot-time `recover_tmp`; fault injection steps 1-5 | `port/memcard/memcard_host.c` | adapted (`host_file_replace`); FAT/exFAT rejects rename-over-existing with EEXIST [hw] (`docs/P5.3_FLAT_SAVE.md`) |
| Per-user saves | `docs/PER_USER_SAVES.md`, `user_switch.c`, `user_saves.c` | adapted (`nx_profile.c`) |
| Output filter: nearest / bilinear / sharp bilinear | `nx_output_filter.h`, `docs/OUTPUT_FILTER.md` | the sharp filter, in SDL (`docs/NX_GAME.md`) |
| Audio: libnx audren thread, 4 wavebufs, underrun counter that can see an underrun | `nx_audio.c`, `docs/P4.3_AUDIO_HW.md` | adapted (`nx_audio.c`) |
| Kernel sync: Mutex + CondVar instead of `eventCreate` | `nx_os.c`, `docs/NX_KERNEL_SYNC_OBJECTS.md` | `svcCreateEvent` hit `LimitReached 0x10801` at boot in the hbl process [hw]: use Mutex + CondVar and log every failed kernel object |
| devkitA64 docker pinned by digest | `tools/dk.sh`, `tools/build_switch_game.sh` | copied (`tools/dk.sh`) |
| NRO packaging: NACP + NRO, uncompressed, no romfs; hbmenu version string max 15 chars | `platforms/switch/CMakeLists.txt`, `docs/P6.5_NRO_FORMAT.md` | copied |
| Patch policy: build-copy only, pinned submodule, an `Upstream-bound: yes|no` header | `docs/PATCHES.md`, `tools/apply_patches.sh` | copied (`docs/PATCHES.md`, `tools/apply_patches.sh`) |
| CI: docs-only skip job, ccache, Switch build in the pinned image, release only via tag with a "refusing to publish disc images" guard | `.github/workflows/ci.yml`, `switch-release.yml` | adapted (`nx.yml`, `release.yml`, `docs/RELEASES.md`) |
| Replay runner keyed on the frame, checkpoint shots, `--twice` determinism | `tools/replay/replay_tests.py`, `port/replay/dw3_replay.c` | adapted (`platform/replay.c`, `tests/route/`); the oracle here is mGBA, not self-references |
| OLED test plan: every row names the log line that proves it | `docs/OLED_TEST_PLAN.md` | the format of the owner's checklists |

## 3. Design lessons

- **Main loop = VSync.** dw3's `VSync(0)` maps to present plus the swap; its vsync
  callback services applet messages and runs the replay hooks. Here `VBlankIntrWait` is
  the frame boundary and the single place for host work.
- **Audio is clock-driven, not frame-driven.** m4a renders one buffer per V-Blank at
  59.73 Hz while the Switch panel runs 60 Hz, so the host needs rate control or it drifts
  about 0.45% (an underrun every few seconds).
- **CPU raster first, GPU only where measured.** Moving field triangles to a GLES mesh
  made dw3's field 60 -> 41.8 Hz on the OLED; the software rasterizer was then made
  4-5.4× faster with 0 differing pixels in 154,605 replay frames
  (`docs/P6.22_FIELD_CPU.md`). The PPU here is a CPU scanline renderer optimized under a
  pixel-exact gate.
- **Threads:** libnx `threadCreate` with an explicit core; fall back to `-2` if a core
  refuses. **No overclock**: dw3's preview.6 raised the CPU and reverted it.
- **Logs answer the test plan.** Every OLED row names the log line that proves it;
  features log decisions once per event, not per frame.
- **Destructive test steps** need a backup, a guard log line and a restore.
- **Every deviation from the original game gets an Options row**, with exemptions for
  crash fixes and host plumbing (the QOL page does this).
- **Asset gating.** dw3 ships code only and reads the owner's disc image at run time.
  esmeralda-nx does the same with the ROM (`docs/DISTRIBUTION.md`).
- **Switch FTP:** Sphaira FTP on 5000, anonymous, PASV only (EPSV rejected), read-only:
  `curl --max-time 5 --ftp-pasv ftp://<ip>:5000/` (`docs/SWITCH_OLED_NETWORK.md`). Never
  probe TCP 28280 before `nxlink -s` (it breaks NetLoader, `err=11`).

## 4. Mistakes and dead ends to avoid

1. **Trusting the emulator for memory layout and logs.** Ryubing loads the NRO at
   `0x8500000`; hardware randomizes it. Ryubing's `sdmc:` mirror lags guest writes, so a
   log read while it runs looks like a hang; dw3 added `svcOutputDebugString` for that.
2. **Leaving threads unclosed at exit.** Finished-but-not-`threadClose`d threads leave
   their stacks `Perm_None`; hbl then crashes with `0xD401` loading the next NRO. It took
   dw3 two preview cycles and a `svcExitProcess` safety net (`docs/SPHAIRA_EXIT.md`).
3. **Kernel events in an hbl process.** `eventCreate` failed with `LimitReached` at every
   boot and the code silently tolerated NULL. Use Mutex + CondVar.
4. **POSIX rename on FAT.** Rename-over-existing returns EEXIST on the SD; the first save
   after the fix shipped failed and locked the card for the session. Remove the
   destination, then rename, and recover `.tmp` at boot.
5. **Changing a resource limit changes behaviour elsewhere.** dw3's heap went from 1.33 MB
   to 8 MiB, LRU eviction stopped firing, 64 cache slots filled after about 2 h, a NULL
   slot crashed. Emerald's `gHeap` and fixed-size arrays grow with 8-byte pointers: check
   every "full" path when resizing.
6. **Pointer masks escape the compiler** (section 1).
7. **Measurements that can't see the failure.** The first audio underrun counter could not
   observe a starved pass; a 60-frame mean of frame time hides spikes. Use per-frame
   percentiles.
8. **A GPU path before measuring.** Mesh-for-everything halved field fps on the OLED.
9. **Assuming HOME/sleep messages arrive.** As a LibraryApplet, no focus line was logged
   through a real sleep. Design RTC and timing so a missed sleep event is harmless.
10. **Doc drift.** dw3's AGENTS.md said `devkita64:latest` while `tools/dk.sh` pinned a
    digest; it needed a doc-link CI job to keep up.
