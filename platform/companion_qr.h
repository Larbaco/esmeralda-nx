/*
 * companion_qr.h: the companion app's address as a QR code, drawn by the host
 * overlay (qr_overlay.h) next to the speed digits, never through the GBA
 * screen, so it can be big enough to scan (6 pixel modules on a 720p frame).
 *
 * The OPTION menu's PORT page asks for it once a frame while its cursor is on
 * COMPANION (PlatformCompanionQrWanted, patch 0272); the game thread encodes
 * "http://A.B.C.D:PORT/?theme=auto" when the address changes (the library is
 * Project Nayuki's, MIT, platform/qrcodegen.c) and the render thread copies
 * the matrix out under a sequence counter. It shows only while the page keeps
 * asking (a few frames after the last ask) and an address exists.
 */
#ifndef COMPANION_QR_H
#define COMPANION_QR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define COMPANION_QR_MAX_SIDE 49 /* version 8 */

struct companion_qr {
    int side;                                                    /* modules per side, 0: nothing to draw */
    uint8_t dark[COMPANION_QR_MAX_SIDE * COMPANION_QR_MAX_SIDE]; /* 1: a dark module, row by row */
};

/* The QR code of text into out (ECC medium, versions 1 to 8). False when it does not fit. Pure. */
bool companion_qr_encode(const char *text, struct companion_qr *out);

/* The text a QR code of the address carries: "http://A.B.C.D:PORT/?theme=THEME" (THEME: auto, day, night or sun).
 * ip_be in network order. Returns the length, 0 if cap is too small. Pure. */
size_t companion_qr_url(uint32_t ip_be, unsigned port, const char *theme, char *out, size_t cap);

/* Game thread, once a frame while the PORT page's cursor is on COMPANION (the pret patch calls it through
 * PlatformCompanionQrWanted): wanted 0 hides it. Encodes when the address is new. Returns 1 when the code has
 * just become wanted, -1 when it has just stopped being (for the log), else 0. */
int companion_qr_wanted(bool wanted, uint32_t ip_be, unsigned port);

/* Game thread: the modules per side of the code last encoded. */
int companion_qr_side(void);

/* Any thread (the host's render): copies the QR to draw into out and returns true, or false when none is wanted now. */
bool companion_qr_current(struct companion_qr *out);

/* --companion-theme: the theme in the URL, "auto" by default. */
void companion_qr_set_theme(const char *theme);

#endif /* COMPANION_QR_H */
