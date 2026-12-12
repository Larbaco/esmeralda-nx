# Decisions

## D1. Pointer model: relocatable, 64-bit, slot-relative script pointers (2026-12-12)

Decision: build a normal relocatable NRO.
- Script bytecode (event, battle and anim scripts) keeps 4-byte pointers, but stores them as offsets relative to their own slot.
- C structs use real 8-byte pointers.
- Game files compile with `-Werror=pointer-to-int-cast -Werror=int-to-pointer-cast -Werror=int-conversion`.

Rejected: a low-address layout that keeps 32-bit absolute pointers. In dw3's OLED crash reports, hbl placed the NRO above 4 GiB in 3 of 4 launches (0x366a60000, 0xb01b21ad0, 0xb697c2000; one EU launch got 0x743f5000). Ryujinx always loads low, so it cannot validate that layout. Borrowed low memory that isn't returned crashes hbl after exit (0xD401). Evidence: `docs/DW3_LESSONS.md` §1.

## D2. How the data gets the D1 layout (2026-12-12)

Decision: pret's data is assembled from its own sources with patched macros
(patch 0006) and uehlbran's text filter (`tools/asm/asm_filter.py`, MIT),
not converted by a separate tool.
- A bytecode pointer operand is `slotptr X`: `.4byte (X) - .` natively, 0 for
  `NULL`/`0`. Which operands are pointers follows the C reader of each
  command (`T*_READ_PTR`/`ScriptReadPtr` vs `T*_READ_32`/`ScriptReadWord`);
  `tools/asm/check_bytecode_operands.py` checks the battle, battle AI and
  contest AI macros against their interpreters on every build.
- Structs that C reads (map events, songs, music players, voices, the
  special and command tables, mapjson's headers and layouts, the hand-written
  pointer tables) get the native layout: 8-byte pointers, padding, 8-byte
  alignment, and `.data.rel.ro` instead of `.rodata`.
- The link enforces the split: the executable is a PIE, which refuses a
  4-byte absolute relocation (a struct pointer left at 4 bytes), and a
  numeric "pointer" in bytecode overflows its PC-relative relocation.

## D3. Pointers the game keeps in 32 bits (2026-12-12)

Decision: a pointer stored in two task or sprite data halfwords, or in a u32
(`SetWordTaskArg`, `StoreWordInTwoHalfwords`, the field moves' hi/lo pairs),
is packed as its offset from an anchor in the executable (`PackPtr32`,
`include/platform/native.h` in patch 0001). Every object the game points at
(code, data, `gHeap`, the GBA regions) lives in the image, within 2 GiB of
the anchor; a pointer that is not aborts with a message. The -Werror cast
flags find every site that converts with a cast; `(u32 *)&ptr`,
`(intptr_t)` and mask sites were found by grep.

## D4. The native frame has no lag (2026-12-12)

Game code takes no emulated time: a frame runs only inside
`VBlankIntrWait`. Consequences, all deliberate:
- Loops that wait for the V-Blank interrupt's work wait in `VBlankIntrWait`
  (`SPIN_WAIT_FOR_VBLANK`, patch 0008); a frame watchdog reports any other
  busy wait with a backtrace.
- The native build skips the GBA's lag frames during loads, so native frame
  N matches mGBA frame N+k with k growing at each load, and the RNG (advanced
  once per V-Blank) makes different random choices (`tools/oracle/README.md`).

## D5. Saves: generated GBA-layout converter behind a shadow buffer (2026-12-12)

Decision: flash always holds the GBA layout. `tools/save-layout/gen.sh` compiles a probe of pret's save structs for the GBA (pret's modern flags, devkitARM) and natively (x86-64, devkitA64). It then generates per-type copy plans from the DWARF into `platform/save_layout/`. save.c's sector table points at GBA-layout shadow buffers. These are filled by ToGba in `CopyPartyAndObjectsToSave` and unpacked by FromGba in `LoadGameSave`.

Why: native SaveBlock1 is 15952 bytes, which overflows its four 3968-byte sectors (15872), and SaveBlock2 is 3848 instead of 3884. Writing native structs would break both G4 directions and save.c's own size asserts.

Pointer policy: the 64 `ObjectEventTemplate.script` pointers are exported as 0, because Continue refills them from map data. A Trainer Hill floor is the exception, since its refill is dummied. The two Enigma Berry descriptions are carried as raw 32-bit words, which keeps their byte-sum checksum valid in both layouts. `RamScriptData`'s CRC covers `sizeof`, which differs (1000 vs 999); patch 0010 CRCs the same 1000 bytes on both. Evidence: `docs/SAVE_LAYOUT.md`, `tools/check-saves.sh`.
Pointer policy: the 64 `ObjectEventTemplate.script` pointers are exported as 0, because Continue refills them from map data. A Trainer Hill floor is the exception, since its refill is dummied. The two Enigma Berry descriptions are carried as raw 32-bit words, which keeps their byte-sum checksum valid in both layouts. `RamScriptData`'s CRC covers `sizeof`, which differs (1000 vs 999) and needs a one-line patch. Evidence: `docs/SAVE_LAYOUT.md`.
## D6. Widescreen is presentation only (2026-12-12)
Decision: frames are 284 x 160. In the field the PPU draws 22 extra dots on
each side from a second, wider BG ring the field camera keeps (patch 0020)
and the sprites the culling now keeps (patch 0021); every other screen is
the GBA's 240 x 160 between black bars. The RNG, object events and timing
do not depend on the width: object events spawn over the GBA's map range,
the OBJ cycle budget counts only the GBA's 240 dots, and the ring is never
read back. Two field effects follow sprite visibility (`docs/WIDESCREEN.md`,
Gaps).
Why: the same inputs then play the same game at either width, so one input
replay serves G1 and G3, and the GBA's 240 columns of every wide frame can be
checked against the `--narrow` frame (2396 of 2396 identical on the G3
route). Rejected: widening the spawn range, which would let NPCs walk the
margins without the left-edge despawn gap (`docs/WIDESCREEN.md`, Gaps) but
runs their movement code, which uses the RNG. Evidence: `tools/evidence/g3.sh`,
`docs/evidence/g3/`.
