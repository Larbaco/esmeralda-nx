/*
 * gba_memmap.h: the GBA memory map in the native process.
 *
 * Adapted for esmeralda-nx from uehlbran/pokeemerald-expansion-native
 * (MIT, scoped; THIRD_PARTY.md), platform/gba_memmap.h. There the regions
 * sat at their GBA addresses in a non-PIE executable. Here (D1,
 * docs/DECISIONS.md) the executable is relocatable and every region is a host
 * array (memory.c), declared for the game in pret's
 * include/platform/native.h.
 *
 * Two kinds of address meet here:
 *  - GBA_*_BASE are GBA addresses (GBATEK "GBA Memory Map"). Modules that
 *    compute addresses the way the hardware does (the PPU) use them, and
 *    gba_memmap_host() turns one into the host byte it names.
 *  - Everything the game hands the platform is a host pointer. The region
 *    bases in gba_memmap_info() and the ranges gba_memmap_region_of() and
 *    gba_memmap_contains() take are host addresses.
 */
#ifndef GBA_MEMMAP_H
#define GBA_MEMMAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* GBATEK "GBA Memory Map". */
#define GBA_EWRAM_BASE UINT32_C(0x02000000)
#define GBA_EWRAM_SIZE UINT32_C(0x00040000)
#define GBA_IWRAM_BASE UINT32_C(0x03000000)
#define GBA_IWRAM_SIZE UINT32_C(0x00008000)
#define GBA_IO_BASE UINT32_C(0x04000000)
#define GBA_IO_SIZE UINT32_C(0x00000400)
#define GBA_PALETTE_RAM_BASE UINT32_C(0x05000000)
#define GBA_PALETTE_RAM_SIZE UINT32_C(0x00000400)
#define GBA_VRAM_BASE UINT32_C(0x06000000)
#define GBA_VRAM_SIZE UINT32_C(0x00018000)
#define GBA_OAM_BASE UINT32_C(0x07000000)
#define GBA_OAM_SIZE UINT32_C(0x00000400)
/* Emerald's 1 Mbit flash, both 64K banks contiguous (flash.c). */
#define GBA_SRAM_BASE UINT32_C(0x0E000000)
#define GBA_SRAM_SIZE UINT32_C(0x00020000)

/* I/O registers more than one module reads, as offsets from GBA_IO_BASE.
 * GBATEK "GBA Sound Control Registers": SOUNDCNT_H, SOUNDCNT_X. */
#define GBA_SOUNDCNT_H_OFFSET UINT32_C(0x082)
#define GBA_SOUNDCNT_X_OFFSET UINT32_C(0x084)

/* The host objects (memory.c; the game sees the same names through
 * include/platform/native.h). */
extern unsigned char gPlatformEwram[GBA_EWRAM_SIZE];
extern unsigned char gPlatformIwram[GBA_IWRAM_SIZE];
extern unsigned char gPlatformIo[GBA_IO_SIZE];
extern unsigned char gPlatformPltt[GBA_PALETTE_RAM_SIZE];
extern unsigned char gPlatformVram[GBA_VRAM_SIZE];
extern unsigned char gPlatformOam[GBA_OAM_SIZE];
extern unsigned char gPlatformFlash[GBA_SRAM_SIZE];

enum gba_region {
    GBA_REGION_NONE = 0,
    GBA_REGION_EWRAM,
    GBA_REGION_IWRAM,
    GBA_REGION_IO,
    GBA_REGION_PALETTE_RAM,
    GBA_REGION_VRAM,
    GBA_REGION_OAM,
    GBA_REGION_SRAM,
    GBA_REGION_COUNT
};

struct gba_region_info {
    uintptr_t base;    /* host address of the first byte */
    uint32_t gba_base; /* GBA address of the first byte */
    size_t size;
    const char *name;
};

/* True if [address, address + length) lies inside region (host addresses).
 * False for length 0 and for a range that wraps. */
bool gba_memmap_contains(uintptr_t address, size_t length, enum gba_region region);

/* The one region holding all of [address, address + length) (host
 * addresses), or GBA_REGION_NONE. */
enum gba_region gba_memmap_region_of(uintptr_t address, size_t length);

/* The region's bases, size and name; NULL for GBA_REGION_NONE. */
const struct gba_region_info *gba_memmap_info(enum gba_region region);

/* The host byte at a GBA address, or NULL if no region holds
 * [gba_address, gba_address + length). */
void *gba_memmap_host(uint32_t gba_address, size_t length);

/* An I/O register at `offset` from GBA_IO_BASE. */
static inline volatile uint8_t *gba_io_u8(uint32_t offset)
{
    return (volatile uint8_t *)(gPlatformIo + offset);
}

static inline volatile uint16_t *gba_io_u16(uint32_t offset)
{
    return (volatile uint16_t *)(void *)(gPlatformIo + offset);
}

static inline volatile uint32_t *gba_io_u32(uint32_t offset)
{
    return (volatile uint32_t *)(void *)(gPlatformIo + offset);
}

#endif /* GBA_MEMMAP_H */
