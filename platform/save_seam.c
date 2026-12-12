/*
 * save_seam.c: the save seam's stand-in until the save converter lands.
 *
 * pret's save.c (patch 0005) writes and reads save slots through the
 * GBA-layout images below, and calls SaveSeam_StructsToImages and
 * SaveSeam_ImagesToStructs around it (pret include/platform/save_seam.h).
 * Translating the game's native save blocks to and from the GBA layout is
 * the save converter's job, separate work that replaces this file. Until
 * then: no images are filled, flash.c refuses every write
 * (SaveSeam_Ready), and loading a real save stops the game with a message
 * rather than running it on unconverted data.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/save_seam.h"

unsigned char gSaveSeamSaveBlock2[GBA_SAVEBLOCK2_SIZE];
unsigned char gSaveSeamSaveBlock1[GBA_SAVEBLOCK1_SIZE];
unsigned char gSaveSeamPokemonStorage[GBA_POKEMON_STORAGE_SIZE];

bool SaveSeam_Ready(void)
{
    return false;
}

void SaveSeam_StructsToImages(void)
{
    memset(gSaveSeamSaveBlock2, 0, sizeof gSaveSeamSaveBlock2);
    memset(gSaveSeamSaveBlock1, 0, sizeof gSaveSeamSaveBlock1);
    memset(gSaveSeamPokemonStorage, 0, sizeof gSaveSeamPokemonStorage);
}

static bool all_zero(const unsigned char *bytes, size_t size)
{
    for (size_t i = 0; i < size; i++) {
        if (bytes[i] != 0)
            return false;
    }
    return true;
}

void SaveSeam_ImagesToStructs(void)
{
    if (all_zero(gSaveSeamSaveBlock2, sizeof gSaveSeamSaveBlock2) && all_zero(gSaveSeamSaveBlock1, sizeof gSaveSeamSaveBlock1)
        && all_zero(gSaveSeamPokemonStorage, sizeof gSaveSeamPokemonStorage))
        return; /* no save was read */
    (void)fprintf(stderr, "save: the save file holds a game, but the save converter is not linked yet "
                          "(pret include/platform/save_seam.h); stopping rather than loading it unconverted\n");
    exit(3);
}
