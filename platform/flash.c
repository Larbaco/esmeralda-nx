/*
 * flash.c: the flash chip (flash.h) behind pret's flash driver API
 * (include/agb_flash.h, include/gba/flash_internal.h).
 *
 * GBATEK "GBA Cart Backup Flash ROM": 128 KiB as 32 sectors of 4 KiB, an
 * erased byte reads FFh, and programming only clears bits. The commands the
 * real driver sends to the chip are not needed here: each API call does
 * what the chip ends up doing.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "global.h"
#include "agb_flash.h"
#include "gba/flash_internal.h"

#include "flash.h"
#include "gba_memmap.h"
#include "host_file.h"

#define SECTOR_SIZE_BYTES 0x1000u
#define SECTOR_COUNT (GBA_SRAM_SIZE / SECTOR_SIZE_BYTES)
#define ERASED 0xFFu

/* The save seam (save_seam.c): until the converter fills the GBA-layout
 * images, a save would write the wrong layout, so writes are refused. */
bool SaveSeam_Ready(void);

static struct {
    char path[HOST_FILE_PATH_SIZE];
    bool dirty;
    bool refused_reported;
} chip;

static bool writes_allowed(void)
{
    if (SaveSeam_Ready())
        return true;
    if (!chip.refused_reported) {
        (void)fprintf(stderr, "flash: saving is disabled until the save converter is linked "
                              "(pret include/platform/save_seam.h); the save file is left as it was\n");
        chip.refused_reported = true;
    }
    return false;
}

static u8 *sector_bytes(u16 sectorNum)
{
    return gPlatformFlash + (size_t)(sectorNum % SECTOR_COUNT) * SECTOR_SIZE_BYTES;
}

static u16 ProgramByte(u16 sectorNum, u32 offset, u8 data)
{
    if (sectorNum >= SECTOR_COUNT || offset >= SECTOR_SIZE_BYTES || !writes_allowed())
        return 1;
    sector_bytes(sectorNum)[offset] &= data;
    chip.dirty = true;
    return 0;
}

static u16 EraseSector(u16 sectorNum)
{
    if (sectorNum >= SECTOR_COUNT || !writes_allowed())
        return 1;
    memset(sector_bytes(sectorNum), ERASED, SECTOR_SIZE_BYTES);
    chip.dirty = true;
    return 0;
}

static u16 ProgramSector(u16 sectorNum, u8 *src)
{
    u16 status = EraseSector(sectorNum);

    if (status == 0) {
        u8 *dst = sector_bytes(sectorNum);
        for (u32 i = 0; i < SECTOR_SIZE_BYTES; i++)
            dst[i] &= src[i];
    }
    return status;
}

static u16 EraseChip(void)
{
    if (!writes_allowed())
        return 1;
    memset(gPlatformFlash, ERASED, GBA_SRAM_SIZE);
    chip.dirty = true;
    return 0;
}

u16 (*ProgramFlashByte)(u16, u32, u8) = ProgramByte;
u16 (*ProgramFlashSector)(u16, u8 *) = ProgramSector;
u16 (*EraseFlashChip)(void) = EraseChip;
u16 (*EraseFlashSector)(u16) = EraseSector;

u16 IdentifyFlash(void)
{
    return 0; /* the chip answered */
}

u16 SetFlashTimerIntr(u8 timerNum, void (**intrFunc)(void))
{
    (void)timerNum;
    (void)intrFunc;
    return 0; /* no time-outs: every operation completes at once */
}

void ReadFlash(u16 sectorNum, u32 offset, u8 *dest, u32 size)
{
    if (sectorNum >= SECTOR_COUNT || offset > SECTOR_SIZE_BYTES * (SECTOR_COUNT - sectorNum)
        || size > SECTOR_SIZE_BYTES * (SECTOR_COUNT - sectorNum) - offset) {
        (void)fprintf(stderr, "flash: ReadFlash(%u, %u, %u) outside the chip; filled with FFh\n", sectorNum,
                      (unsigned)offset, (unsigned)size);
        memset(dest, ERASED, size);
        return;
    }
    memcpy(dest, sector_bytes(sectorNum) + offset, size);
}

u32 ProgramFlashSectorAndVerify(u16 sectorNum, u8 *src)
{
    if (ProgramSector(sectorNum, src) != 0)
        return 1;
    return memcmp(sector_bytes(sectorNum), src, SECTOR_SIZE_BYTES) == 0 ? 0 : 1;
}

int flash_init(const char *path)
{
    int fd;
    ptrdiff_t got = 0;

    memset(gPlatformFlash, ERASED, GBA_SRAM_SIZE);
    chip.dirty = false;
    chip.path[0] = '\0';
    if (path == NULL)
        return 0;
    if (strlen(path) + 5 >= sizeof chip.path) {
        (void)fprintf(stderr, "flash: save path too long\n");
        return -1;
    }
    strcpy(chip.path, path);
    fd = host_file_open(path, O_RDONLY);
    if (fd < 0)
        return errno == ENOENT ? 0 : -1;
    for (;;) {
        ptrdiff_t n = host_file_read(fd, gPlatformFlash + got, GBA_SRAM_SIZE - (size_t)got);
        if (n <= 0)
            break;
        got += n;
    }
    (void)close(fd);
    if (got != (ptrdiff_t)GBA_SRAM_SIZE) {
        (void)fprintf(stderr, "flash: %s is %td bytes, not a 128 KiB flash save\n", path, got);
        memset(gPlatformFlash, ERASED, GBA_SRAM_SIZE);
        chip.path[0] = '\0';
        return -1;
    }
    return 0;
}

int flash_flush(void)
{
    char temp[HOST_FILE_PATH_SIZE + sizeof ".tmp"];
    int fd;

    if (!chip.dirty || chip.path[0] == '\0')
        return 0;
    (void)snprintf(temp, sizeof temp, "%s.tmp", chip.path);
    fd = host_file_open(temp, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0 || host_file_write_all(fd, gPlatformFlash, GBA_SRAM_SIZE) != 0 || host_file_sync(fd) != 0) {
        if (fd >= 0)
            (void)close(fd);
        (void)fprintf(stderr, "flash: could not write %s\n", temp);
        return -1;
    }
    (void)close(fd);
    if (host_file_replace(temp, chip.path) != 0) {
        (void)fprintf(stderr, "flash: could not rename %s to %s\n", temp, chip.path);
        return -1;
    }
    (void)host_file_sync_directory_of(chip.path);
    chip.dirty = false;
    return 0;
}
