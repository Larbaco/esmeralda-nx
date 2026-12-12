# pret patches

`third_party/pokeemerald` is pinned (`patches/PRET_PIN`) and never edited.
`tools/apply_patches.sh` copies it to the build copy (`build/<dir>/pret`) and
applies `patches/*.patch` in order; CMake runs it on every configure (a no-op
when the pin and the patches are unchanged). The approach and the script come
from the owner's dw3-switch (MIT).

Every change is guarded by `PLATFORM_NATIVE` (assembly: `.ifdef
PLATFORM_NATIVE`) where it differs from the GBA build, or is a plain type fix
that means the same on both (`uintptr_t` for a pointer-sized integer).

## Editing patches

```bash
tools/patch-workspace.sh              # work/pret: pin + patches as commits
cmake -S . -B build/dev -G Ninja -DPRET_DIR=$PWD/work/pret -DPRET_APPLY_PATCHES=OFF
# edit and commit in work/pret, build build/dev, then:
tools/patch-workspace.sh --export     # work/pret commits -> patches/*.patch
```

## Series

| Patch | What and why |
|---|---|
| 0001 GBA memory, registers and DMA as host objects | The GBA regions are host arrays and the address macros are `u8 *`, so integer use of an address does not compile; `DmaSet` and `DmaStop` go to the platform DMA (DMASAD is 32 bits, and a stop must disarm the channel); `include/platform/native.h` is the game's whole view of the platform |
| 0002 read bytecode pointers slot-relative | D1: every reader of a 4-byte pointer inside a script (event, battle, AI, anim, field effect, `trainerbattle`) goes through `ReadSlotPtr` |
| 0003 64-bit clean game code | Every site the `-Werror` cast flags report, plus the masked and `(u32 *)&` sites they cannot see: split pointers in task/sprite data use `PackPtr32`, window tile data is pointer-sized, `struct Task` has room for the structs laid over `data[]` |
| 0004 hardware-only code paths | m4a without ARM code or sound DMA, librfu without an adapter (its timer polls cannot end natively), no multiboot delay loop |
| 0005 save seam | The flash keeps the GBA layout; save.c reads and writes it through GBA-layout images that the save converter fills (`include/platform/save_seam.h`) |
| 0006 data layout | `slotptr` emits bytecode pointers slot-relative (operand kinds follow the C readers; `tools/asm/check_bytecode_operands.py` checks battle, battle AI and contest AI); C-read structs in the data (map events, songs, music players, voices, the special and command tables) get the native layout; `SPECIAL_*` are local constants (a PIE cannot take a 16-bit word from another object) |
| 0007 frame boundary and busy waits | `WaitForVBlank` waits in `VBlankIntrWait`, where the native frame runs; no `IntrMain` copy; `SampleFreqSet` does not wait for a VCOUNT that never comes |
| 0008 V-Blank waits and the naming screen | Loops that wait for the V-Blank interrupt's work (the DMA3 queue) wait in `VBlankIntrWait` (`SPIN_WAIT_FOR_VBLANK`): the new game's first map load, the diploma and Rayquaza scenes; the naming screen skips its sprite and V-Blank callbacks in the frame it frees their state (the GBA reads its BIOS through NULL there) |
| 0020 widescreen field BG margins | The field camera keeps a 64-tile-wide ring of BG1-BG3 entries for the columns beside the GBA screen, drawn when its 32x32 buffers are and handed to the platform from the field's V-Blank handler; columns past the 7-column connection border come from the connected map; set-up and teardown hide the wide view (`docs/WIDESCREEN.md`) |
| 0021 widescreen field sprites stay visible in the margins | Object events, their field effects and the rotating gates are culled 22 dots further out (`FIELD_VIEW_MARGIN`, 0 on the GBA and with `--narrow`); spawning is unchanged |
| 0022 battle transitions' last V-Blank after their data is freed | `IsBattleTransitionDone` frees `sTransitionData` while the transition's V-Blank callback (the Slice of every grass battle against a weaker Pokemon) runs once more; the GBA reads its BIOS through NULL, natively it crashed. Natively that frame runs the shared part only |
