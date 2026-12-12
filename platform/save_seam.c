/*
 * save_seam.c: the save seam's platform half (pret include/platform/save_seam.h).
 *
 * pret's save.c (patch 0005) writes and reads a save slot's sectors through
 * the GBA-layout images below, never through the game's native structs. The
 * generated converter (platform/save_layout/, docs/SAVE_LAYOUT.md) translates
 * between the two: ToGba before every slot write and before a slot read (so a
 * sector the read rejects keeps the game's values, as on the GBA), FromGba
 * after a read. The flash file therefore holds the cartridge's own layout.
 */
#include <stddef.h>

#include "global.h"
#include "ereader_helpers.h"
#include "pokemon_storage_system.h"
#include "trainer_hill.h"
#include "platform/save_seam.h"

#include "save_layout/save_layout_gen.h"

/* The images have the GBA sizes from the ROM's sSaveSlotLayout table, and the
 * generator found the same sizes in the GBA build's DWARF. */
_Static_assert(SAVE_LAYOUT_GBA_SIZE_SaveBlock2 == GBA_SAVEBLOCK2_SIZE, "SaveBlock2 GBA size");
_Static_assert(SAVE_LAYOUT_GBA_SIZE_SaveBlock1 == GBA_SAVEBLOCK1_SIZE, "SaveBlock1 GBA size");
_Static_assert(SAVE_LAYOUT_GBA_SIZE_PokemonStorage == GBA_POKEMON_STORAGE_SIZE, "PokemonStorage GBA size");

/* The plans were generated from these native structs: a pret bump that
 * changes one stops the build until tools/save-layout/gen.sh is rerun. */
_Static_assert(SAVE_LAYOUT_NATIVE_SIZE_SaveBlock2 == sizeof(struct SaveBlock2), "rerun tools/save-layout/gen.sh");
_Static_assert(SAVE_LAYOUT_NATIVE_SIZE_SaveBlock1 == sizeof(struct SaveBlock1), "rerun tools/save-layout/gen.sh");
_Static_assert(SAVE_LAYOUT_NATIVE_SIZE_PokemonStorage == sizeof(struct PokemonStorage),
               "rerun tools/save-layout/gen.sh");

/* GetSaveBlocksPointersBaseOffset reads playerTrainerId from a raw sector at
 * the native offset. */
_Static_assert(offsetof(struct SaveBlock2, playerTrainerId) == 0x0A, "playerTrainerId moved");

/* The Hall of Fame (sectors 28-29), Trainer Hill (30) and recorded battle (31)
 * sectors are read and written straight from the native structs, which is
 * right only while their layouts are the GBA's. */
_Static_assert(sizeof(struct TrainerHillChallenge) == SAVE_LAYOUT_GBA_SIZE_TrainerHillChallenge, "Trainer Hill");
_Static_assert(sizeof(struct TrainerHillFloor) == SAVE_LAYOUT_GBA_SIZE_TrainerHillFloor, "Trainer Hill floor");
_Static_assert(sizeof(struct EReaderTrainerHillSet) == SAVE_LAYOUT_GBA_SIZE_EReaderTrainerHillSet, "e-Reader set");
_Static_assert(SAVE_LAYOUT_NATIVE_SIZE_HallofFameTeam == SAVE_LAYOUT_GBA_SIZE_HallofFameTeam, "Hall of Fame");
_Static_assert(SAVE_LAYOUT_NATIVE_SIZE_RecordedBattleSave == SAVE_LAYOUT_GBA_SIZE_RecordedBattleSave,
               "recorded battle");

unsigned char gSaveSeamSaveBlock2[GBA_SAVEBLOCK2_SIZE] __attribute__((aligned(4)));
unsigned char gSaveSeamSaveBlock1[GBA_SAVEBLOCK1_SIZE] __attribute__((aligned(4)));
unsigned char gSaveSeamPokemonStorage[GBA_POKEMON_STORAGE_SIZE] __attribute__((aligned(4)));

void SaveSeam_StructsToImages(void)
{
    SaveLayout_SaveBlock2_ToGba(gSaveBlock2Ptr, gSaveSeamSaveBlock2);
    SaveLayout_SaveBlock1_ToGba(gSaveBlock1Ptr, gSaveSeamSaveBlock1);
    SaveLayout_PokemonStorage_ToGba(gPokemonStoragePtr, gSaveSeamPokemonStorage);
}

void SaveSeam_ImagesToStructs(void)
{
    SaveLayout_SaveBlock2_FromGba(gSaveSeamSaveBlock2, gSaveBlock2Ptr);
    SaveLayout_SaveBlock1_FromGba(gSaveSeamSaveBlock1, gSaveBlock1Ptr);
    SaveLayout_PokemonStorage_FromGba(gSaveSeamPokemonStorage, gPokemonStoragePtr);
}
