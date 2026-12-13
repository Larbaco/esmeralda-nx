# Goal and run log

Owner's goal (2026-12-12): playable in Ryujinx up to the first gym, at 60 fps,
with widescreen, saves compatible with GBA emulators, and fast-forward.

## Exit predicate

Every item is checked on the Switch NRO running in Ryujinx (Ryubing build at
`<games-dir>/emuladores/Ryubing/build/Ryujinx`, isolated root), unless
the item says otherwise.

| # | Item | Pass when |
|---|---|---|
| G1 | Playable to the first gym | An input replay starts a New Game and wins the Rustboro Gym battle against Roxanne. The run logs map ids along the way and `FLAG_BADGE01_GET` set at the end. Checkpoint screenshots: intro, Littleroot, first battle, Oldale, Petalburg, Petalburg Woods, Rustboro, the gym, the badge. |
| G2 | 60 fps | At 1×, a 2-minute overworld plus battle segment averages ≥ 59.5 game fps, with p99 frame time ≤ 17.5 ms, from the in-game frame log. |
| G3 | Widescreen | The overworld draws 16:9 (≥ 284×160), with real map tiles and NPCs in the side margins. Screenshots show no garbage columns while walking in all four directions. Screens that can't be widened are pillarboxed. |
| G4 | GBA-emulator saves | A `.sav` written by esmeralda-nx continues in mGBA running the owner's ROM: the same continue-screen facts (name, badges, time, location). An mGBA-written `.sav` continues in esmeralda-nx. |
| G5 | Fast-forward | A hotkey runs the game at ≥ 2× (measured ≥ 119 game fps) while held or toggled, and the frame log shows it. |

## Iterations

| # | Change | Predicate moved? | Evidence |
|---|---|---|---|
| 1 | P1 native host build (patches 0001–0008, uehlbran platform modules); boots to title and plays New Game → Littleroot house with sound | G1 started | `docs/evidence/p1/`; 118/118 intro + 33/33 title frames pixel-identical to mGBA |
| 2 | GBA↔native save layout converter generated from DWARF (merged from `save-layout`) | G4 tool ready, not wired | `tools/save-layout/test.sh`: 174,587 field checks; two retail saves round-trip |
| 3 | mGBA 0.10.5 headless scripted runner, real saves collected (outside the repo, `~/.cache/esmeralda-nx/`) | oracle for G4 | `~/.cache/esmeralda-nx/verify/` |
| 4 | Switch skeleton NRO (nx_host.h, audren audio, logs, crash base, clean exit) + Ryujinx runner + frame-stats (merged from `nx-skeleton`) | G2/G5 tooling ready | `docs/evidence/nx-skeleton/`: 59.728 fps handheld/docked, p99 17.35/17.55 ms; FF 179 fps (3.00×) |
| 5 | Saves through the generated converter (patch 0005, `platform/save_seam.c`), RamScript CRC (0010), FAT-safe atomic save file with crash recovery, `--rtc-fixed` | G4 on the Linux host: both real emulator saves continue natively with the CONTINUE box pixel-identical to mGBA; a native in-game save and a native new game continue in mGBA; continue-and-save changes the same bytes as mGBA, also with time-based events at 2027-01-01; a kill mid-flush keeps a whole save. Not yet on the Switch NRO in Ryujinx | `tools/check-saves.sh` (29 checks), `docs/evidence/g4/` |
| 6 | The game as a Switch NRO (`tools/build-nx.sh`, `platform/switch/nx_game.c`, `nx_sound.c`): boots in Ryujinx, pad input, audren audio, saves to `sdmc:/switch/esmeralda-nx/`; fast-forward skips the PPU on frames it will not show; RTC offset file FAT-safe | G5 met in Ryujinx: 179.18 fps (3.00×) handheld and docked. G2 not met in Ryujinx: 59.68 / 59.64 fps, p99 18.55 / 18.73 ms (PPU ~7 ms per frame under the JIT; 144 of 210 late frames are sleep wake-ups). Scripted new game → Littleroot → in-game save → CONTINUE works on the NRO; no battle in the segment yet | `docs/NX_GAME.md`, `docs/evidence/nx-game/` |
| 7 | G1 on the native Linux x86-64 build: input replay driver (`--replay`, `platform/replay.h`), route `tests/route/first-gym.replay`, pret patches 0030-0034 for the native crashes and hang the route hit | G1 passes on the host build: New Game to `FLAG_BADGE01_GET` and the Stone Badge message, 191029 frames, two runs from a clean start log the same lines and draw the same screenshots (`tests/route/run.sh --twice`, 240 s of wall time each). Not yet run on the NRO in Ryujinx. | `docs/evidence/g1/` (run log with every map change and battle, 12 checkpoint screenshots) |
| 8 | 284x160 frames: field margins from a 64-tile BG ring (patch 0020), field sprites culled 22 dots further out (0021), every other screen pillarboxed | G3 on the host: 2396/2396 frames' center 240 columns equal `--narrow`, margins equal a full redraw from the map grid with no undrawn cell, 29/29 width changes on a black frame, NPCs in both margins. Not yet checked in Ryujinx (needs the NRO). Cost 0.23 ms per wide frame on the host (PPU +18%) | `tools/evidence/g3.sh`, `docs/evidence/g3/`, `docs/WIDESCREEN.md` |
| 9 | Every screen a player reaches before the first gym: `tests/route/menus.replay` (`run.sh --menus`) opens and closes the start menu's entries (Pokédex entry with area, cry and size; party with summary pages, switch, give and take; bag pockets and a Potion; trainer card both sides; save; every option; exit), both PCs (deposit, withdraw, a summary from the box, item storage), the Oldale Mart (buy, sell), the nurse, the profile man's easy chat, a wild battle (bag and a Poké Ball catch, a nickname, a party switch, run), trainer battles, a sign, a berry tree and its tag, the wall map and clock. Patches 0060–0064; `tools/scan-vblank-loops.py` and `tools/scan-freed-screen-state.py` list the two hazard classes | On the host: the party menu no longer hangs (0060, the shared set-up-loop wait, 17 loops guarded); nicknaming a catch (0061), moving the box cursor (0062) and leaving the box (0063) no longer crash; every Pokémon Center no longer writes through a pointer half-overwritten by a link group (0064, a crash in one run of six). The menus replay passes twice with the same log and screenshots (86405 frames); the first-gym route still logs the same lines as `docs/evidence/g1/run.log`; `tools/check-saves.sh` 0 failed. Not yet run on the NRO in Ryujinx | `docs/evidence/menus/` (run log, 65 screenshots) |
