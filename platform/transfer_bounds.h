/*
 * transfer_bounds.h: may the game transfer this memory?
 *
 * Stands in for the GBA bus decoder as DMA and the BIOS copy calls meet it.
 * Used by the DMA and BIOS copy modules before they touch a range a game
 * supplied. See transfer_bounds.c for the rules and their sources.
 */
#ifndef TRANSFER_BOUNDS_H
#define TRANSFER_BOUNDS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum transfer_access { TRANSFER_READ, TRANSFER_WRITE };

enum transfer_bounds_error { TRANSFER_BOUNDS_OK = 0, TRANSFER_BOUNDS_ERR_STACK = -1 };

/* True if every byte of [address, address + length) may be accessed that way.
 * length 0 is false. Wraparound of address + length is false. Before
 * transfer_bounds_init() it is always false. */
bool transfer_bounds_ok(uintptr_t address, size_t length, enum transfer_access access);

/* Records the stack bound. Call once, on the main thread, before any
 * transfer; queries only read it afterwards. Returns TRANSFER_BOUNDS_OK. */
int transfer_bounds_init(void);

#endif /* TRANSFER_BOUNDS_H */
