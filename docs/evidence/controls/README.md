# Controls, 2026-12-14

Ryujinx handheld, 1280 × 720, sharp filter. The NRO was built from
`e06e298b05`, SHA-1 `c76c2b0ee3d65bb8758bef3f46fb487b243466e3`.
The six images without a host prefix are F8 captures of the guest display.
The log excerpt comes from the same run.

The source for this test was the menus replay's Petalburg save. On an
isolated test copy, `tests/settings/map-save.py` set the existing PokéNav
flag and updated the sector checksum. The run used a separate Ryujinx
root with the owner's verified USA dump. No player save was edited.

1. With `tools/ryu-run.sh`, continue that copy using START at frames 600
   and 1150 and A at 1300. Use a fixed clock of 1767268800.
2. Press ZR three times and ZL three times on the emulated pad. Compare
   `speed-4x.png` and `speed-1x.png`. The multiplier appears only in the
   former. These are selected speeds, not a benchmark of sustained FPS.
3. X opens `map.png`. B returns to the field. Y opens `bag.png`. B returns
   to the field again.
4. START, UP shows the ninth entry in `start.png`. A opens `quit.png`
   with NO selected. UP and A confirm. In `boot-excerpt.log` both line
   workers, audio, renderer and log writer close with rc=0. The last heap
   probe has zero borrowed regions. Shutdown took 186.2 ms.

Ryujinx used its dummy audio backend. The settings gate separately checks
mixed PCM on the host for audible samples at 2×, silence at 3× and audio
again at 2×. Its captures show the X/Y swap, Portuguese page and Portuguese
confirmation. It also checks that X without the PokéNav leaves the player
in control, that NO and B each cancel, and that assignments survive a restart
and reset.
