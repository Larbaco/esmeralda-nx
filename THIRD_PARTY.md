# Third-party code

esmeralda-nx copies code only from permissive sources (CLAUDE.md rule 4).
The license texts are in `third_party/licenses/`.

## pokeemerald-expansion-native (uehlbran), MIT (scoped)

Source: https://github.com/uehlbran/pokeemerald-expansion-native at
`8236144c4a6fe48304f3196a19a68809b5ab1772`, its `platform/` layer and
build glue. License: `third_party/licenses/pokeemerald-expansion-native.LICENSE`
(MIT, scoped to that project's platform layer; it claims no rights over the
pret decompilation or Nintendo's material). Each file keeps its header.

Copied unchanged (`platform/`): `bios.h`, `bios_internal.h`,
`bios_internal.c`, `bios_arith.c`, `bios_affine.c`, `bios_memory.c`,
`bios_decompress.c`, `bios_stream.c`, `bios_stream.h`, `bios_unfilter.c`,
`bios_sound.c`, `interrupt.c`, `interrupt.h`, `gba_irq.h`, `gba_timing.h`,
`timer.c`, `timer.h`, `lcd_status.c`, `lcd_status.h`, `dma.c`, `dma.h`,
`dma_hooks.h`, `ppu.c`, `ppu.h`, `ppu_bg.c`, `ppu_obj.c`, `ppu_window.c`,
`ppu_blend.c`, `transfer_bounds.h`, `rtc.c`, `rtc.h`, `rtc_calendar.c`,
`rtc_calendar.h`, `rtc_offset_store.c`, `rtc_offset_store.h`,
`gcn_multiboot.c`, `game_hooks.h` (unused header kept with the set),
`m4a_output.c` (one include changed to quotes), `m4a_output.h`, `psg.c`,
`psg.h`, `psg_internal.h`, `psg_channel.c`, `psg_square.c`, `psg_wave.c`,
`psg_noise.c`, `sound_grid.c`, `sound_grid.h`, `sound_mix.c`, `sound_mix.h`,
`audio.c`, `audio.h`, `audio_dump.c`, `audio_dump.h`,
`m4a/m4a_clear64.c`, `m4a/m4a_engine.h`, `m4a/m4a_layout.h`,
`m4a/m4a_mixer.c`, `m4a/m4a_render.c`, `m4a/m4a_render.h`,
`m4a/m4a_sequencer.c`, `m4a/README.md`.

Copied and adapted (the file header says what changed): `bios_control.c`,
`ppu_internal.h`, `rtc_siirtc.c`, `m4a/m4a_commands.c`, `m4a/m4a_note.c`,
`gba_memmap.h` (rewritten for host arrays, same names),
`tools/asm/asm_filter.py`, `tools/asm/asm_syntax.py`,
`tools/asm/check_support.py`.

Written for esmeralda-nx to the interface of an uehlbran module:
`transfer_bounds.c`, `host_file.h`, `host_file.c`, `audio_none.c`.

`m4a/` translates pret's `src/m4a_1.s` (game code); uehlbran's grant covers
only their expression of it.

## dw3-switch (the owner), MIT

`tools/apply_patches.sh` is adapted from dw3-switch's
`tools/apply_patches.sh`. `platform/switch/nx_profile.c` (the Switch user
and their save folder) is adapted from dw3-switch's
`platforms/switch/source/user_switch.c` and `port/saves/user_saves.c`; its
header says what changed. License: `third_party/licenses/dw3-switch.LICENSE`.

## QR Code generator library (Project Nayuki), MIT

Source: https://github.com/nayuki/QR-Code-generator, `c/qrcodegen.c` and
`c/qrcodegen.h` (sha256 `6a2b9cc6...c70c` and `9eb73b8b...0da3`), copied
unchanged to `platform/`. License: `third_party/licenses/qrcodegen.LICENSE`
(each file keeps its header). `platform/companion_qr.c` uses it to draw the
companion app's address as a QR code in the host overlay (docs/COMPANION.md).

## pret/pokeemerald

`third_party/pokeemerald` is the decompilation, pinned and unmodified; the
build applies `patches/` to a copy. It has no license; the game's code and
assets belong to Nintendo, Creatures and GAME FREAK, and this build runs only
beside the owner's ROM.
