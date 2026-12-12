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
| w2-widescreen | 284x160 frames: field margins from a 64-tile BG ring (patch 0020), field sprites culled 22 dots further out (0021), every other screen pillarboxed; the Slice battle transition's crash fixed (0022) | G3 on the host: 2396/2396 frames' center 240 columns equal `--narrow`, margins equal a full redraw from the map grid with no undrawn cell, 29/29 width changes on a black frame, NPCs in both margins. Not yet checked in Ryujinx (needs the NRO). Cost 0.23 ms per wide frame on the host (PPU +18%) | `tools/evidence/g3.sh`, `docs/evidence/g3/`, `docs/WIDESCREEN.md` |
