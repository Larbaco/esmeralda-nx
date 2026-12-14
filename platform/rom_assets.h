/*
 * rom_assets.h: the binary assets a from-ROM build copies from the ROM at
 * boot (docs/DISTRIBUTION.md, D1).
 */
#ifndef ROM_ASSETS_H
#define ROM_ASSETS_H

#include <stddef.h>
#include <stdint.h>

/* Copies every registered asset from the verified ROM image into its
 * object. Returns the number of assets, or -1 if a site lies outside the
 * image (a table that does not describe this ROM); *bytes gets the total.
 * A build with assets compiled in has no sites and returns 0. */
int rom_assets_fill(const uint8_t *rom, size_t rom_size, size_t *bytes);

#endif /* ROM_ASSETS_H */
