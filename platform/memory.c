/*
 * memory.c: the GBA memory the game addresses, as host objects (D1).
 *
 * Stands in for the GBA's memories and address decoder (GBATEK "GBA Memory
 * Map"). The game reaches these through pret's address macros, which
 * include/platform/native.h points here: EWRAM_START, IWRAM_START, REG_BASE,
 * PLTT, VRAM, OAM, and the BIOS's fixed IWRAM words. The game's own
 * EWRAM_DATA/IWRAM_DATA variables are ordinary globals and do not live in
 * these arrays; only code that names a raw region address does (a few
 * sites: the GameCube multiboot check in intro.c, librfu).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gba_memmap.h"

#define REGION __attribute__((aligned(16)))

unsigned char gPlatformEwram[GBA_EWRAM_SIZE] REGION;
unsigned char gPlatformIwram[GBA_IWRAM_SIZE] REGION;
unsigned char gPlatformIo[GBA_IO_SIZE] REGION;
unsigned char gPlatformPltt[GBA_PALETTE_RAM_SIZE] REGION;
unsigned char gPlatformVram[GBA_VRAM_SIZE] REGION;
unsigned char gPlatformOam[GBA_OAM_SIZE] REGION;
unsigned char gPlatformFlash[GBA_SRAM_SIZE] REGION;

/* GBATEK "BIOS RAM Usage": 3007FF0h sound buffer pointer, 3007FF8h IRQ check
 * flags, 3007FFCh IRQ handler address. */
struct SoundInfo;
struct SoundInfo *gPlatformSoundInfoPtr;
unsigned short gPlatformIntrCheck;
void *gPlatformIntrVector;

/* PackPtr32's anchor (include/platform/native.h): any object in the image. */
const char gPlatformPtrAnchor[1];

void PlatformPackPtrFailed(const void *ptr)
{
    (void)fprintf(stderr, "PackPtr32: %p is more than 2 GiB from the image; it cannot be stored in 32 bits\n", ptr);
    abort();
}

struct gba_region_info {
    uintptr_t base;    /* host address of the first byte */
    uint32_t gba_base; /* GBA address of the first byte */
    size_t size;
};

static const struct gba_region_info regions[GBA_REGION_COUNT] = {
    [GBA_REGION_EWRAM] = {(uintptr_t)gPlatformEwram, GBA_EWRAM_BASE, GBA_EWRAM_SIZE},
    [GBA_REGION_IWRAM] = {(uintptr_t)gPlatformIwram, GBA_IWRAM_BASE, GBA_IWRAM_SIZE},
    [GBA_REGION_IO] = {(uintptr_t)gPlatformIo, GBA_IO_BASE, GBA_IO_SIZE},
    [GBA_REGION_PALETTE_RAM] = {(uintptr_t)gPlatformPltt, GBA_PALETTE_RAM_BASE, GBA_PALETTE_RAM_SIZE},
    [GBA_REGION_VRAM] = {(uintptr_t)gPlatformVram, GBA_VRAM_BASE, GBA_VRAM_SIZE},
    [GBA_REGION_OAM] = {(uintptr_t)gPlatformOam, GBA_OAM_BASE, GBA_OAM_SIZE},
    [GBA_REGION_SRAM] = {(uintptr_t)gPlatformFlash, GBA_SRAM_BASE, GBA_SRAM_SIZE},
};

enum gba_region gba_memmap_region_of(uintptr_t address, size_t length)
{
    if (length == 0 || address + length < address)
        return GBA_REGION_NONE;
    for (int region = GBA_REGION_NONE + 1; region < GBA_REGION_COUNT; region++) {
        const struct gba_region_info *info = &regions[region];
        if (address >= info->base && address + length <= info->base + info->size)
            return (enum gba_region)region;
    }
    return GBA_REGION_NONE;
}

void *gba_memmap_host(uint32_t gba_address, size_t length)
{
    for (int region = GBA_REGION_NONE + 1; region < GBA_REGION_COUNT; region++) {
        const struct gba_region_info *info = &regions[region];
        if (gba_address >= info->gba_base && length <= info->size
            && gba_address - info->gba_base <= info->size - length)
            return (void *)(info->base + (gba_address - info->gba_base));
    }
    return NULL;
}
