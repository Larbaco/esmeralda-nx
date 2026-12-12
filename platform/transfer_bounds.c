/*
 * transfer_bounds.c: may DMA or a BIOS copy touch this host range?
 *
 * esmeralda-nx's own version of uehlbran's module of the same interface
 * (transfer_bounds.h, MIT; THIRD_PARTY.md). On the GBA every address decodes
 * to some memory; natively a wild address is a host crash or silent
 * corruption, so a range must lie in one GBA region, in the executable's
 * image (the game's globals and data, its heap gHeap included), or on the
 * main stack. A refused transfer is reported by the caller and not done.
 */
#include <stdio.h>

#include "gba_memmap.h"
#include "transfer_bounds.h"

/* No transfer may touch the first page: a NULL-based address is a bug. */
#define FIRST_PAGE_SIZE 0x1000u
/* The main thread's stack: from the address main records down this far. */
#define STACK_SPAN ((uintptr_t)8 * 1024 * 1024)

#if defined(__linux__)
/* GNU ld's symbols for the start of the image and the end of .bss. */
extern const char __executable_start[];
extern const char _end[];
#define IMAGE_KNOWN 1
#endif

static struct {
    bool ready;
    uintptr_t stack_top;
} state;

static bool range_in(uintptr_t address, size_t length, uintptr_t start, uintptr_t end)
{
    return address >= start && address <= end && length <= end - address;
}

bool transfer_bounds_ok(uintptr_t address, size_t length, enum transfer_access access)
{
    (void)access;
    if (length == 0 || address < FIRST_PAGE_SIZE || address + length < address)
        return false;
    if (gba_memmap_region_of(address, length) != GBA_REGION_NONE)
        return true;
    if (state.ready && range_in(address, length, state.stack_top - STACK_SPAN, state.stack_top))
        return true;
#ifdef IMAGE_KNOWN
    return range_in(address, length, (uintptr_t)__executable_start, (uintptr_t)_end);
#else
    return true;
#endif
}

int transfer_bounds_init(void)
{
    char here;

    state.stack_top = (uintptr_t)&here + 4096;
    state.ready = true;
    return TRANSFER_BOUNDS_OK;
}

void transfer_bounds_shutdown(void)
{
    state.ready = false;
}
