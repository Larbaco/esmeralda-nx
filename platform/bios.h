/*
 * bios.h: the GBA BIOS's SWI functions, as C functions.
 *
 * Stands in for the 16 KiB BIOS ROM at 00000000h and the SWI calls into it
 * (GBATEK "BIOS Functions", https://problemkaputt.de/gbatek.htm#biosfunctions).
 * On the GBA, expansion's libagbsyscall stubs load arguments into r0-r3 and
 * execute "svc #n"; the native link substitutes these functions for those
 * stubs: every name, parameter list and return type below is the one
 * include/gba/syscall.h declares (or, for the functions syscall.h does not
 * declare, the name libagbsyscall/libagbsyscall.s exports), so no expansion
 * header changes. platform/test/test_bios.c includes both headers in one
 * translation unit, so the compiler proves the declarations agree.
 *
 * This header does not include expansion's headers (docs/ARCHITECTURE.md).
 * The structs the game passes are only declared here; the implementation
 * reads and writes them at the byte offsets GBATEK gives, and the tests
 * assert that expansion's definitions have those offsets. Include this header
 * before <gba/syscall.h>, or where MODERN is 0: under MODERN, syscall.h makes
 * CpuSet and CpuFastSet function-like macros.
 *
 * The implementation is split by GBATEK's groups:
 *   bios_arith.c       Div, Sqrt, ArcTan2
 *   bios_affine.c      BgAffineSet, ObjAffineSet
 *   bios_memory.c      CpuSet, CpuFastSet
 *   bios_decompress.c  LZ77UnComp*, RLUnComp*
 *   bios_control.c     resets, halts, the frame hook, MultiBoot
 *   bios_stream.c      the decompressors' header and writers
 *   bios_internal.c    helpers shared by the files above (bios_internal.h)
 * Written from GBATEK, tonc ("BIOS calls",
 * https://www.coranac.com/tonc/text/swi.htm) and expansion's own m4a.c; no
 * reference port's or emulator's BIOS code was read (docs/C-RULES.md,
 * licensing). Where GBATEK leaves a behaviour open, the function's comment
 * below says what this implementation does; ArcTan's coefficients are the
 * one fact not taken from those sources (bios_arith.c says where from).
 *
 * Not provided: the BIOS sound driver (SWI 1Ah-1Eh, 20h-24h, 28h-2Ah:
 * SoundDriverInit and the rest, MusicPlayer*), which expansion replaces with
 * its own m4a engine and never calls; GetBiosChecksum, HardReset and
 * CustomHalt, which libagbsyscall does not export. A game reference to one of
 * them fails the native link.
 *
 * Validation. Every byte range a call reads or writes whose length comes
 * from the game (a count, a header, an unpack length) is checked with
 * transfer_bounds_ok() (transfer_bounds.h) before any byte is touched; a
 * refused call prints one line naming the function and the range to stderr
 * and does nothing. transfer_bounds_init() must have run (main does it).
 * Alignment is NOT checked: GBATEK requires 4-byte (or 2-byte) aligned
 * addresses for CpuSet, CpuFastSet, BitUnPack and the "Vram" decompressors,
 * and the hardware ignores the low address bits, but expansion compiles the
 * GBA build with -mabi=apcs-gnu, which pads every struct to 4-byte alignment,
 * and the native ABI does not, so native callers legitimately pass 2-byte and
 * 1-byte aligned addresses (CpuFastFill(..., gSaveBlock1Ptr->pcItems)).
 * Masking the low bits natively would write the neighbouring bytes, so every
 * unit is copied with memcpy at the address given.
 *
 * Host assumptions: little-endian, as the GBA is (bios_internal.h asserts
 * it); two's complement int32_t (guaranteed by <stdint.h>). No floating
 * point: the BIOS has none, and every fixed-point value here has an explicit
 * width.
 */
#ifndef BIOS_H
#define BIOS_H

#include <setjmp.h>
#include <stddef.h>
#include <stdint.h>

/* The game's structs, defined in expansion's include/gba/types.h,
 * include/gba/multiboot.h, include/gba/m4a_internal.h and src/assertf.c. */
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

/* Starts the module. run_frame is what VBlankIntrWait and SoftReset call to let one frame pass (main passes the frame
 * loop's step, which renders, runs the timers and dispatches VBlank, whose
 * handler ORs the flag into INTR_CHECK). NULL is allowed: then those calls
 * let no frame pass (tests). Forgets any reset target. Always returns
 * BIOS_OK. */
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
 * GBATEK's bug note says. Registers: bit 7 zeroes the LCD, DMA, timer,
 * KEYCNT and IE/IF/WAITCNT/IME registers, but not the read-only VCOUNT,
 * KEYINPUT or DISPSTAT bits 0-2 (writes to them do nothing on hardware;
 * natively the frame loop and input own them), nor POSTFLG/HALTCNT; bit 6
 * zeroes 4000060h-40000A7h except SOUNDBIAS (the BIOS's SoundBias owns it;
 * GBATEK gives no reset value); bit 5 zeroes the SIO registers and sets RCNT
 * to 8000h ("switches to general purpose mode"). GBATEK's "LSBs of SIODATA32
 * are always destroyed" is not reproduced: it names no value. */
void RegisterRamReset(uint32_t resetFlags);

/* ---- Halt functions (GBATEK "BIOS Halt Functions") -------------------- */

/* SWI 05h: IntrWait(1, V-Blank). The frame boundary: calls the frame hook
 * until INTR_CHECK (3007FF8h) has the V-Blank bit, then clears it. */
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

/* SWI 0Eh. For each of count 20-byte source entries (s32 texX, s32 texY,
 * 8 fractional bits; s16 scrX, scrY; s16 sx, sy, 8 fractional bits; u16
 * alpha) writes one 16-byte destination entry (s16 pa, pb, pc, pd; s32 dx,
 * dy, 8 fractional bits):
 *   pa = sx*cos(a), pb = -sx*sin(a), pc = sy*sin(a), pd = sy*cos(a)
 *   dx = texX - (pa*scrX + pb*scrY), dy = texY - (pc*scrX + pd*scrY)
 * (the matrix and its sign convention are tonc's, "BIOS calls", eq. 17.1).
 * The angle uses only alpha's upper 8 bits (GBATEK). sin and cos come from a
 * 256-entry table in 1.14 fixed point; each matrix element is the product
 * shifted right 14 (rounding toward minus infinity), so 0, 90, 180 and 270
 * degrees are exact. dx and dy use those shifted elements, so the screen
 * point (scrX, scrY) maps exactly to (texX, texY). count <= 0 does nothing. */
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
