# Save layout converter

Goal (G4): a `.sav` written by esmeralda-nx continues in mGBA, and an mGBA `.sav` continues here. The native structs follow the host ABI (8-byte pointers, no `-mabi=apcs-gnu` rounding), so what `src/save.c` writes to flash has to be converted. The converter is generated from DWARF, never written by hand.

## Commands

| Command | What it does |
|---|---|
| `tools/save-layout/gen.sh` | Regenerates `platform/save_layout/save_layout_gen.{c,h}` and `save_layout_report.md`. |
| `tools/save-layout/gen.sh --check` | Regenerates into `build/save-layout/check` and fails if the committed files differ. |
| `tools/save-layout/test.sh [retail.sav ...]` | Runs `--check`, then the offset asserts in all three compilers, then the x86-64 unit test. Retail saves passed as arguments are round-tripped too. |

Needs docker (rootless works), `g++`, `gcc`, and `pyelftools` (`pip install --user pyelftools`). Images are pinned by digest in both scripts: `devkitpro/devkitarm@sha256:116afba8…` (arm-none-eabi-gcc 16.1.0) and `devkitpro/devkita64@sha256:1fc388c3…` (aarch64-none-elf-gcc 15.2.0).

## How it works

1. `gen.sh` builds pret's `mapjson` into `build/save-layout/` to get the generated `map_groups.h` and `layouts.h`. It extracts the two saved structs that live in `.c` files (`HallofFameMon`/`HallofFameTeam`, `RecordedBattleSave`), then writes a probe that references every root type.
2. The probe is compiled three times with `-g`. The GBA build uses pret's own `MODERN=1` flags (`-mthumb -mthumb-interwork -O2 -mabi=apcs-gnu -mtune=arm7tdmi -march=armv4t -fno-toplevel-reorder`). The x86-64 build uses host gcc, and the aarch64 build uses devkitA64 with libnx's usual flags (`-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE`).
3. `save_layout.py gen` walks each root in the GBA DWARF and the native DWARF in lockstep. Member names, array dimensions and type kinds must match, or it stops. Leaves are kept at bit granularity, so bit fields and union members map byte by byte. A byte that maps two ways is an error. Each GBA byte gets an op, and the ops are merged into runs. GBA padding between two runs with the same shift is copied into the matching native padding.
4. Every pointer must have an entry in `POINTERS` with a policy and a safety note, or generation stops. A pret bump that adds a pointer to a saved struct therefore forces a decision.

Generated API, per root type `T`: `SAVE_LAYOUT_GBA_SIZE_T`, `SAVE_LAYOUT_NATIVE_SIZE_T`, `gSaveLayoutPlan_T`, `SaveLayout_T_ToGba(const void *native, uint8_t *gba)` and `SaveLayout_T_FromGba(const uint8_t *gba, void *native)`. The ops:

| Op | ToGba | FromGba |
|---|---|---|
| `COPY` | copy | copy |
| `PTR_ZERO` | write 0 | leave the native pointer as it is |
| `PTR_RAW32` | low 32 bits of the pointer | GBA word, zero-extended |
| `GBA_PAD` | leave as it is (the shadow keeps what flash had) | - |
| `NATIVE_PAD` | - | write 0 |

x86-64 and aarch64 give identical plans, so one table serves both. The `.c` file asserts a 64-bit little-endian host.

## Sizes

From `platform/save_layout/save_layout_report.md` (authoritative, regenerated):

| Type | GBA | x86-64 | aarch64 | save.c chunks | Native fits? |
|---|---|---|---|---|---|
| SaveBlock2 | 3884 | 3848 (-36) | 3848 (-36) | 1 (3968) | yes |
| SaveBlock1 | 15752 | 15952 (+200) | 15952 (+200) | 4 (15872) | **no** |
| PokemonStorage | 33744 | 33744 | 33744 | 9 (35712) | yes, identical |
| HallofFameTeam (×50, sectors 28-29) | 120 | 120 | 120 | - | identical |
| TrainerHillChallenge / Floor (sector 30) | 8 / 952 | same | same | - | identical |
| EReaderTrainerHillSet (sector 30) | 3816 | 3816 | 3816 | - | identical |
| RecordedBattleSave (sector 31) | 3968 | 3968 | 3968 | - | identical |

Native SaveBlock1 does not fit its four sectors, so the current `STATIC_ASSERT` in `src/save.c` fails natively. SaveBlock2 shrinks because apcs-gnu rounds every struct to 4 bytes (`BattleDomeTrainer`, `Time`, `Pokeblock`, `BerryTree`, `Mail` …). SaveBlock1 grows because the 64 `ObjectEventTemplate.script` pointers and the two Enigma Berry descriptions become 8 bytes. That outweighs the rounding it loses.

## Pointer fields

| Field | Count | Policy | Safe? |
|---|---|---|---|
| `ObjectEventTemplate.script` (SaveBlock1.objectEventTemplates) | 64 | zero | Yes, except on a Trainer Hill floor. `CB2_ContinueSavedGame` (src/overworld.c) refills all 64 from `gMapHeader.events` (`LoadSaveblockObjEventScripts`) or from the Pyramid constants (`LoadBattlePyramidFloorObjectEventScripts`). `LoadTrainerHillFloorObjectEventScripts` (src/trainer_hill.c) is dummied, so on a floor the GBA runs the saved address. A save made there and exported has script 0 on its trainers in mGBA. Imported here, the native pointer is whatever RAM had, NULL after boot. |
| `Berry2.description1`, `description2` (SaveBlock1.enigmaBerry) | 2 | raw32 | Data-safe, not dereference-safe. `GetEnigmaBerryChecksum` sums the struct's bytes, pointers included, so zeroing them would drop an e-Reader berry in mGBA. raw32 keeps the same bytes in both layouts, so the checksum holds both ways (tested). The native build must not dereference them, but `berry_tag_screen.c` prints them whenever `IsEnigmaBerryValid()`. |

Changed from the brief: the Enigma descriptions use raw32 instead of zero. Zero loses the berry on the way back to mGBA (G4 data loss).

## Checksums over structs whose layout differs

The report lists every struct type whose own layout differs. Only two of them are checksummed:

- `EnigmaBerry`: handled, see above.
- `RamScriptData` (GBA 1000 bytes, native 999): `CalculateRamScriptChecksum` (src/script.c) CRCs `sizeof(ramScript.data)`. After import the CRC no longer matches, and `GetRamScript` then calls `ClearRamScript()`. That silently deletes a Mystery Gift RAM script. Patch 0010 CRCs over `sizeof(struct RamScript) - offsetof(struct RamScript, data)`. That is 1000 on both, and the GBA's padding byte is carried into the native tail padding, which the converter already does.

`WonderNews`, `WonderCard`, `Apprentice`, `EmeraldBattleTowerRecord`, `RecordMixingGift`, `BoxPokemon` and the special-sector structs have identical layouts, so their checksums need nothing.

## Hooking save.c

Done as proposed below: patch 0005 and `platform/save_seam.c`. Two differences: the seam calls ToGba right after `CopyPartyAndObjectsToSave()` in save.c's writers instead of inside it, and the static asserts live in `save_seam.c`. `tools/check-saves.sh` checks the result against mGBA (`docs/evidence/g4/`).

Use a GBA-layout shadow: one static `u8` buffer per slot root (`SAVE_LAYOUT_GBA_SIZE_*` bytes, 4-aligned for `CalculateChecksum`). save.c's sector table points at the shadow instead of the native blocks.

1. `src/save.c`, `SAVEBLOCK_CHUNK` / `sSaveSlotLayout` and the three `STATIC_ASSERT`s: use `SAVE_LAYOUT_GBA_SIZE_SaveBlock2/1/PokemonStorage` instead of `sizeof(struct …)`. Chunk sizes and checksums then match the cartridge.
2. `src/save.c`, `UpdateSaveAddresses()`: point `gRamSaveSectorLocations[i].data` at the shadow buffers plus `sSaveSlotLayout[i].offset`, not at `gSaveBlock2Ptr`/`gSaveBlock1Ptr`/`gPokemonStoragePtr`.
3. Export: `src/load_save.c`, `CopyPartyAndObjectsToSave()`. After `SaveObjectEvents()`, run ToGba for the three blocks into the shadow. Its only callers are the six save.c writers, each right before it writes: `HandleSavingData` (4 sites), `LinkFullSave_Init`, `WriteSaveBlock2`. The incremental writers (`LinkFullSave_WriteSector`, `LinkFullSave_ReplaceLastSector`, `WriteSaveBlock1Sector`) always follow one of those (trade.c, berry_blender.c, record_mixing.c, start_menu.c) and read the shadow. Difference from the GBA: they write the snapshot taken at the first step, not RAM as it is at each later sector.
4. Import: `src/save.c`, `LoadGameSave()`, `case SAVE_NORMAL`. Run ToGba for all three before `TryLoadSaveSlot(...)`, then FromGba right after it, before `CopyPartyAndObjectsFromSave()`. The export first matters because `CopySaveSlotData` copies only sectors whose checksum holds. On the GBA a bad sector leaves RAM as it was, and exporting first gives the shadow that same content.
5. Needs no change: `GetSaveBlocksPointersBaseOffset` reads `playerTrainerId` from a raw sector with the native `offsetof`. That is 0x0A in both layouts; pin it with a `_Static_assert`. Hall of Fame, Trainer Hill and recorded battle have identical layouts. Pin `SAVE_LAYOUT_NATIVE_SIZE_* == SAVE_LAYOUT_GBA_SIZE_*` for them so a pret bump that breaks this stops the build.

Note for the platform layer: `SetSaveBlocksPointers` (src/load_save.c) moves the blocks by a multiple of 4, so SaveBlock1's 8-byte pointers can be misaligned. x86-64 and aarch64 user code tolerate this, but UBSan will report it.

## Evidence

`tools/save-layout/test.sh` with the owner's two retail saves (`~/.cache/esmeralda-nx/saves/*.sav`, never committed), run on 2026-12-12:

- The GBA layout matches retail. The sizes are 3884/15752/33744, from the retail sector sizes. All 115 of pret's retail offset and size comments agree with the GBA compiler (`asserts.c`). Two of pret's comments are typos and are excluded: `PokemonStorage.boxes` and `SaveBlock1.dewfordTrends`. All 14 sector checksums in each retail save hold when recomputed at the generated GBA chunk sizes.
- The DWARF walk matches each compiler: 115,268 leaf `offsetof` checks pass on devkitARM, host gcc and devkitA64.
- Behavior (x86-64): 174,587 leaves, bit fields included, set through C member access land at their GBA position and nowhere else, in both directions. Random GBA bytes come back identical through native, except the 256 script-pointer bytes, which become 0. The Enigma checksum holds both ways. Both retail saves round-trip, with 16 script-pointer bytes zeroed in each.
- Mutation check: shifting one copy run by a byte, shortening one by a byte, and not zeroing native padding each make the test fail (46, 4 and 5 failing checks).

Changed from the brief, with the reason for each:
- There is no header shim. pret's headers already compile for x86-64 and aarch64 with `-iquote include` alone, because the probe needs types and no code. `map_groups.h`/`layouts.h` come from pret's own mapjson.
- The GBA flags are pret's `-mtune=arm7tdmi -march=armv4t`, not `-mcpu=arm7tdmi`, to match pret's modern build exactly.
- GBA padding is copied, not zeroed, so a round trip is byte-exact and byte-sum checksums agree.
