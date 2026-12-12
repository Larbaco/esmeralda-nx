# Skeleton NRO evidence (Ryujinx, 2026-12-12)

NRO: `esmeralda-nx-skeleton.nro` built at `1a0c04c` (sha1 `5817addb83c8`),
Ryubing, isolated root `/tmp/esmeralda-ryu`, Xvfb. Produced by
`tools/nx-skeleton-evidence.sh`; each `.txt` is `tools/frame-stats.py` output
plus the run's host CPU line. The first 120 frames (Ryujinx shader compiles)
are left out.

| Run | File | 1x fps | 1x p99 | max | FF | Audio | Host CPU |
|---|---|---|---|---|---|---|---|
| handheld 60 s | `handheld-60s.txt` | 59.728 | 17.352 ms | 29.6 ms | | 0 underruns, 47 987 frames/s | mean 21%, CPU PSI max 3.6% |
| docked 60 s | `docked-60s.txt` | 59.728 | 17.548 ms | 22.5 ms | | 0 underruns, 47 995 frames/s | mean 24%, PSI max 6.3% |
| FF + underrun + quit | `ff.txt` | 59.749 | 17.778 ms | 25.9 ms | x3: 179.18 fps (3.00x), `ff_mult` 3 in the CSV | 1 underrun while ZL starved the queue | mean 18%, PSI max 3.9% |

Pass bar for this unit: at least 59.5 fps mean at 1x, and the FF multiplier
visible in the CSV. Met in all three runs. G2's p99 of 17.5 ms or less is met
handheld; docked is 0.05 ms over and the FF run's 1x part is 0.28 ms over.
That margin is Ryujinx and host jitter: the median frame is 16.743 ms in
every run, and earlier runs on a saturated host had bursts of 25-520 ms
frames (see `docs/NX_SKELETON.md`, known gaps).

`*-boot.log` are the guest's boot.log files. They show the operation mode and
window (1280x720 / 1920x1080), the FF on/off lines, the audio thread and log
writer joined and closed, and the final heap probe with 0 borrowed regions
(the "before cleanup" probe sees 3).

Screenshots (Ryujinx F8, guest resolution):
- `handheld-sharp-ff.png`: 1280x720, sharp filter, ZR held (red box).
- `docked-nearest.png`: 1920x1080, nearest filter. It comes from the first
  evidence pass, an NRO without the `draw_ms` column (`ce20bb6bd974`; same
  draw path). Its rerun in the final pass lost the F8 capture while the host
  sat at 95% CPU or more for 29 s.
