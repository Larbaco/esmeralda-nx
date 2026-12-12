/*
 * sha1.h: SHA-1 (FIPS 180-4), for the ROM gate.
 */
#ifndef SHA1_H
#define SHA1_H

#include <stddef.h>
#include <stdint.h>

void sha1(const void *data, size_t size, uint8_t digest[20]);

#endif /* SHA1_H */
