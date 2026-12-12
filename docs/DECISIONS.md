# Decisions

## D1. Pointer model: relocatable, 64-bit, slot-relative script pointers (2026-12-12)

Decision: build a normal relocatable NRO.
- Script bytecode (event, battle and anim scripts) keeps 4-byte pointers, but stores them as offsets relative to their own slot.
- C structs use real 8-byte pointers.
- Game files compile with `-Werror=pointer-to-int-cast -Werror=int-to-pointer-cast -Werror=int-conversion`.

Rejected: a low-address layout that keeps 32-bit absolute pointers. In dw3's OLED crash reports, hbl placed the NRO above 4 GiB in 3 of 4 launches (0x366a60000, 0xb01b21ad0, 0xb697c2000; one EU launch got 0x743f5000). Ryujinx always loads low, so it cannot validate that layout. Borrowed low memory that isn't returned crashes hbl after exit (0xD401). Evidence: `docs/DW3_LESSONS.md` §1.
