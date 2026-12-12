# Decisions

## D1. Pointer model: relocatable, 64-bit, slot-relative script pointers (2026-12-12)

Decision: build a normal relocatable NRO.
- Script bytecode (event, battle and anim scripts) keeps 4-byte pointers, but stores them as offsets relative to their own slot.
- C structs use real 8-byte pointers.
- Game files compile with `-Werror=pointer-to-int-cast -Werror=int-to-pointer-cast -Werror=int-conversion`.

Rejected: a low-address layout that keeps 32-bit absolute pointers. In dw3's OLED crash reports, hbl placed the NRO above 4 GiB in 3 of 4 launches (0x366a60000, 0xb01b21ad0, 0xb697c2000; one EU launch got 0x743f5000). Ryujinx always loads low, so it cannot validate that layout. Borrowed low memory that isn't returned crashes hbl after exit (0xD401). Evidence: `docs/DW3_LESSONS.md` §1.

## D2. Saves: generated GBA-layout converter behind a shadow buffer (2026-12-12)

Decision: flash always holds the GBA layout. `tools/save-layout/gen.sh` compiles a probe of pret's save structs for the GBA (pret's modern flags, devkitARM) and natively (x86-64, devkitA64). It then generates per-type copy plans from the DWARF into `platform/save_layout/`. save.c's sector table points at GBA-layout shadow buffers. These are filled by ToGba in `CopyPartyAndObjectsToSave` and unpacked by FromGba in `LoadGameSave`.

Why: native SaveBlock1 is 15952 bytes, which overflows its four 3968-byte sectors (15872), and SaveBlock2 is 3848 instead of 3884. Writing native structs would break both G4 directions and save.c's own size asserts.

Pointer policy: the 64 `ObjectEventTemplate.script` pointers are exported as 0, because Continue refills them from map data. A Trainer Hill floor is the exception, since its refill is dummied. The two Enigma Berry descriptions are carried as raw 32-bit words, which keeps their byte-sum checksum valid in both layouts. `RamScriptData`'s CRC covers `sizeof`, which differs (1000 vs 999) and needs a one-line patch. Evidence: `docs/SAVE_LAYOUT.md`.
