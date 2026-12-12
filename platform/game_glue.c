/*
 * game_glue.c: symbols pret's assembly and linker script gave the game.
 *
 *  - The ROM header fields the game reads (src/rom_header.s): the game code
 *    and software version of Pokemon Emerald (USA), BPEE revision 0.
 *  - The DMA unit's entry point for pret's DmaSet (gba/macro.h, patch 0001).
 */
#include <stdint.h>

#include "dma_hooks.h"

const uint8_t RomHeaderGameCode[4] = {'B', 'P', 'E', 'E'};
const uint8_t RomHeaderSoftwareVersion = 0;

void PlatformDmaSet(int channel, const void *src, void *dest, unsigned int control)
{
    (void)dma_set((unsigned)channel, src, dest, control);
}

void PlatformDmaStop(int channel)
{
    dma_stop((unsigned)channel);
}
