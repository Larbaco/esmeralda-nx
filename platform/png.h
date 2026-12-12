/*
 * png.h: write a BGR555 frame as an 8-bit RGB PNG (screenshots).
 */
#ifndef PNG_WRITE_H
#define PNG_WRITE_H

#include <stdint.h>

/* 0 on success, -1 (after a message on stderr) on failure. */
int png_write_bgr555(const char *path, const uint16_t *pixels, unsigned width, unsigned height);

#endif /* PNG_WRITE_H */
