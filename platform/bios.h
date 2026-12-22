/*
 * bios.h: the GBA BIOS's SWI functions, as C functions.
 *
 * Stands in for the 16 KiB BIOS ROM at 00000000h and the SWI calls into it
 * (GBATEK "BIOS Functions", https://problemkaputt.de/gbatek.htm#biosfunctions).
 * Every name, parameter list and return type below is the one
 * include/gba/syscall.h declares, so the game's headers do not change. This
 * header does not include them: the structs the game passes are only declared
 * here, and the implementation reads and writes them at the byte offsets
 * GBATEK gives. Include it before <gba/syscall.h>, or where MODERN is 0: under
 * MODERN, syscall.h makes CpuSet and CpuFastSet function-like macros.
 *
 * Written from GBATEK and tonc ("BIOS calls",
 * https://www.coranac.com/tonc/text/swi.htm); no reference port's or
 * emulator's BIOS code was read. Where GBATEK leaves a behaviour open, the
 * function's comment says what this implementation does.
 *
 * Not provided: the BIOS sound driver (the game's own m4a engine replaces it)
 * and every SWI the game does not call. A game reference to one of them fails
 * the native link.
 *
 * Validation. Every byte range a call reads or writes whose length comes
 * from the game (a count, a header) is checked with transfer_bounds_ok()
 * before any byte is touched; a refused call prints one line naming the
 * function and the range to stderr and does nothing. transfer_bounds_init()
 * must have run (main does it). Alignment is NOT checked: GBATEK requires
 * aligned addresses for CpuSet, CpuFastSet and the "Vram" decompressors, but
 * the GBA build pads every struct to 4-byte alignment and the native ABI
 * does not, so native callers legitimately pass 2-byte and 1-byte aligned
 * addresses (CpuFastFill(..., gSaveBlock1Ptr->pcItems)). Every unit is copied
 * with memcpy at the address given.
 *
 * Host: little-endian, as the GBA is (bios_internal.h asserts it). No
 * floating point: the BIOS has none.
 */
#ifndef BIOS_H
#define BIOS_H

#include <setjmp.h>
#include <stddef.h>
#include <stdint.h>

/* The game's structs, defined in include/gba/types.h and include/gba/multiboot.h. */
struct BgAffineSrcData;
struct BgAffineDstData;
struct ObjAffineSrcData;
struct MultiBootParam;

enum bios_error {
    BIOS_OK = 0,
    BIOS_ERR_RANGE = -1,  /* transfer_bounds refused a source or destination range */
    BIOS_ERR_HEADER = -2, /* a stream's header names another format */
    BIOS_ERR_STREAM = -3  /* malformed: a back-reference before the output */
};

/* ---- Control surface for the frame loop ------------------------------- */

/* Starts the module. run_frame is what VBlankIntrWait and SoftReset call to
 * let one frame pass (main passes the frame loop's step, which renders, runs
 * the timers and dispatches VBlank, whose handler ORs the flag into
 * INTR_CHECK). NULL: those calls let no frame pass. Forgets any reset target.
 * Always returns BIOS_OK. */
int bios_init(void (*run_frame)(void));

/* The jmp_buf SoftReset longjmps to (with BIOS_RESET_JUMP_VALUE) after
 * clearing what the BIOS clears. main calls setjmp on it before entering
 * AgbMain; setjmp returning BIOS_RESET_JUMP_VALUE means the game reset. NULL
 * forgets it. The buffer must outlive every SoftReset call. */
#define BIOS_RESET_JUMP_VALUE 1
void bios_set_reset_target(jmp_buf *target);

/* ---- Reset functions (GBATEK "BIOS Reset Functions") ------------------ */

/* RESET_* flags for RegisterRamReset and SoftReset; the values
 * are GBATEK's bit numbers and equal include/gba/syscall.h's. */
#define BIOS_RESET_EWRAM UINT32_C(0x01)      /* bit 0: 256K on-board WRAM */
#define BIOS_RESET_IWRAM UINT32_C(0x02)      /* bit 1: 32K on-chip WRAM, except the last 200h bytes */
#define BIOS_RESET_PALETTE UINT32_C(0x04)    /* bit 2 */
#define BIOS_RESET_VRAM UINT32_C(0x08)       /* bit 3 */
#define BIOS_RESET_OAM UINT32_C(0x10)        /* bit 4: zero-filled (does not disable OBJs) */
#define BIOS_RESET_SIO_REGS UINT32_C(0x20)   /* bit 5: SIO registers; RCNT to general-purpose mode */
#define BIOS_RESET_SOUND_REGS UINT32_C(0x40) /* bit 6 */
#define BIOS_RESET_REGS UINT32_C(0x80)       /* bit 7: every other register */

/* libagbsyscall's SoftReset: IME = 0, RegisterRamReset(resetFlags), then SWI
 * 00h, which clears 3007E00h-3007FFFh and restarts the game. Natively the
 * restart is a longjmp to the reset target; with no target it prints and
 * returns to its caller.
 *
 * One frame passes first, after IME is cleared and before anything else is
 * (the frame hook is called once). On the GBA the reset takes no time, but
 * KEYINPUT follows the buttons all the while; natively it is written once a
 * frame (frame.h, step 6). Without a frame here the game that A+B+Start+Select
 * restarted would read the four still held at its first ReadKeys and reset
 * again, for ever, with no frame in which the player's release, or a replay's,
 * could be seen. With one, holding the keys resets once a frame until they
 * are let go, as holding them does on the GBA. */
void SoftReset(uint32_t resetFlags);

/* SWI 01h. Clears the regions and resets the I/O registers resetFlags names
 * (BIOS_RESET_*), and always sets DISPCNT to 0080h (forced blank), as
 * GBATEK's bug note says. Not reset: the read-only VCOUNT, KEYINPUT and
 * DISPSTAT bits 0-2 (natively the frame loop and input own them), POSTFLG,
 * HALTCNT, and SOUNDBIAS. RCNT becomes 8000h ("general purpose mode").
 * GBATEK's "LSBs of SIODATA32 are always destroyed" is not reproduced: it
 * names no value. */
void RegisterRamReset(uint32_t resetFlags);

/* ---- Halt functions (GBATEK "BIOS Halt Functions") -------------------- */

/* SWI 05h: IntrWait(1, V-Blank). The frame boundary: sets IME to 1, drops a
 * V-Blank already pending in INTR_CHECK (3007FF8h), calls the frame hook until
 * a new one is there, then clears it. Without a hook it returns at once. */
void VBlankIntrWait(void);

/* ---- Arithmetic (GBATEK "BIOS Arithmetic Functions") ------------------ */

/* SWI 06h: the quotient, truncated toward zero (GBATEK: -1234 / 10 gives
 * -123). INT32_MIN / -1 wraps as the 32-bit hardware does. Division by zero
 * hangs the BIOS ("usually gets caught in an endless loop"); here the result is
 * 0 and the first such call prints one line to stderr. */
int32_t Div(int32_t num, int32_t denom);

/* SWI 08h: floor of the square root, so Sqrt(2) = 1 and Sqrt(FFFFFFFFh) =
 * FFFFh. */
uint16_t Sqrt(uint32_t num);

/* SWI 0Ah. The angle of the vector (x, y), 0000h-FFFFh for 0 <= theta < 2*pi
 * (4000h = pi/2). x and y are any s16 (only their ratio matters). The octant
 * is chosen from the signs and from |x| versus |y| so that the polynomial BIOS
 * ArcTan only ever sees a ratio of magnitude <= 1, where it is accurate.
 * (0, 0) gives 0. */
uint16_t ArcTan2(int16_t x, int16_t y);

/* ---- Rotation/scaling (GBATEK "BIOS Rotation/Scaling Functions") ------ */

/* SWI 0Eh. For each of count 20-byte source entries writes one 16-byte
 * destination entry (the layouts and the matrix, tonc's eq. 17.1, are in
 * bios_affine.c). The angle uses only alpha's upper 8 bits (GBATEK).
 * count <= 0 does nothing. */
void BgAffineSet(struct BgAffineSrcData *src, struct BgAffineDstData *dest, int32_t count);

/* SWI 0Fh. For each of count source entries (s16 sx, sy; u16 alpha; entries
 * 8 bytes apart, word-aligned as tonc's ObjAffineSource is) writes pa, pb,
 * pc, pd as BgAffineSet computes them, each offset bytes after the last
 * (2 = contiguous, 8 = OAM); the next entry's pa goes 4*offset bytes on.
 * count <= 0 does nothing; a negative offset is refused. */
void ObjAffineSet(struct ObjAffineSrcData *src, void *dest, int32_t count, int32_t offset);

/* ---- Memory copy (GBATEK "BIOS Memory Copy") -------------------------- */

/* The control word of CpuSet and CpuFastSet (GBATEK; equal to syscall.h's
 * CPU_SET_* and CPU_FAST_SET_*). Bits 21-23, 25 and 27-31 are ignored. */
#define BIOS_CPU_SET_COUNT_MASK UINT32_C(0x001FFFFF) /* bits 0-20: unit count */
#define BIOS_CPU_SET_SRC_FIXED UINT32_C(0x01000000)  /* bit 24: fill with the first unit */
#define BIOS_CPU_SET_32BIT UINT32_C(0x04000000)      /* bit 26: 32-bit units (CpuSet only) */

/* SWI 0Bh. Copies or fills count 16-bit (or, with bit 26, 32-bit) units,
 * forward one unit at a time, so an overlapping copy to a higher address
 * repeats the first units, as the hardware's LDRH/STRH loop does. Count 0
 * does nothing. */
void CpuSet(const void *src, void *dest, uint32_t control);

/* SWI 0Ch. Copies or fills 32-bit words in blocks of 8 (32 bytes); the count
 * is rounded up to a multiple of 8 words, and the extra words ARE copied, as
 * on the GBA. A copy moves each 32-byte block through a buffer (LDMIA then
 * STMIA). Bit 26 is ignored. If the rounded range does not fit, nothing is
 * copied. */
void CpuFastSet(const void *src, void *dest, uint32_t control);

/* ---- Decompression (GBATEK "BIOS Decompression Functions") ------------ */

/* Every stream starts with a 32-bit header: bits 4-7 the type (LZ77 1,
 * run-length 3), bits 8-31 the decompressed size in bytes. A header naming
 * another type is refused (BIOS_ERR_HEADER): GBATEK says the type "must be"
 * that value and does not say whether the BIOS checks it. The destination
 * range [dest, dest + size) is validated before anything is written; output
 * stops at exactly size bytes, even in the middle of a block. A size of 0
 * writes nothing. The stream is trusted as the hardware trusts it: the header
 * gives no input length.
 *
 * "Wram" variants write bytes. "Vram" variants write 16-bit units, never a
 * byte: a byte is held until its partner arrives and the pair is written at
 * dest + 2k. So, as GBATEK warns, an LZ77 back-reference with disp 0 read at
 * an odd output position reads the destination's old byte (the newest byte
 * is still held), and an odd size leaves the last byte unwritten. */
enum bios_write_width {
    BIOS_WRITE_8BIT, /* the "Wram" variants */
    BIOS_WRITE_16BIT /* the "Vram" variants */
};

/* SWI 11h/12h: LZ77. A back-reference reaching before dest is
 * BIOS_ERR_STREAM (the hardware would read whatever memory precedes it). */
void LZ77UnCompWram(const uint32_t *src, void *dest);
void LZ77UnCompVram(const uint32_t *src, void *dest);

/* SWI 14h/15h: run-length. */
void RLUnCompWram(const uint32_t *src, void *dest);
void RLUnCompVram(const uint32_t *src, void *dest);

/* ---- Multi Boot (GBATEK "BIOS Multi Boot") ---------------------------- */

/* SWI 25h. There is no link port natively, so the transfer fails: returns 1
 * ("1=failed") without touching mp. */
int MultiBoot(struct MultiBootParam *mp);

#endif /* BIOS_H */
