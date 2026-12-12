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
| 1 | Saves through the generated converter (patch 0005, `platform/save_seam.c`), RamScript CRC (0010), FAT-safe atomic save file with crash recovery, `--rtc-fixed` | G4 on the Linux host: both real emulator saves continue natively with the CONTINUE box pixel-identical to mGBA; a native in-game save and a native new game continue in mGBA; continue-and-save changes the same bytes as mGBA, also with time-based events at 2027-01-01; a kill mid-flush keeps a whole save. Not yet on the Switch NRO in Ryujinx | `tools/check-saves.sh` (29 checks), `docs/evidence/g4/` |
