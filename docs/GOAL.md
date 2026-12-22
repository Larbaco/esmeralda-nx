# Goals and pass criteria

The owner's goal (2026-12-12): playable in Ryujinx up to the first gym, at 60
fps, with widescreen, saves compatible with GBA emulators, and fast-forward.
It grew with G6 (performance, 2026-12-13) and G7 (battles in widescreen,
2026-12-14). All seven are met. `docs/NEXT.md`, "The gates before a merge", says which
gates run on every merge and which only for a change that can cost speed.

Every item is checked on the Switch NRO running in Ryujinx (the Ryubing build,
an isolated root, `tools/ryu-run.sh`), unless the item says otherwise.

| # | Item | Pass when | Gate |
|---|---|---|---|
| G1 | Playable to the first gym | An input replay starts a New Game and wins the Rustboro Gym battle against Roxanne. The run logs map ids along the way and `FLAG_BADGE01_GET` set at the end. Checkpoint screenshots: intro, Littleroot, first battle, Oldale, Petalburg, Petalburg Woods, Rustboro, the gym, the badge | `tests/route/run.sh` (host) and `tests/route/run-nx.sh` (NRO): the run log equals `docs/evidence/g1/run.log` (390 lines, PASS at frame 191029) and the screenshots equal the host's byte for byte; `--twice` gives the same log and pictures |
| G2 | 60 fps | At 1×, a 2-minute overworld plus battle segment averages ≥ 59.5 game fps, with p99 frame time ≤ 17.5 ms, from the in-game frame log | `tools/nx-g2.sh` (`tests/g2/`: the Route 101 save, three wild battles, frames 1400-8899), `tools/frame-stats.py`; pixels: `tools/ppu-gates.sh` |
| G3 | Widescreen | The overworld draws 16:9 (≥ 284×160), with real map tiles and NPCs in the side margins. Screenshots show no garbage columns while walking in all four directions. Screens that can't be widened are pillarboxed | `tools/evidence/g3.sh` (`docs/WIDESCREEN.md`) |
| G4 | GBA-emulator saves | A `.sav` written by esmeralda-nx continues in mGBA running the owner's ROM: the same continue-screen facts (name, badges, time, location). An mGBA-written `.sav` continues in esmeralda-nx | `tools/check-saves.sh` (host) and `--nro` (Ryujinx; the kill and move checks are host-only) |
| G5 | Fast-forward | A hotkey runs the game at ≥ 2× (measured ≥ 119 game fps) while held or toggled, and the frame log shows it | ZR held at 3× gave 179.18 fps; the controls since then are `docs/FEATURES.md` |
| G6 | Per-frame work halved (owner, 2026-12-13: "melhorar o desempenho em 100%") | On the G2 segment in Ryujinx handheld, the mean and the p50 of `work_ms` are each ≤ 50% of the NRO built from 278fe85, in one interleaved session, ≥ 2 runs each, counting only runs on an unsaturated host with no Ryujinx pause. Docked does not regress. Pixels and behaviour unchanged | `tools/nx-g2-ab.sh`, `tools/perf-gates.sh` |
| G6b | Throughput doubled | On the G2 segment with `--uncapped` (the PPU drawing every frame), fps ≥ 2× the 278fe85 NRO's, interleaved, ≥ 2 runs each, clean runs only; the CPU a frame on all threads reported | `tools/nx-g2-ab.sh --args --uncapped base=OLD.nro new=NEW.nro` |
| G7 | Battles fill the 16:9 screen (owner, 2026-12-14) | In the default (wide) build every battle frame is 284 wide with no pillarbox bars and no garbage (wrapped or undrawn tilemap columns, stray tiles, art cut mid-tile): the intro, wild and trainer battles, messages, the action and move menus, HP and EXP bars, a switch, a catch, a faint, running away and the end fade. The scene goes on into the margins, the text box and the menus reach both edges, the healthboxes and sprites stay readable. Screens opened from a battle may stay pillarboxed; every width change is on a black frame. `--narrow` and the G1-G6 gates are unchanged | `tools/evidence/g7.sh` (`docs/WIDESCREEN.md`, "Battles (G7)") |

Measured in Ryujinx handheld, clean runs, interleaved: G6 `work_ms` mean 3.213 to
1.560 ms and p50 2.942 to 1.405 ms (3 runs of 278fe85, 2 of 13de4f8; docked
3.212 to 1.524 ms); G6b 415.1 to 886.2 fps (3 runs each, 278fe85 and 421fbd6).

G6 and G6b were measured against the NRO of commit 278fe85 (the Linux `build/dev`
host numbers are not a substitute); `docs/NX_GAME.md` says what the speed
comes from and how to measure it. With the host loaded by other jobs, a failed
Ryujinx run says nothing: compare runs on an idle host.
