/*
 * flash.h: the cartridge's 1 Mbit flash chip and its save file.
 *
 * flash.c stands in for pret's flash driver (src/agb_flash*.c, which the
 * native build does not link): the same functions over a 128 KiB host image
 * (gPlatformFlash) in the exact GBA layout, persisted as a raw .sav file,
 * the format mGBA reads and writes.
 */
#ifndef FLASH_H
#define FLASH_H

#include <stdbool.h>

/* Loads the save file at path (128 KiB) or, if there is none, starts with
 * an erased chip. First recovers from a flush that a crash interrupted
 * (path.tmp left behind). 0, or -1 for a file of another size or an error. */
int flash_init(const char *path);

/* Writes the image to the save file if the game changed it, atomically even
 * on FAT (temporary file, fsync, remove, rename). 0, or -1 on failure. */
int flash_flush(void);

/* The save file when none is given: $ESMERALDA_SAVE, else emerald.sav beside
 * the executable (argv0 where the host cannot say where that is). */
const char *flash_default_path(const char *argv0);

#endif /* FLASH_H */
