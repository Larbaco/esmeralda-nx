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
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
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

static struct {
    char path[HOST_FILE_PATH_SIZE];
    bool dirty;
    const char *fault; /* ESMERALDA_SAVE_FAULT, for tests: see fault_point */
} chip;

/* Fault injection for tests (tools/check-saves.sh): ESMERALDA_SAVE_FAULT=step
 * kills the process at that step of flash_flush, as a crash or power loss
 * would. */
static void fault_point(const char *step)
{
    if (chip.fault != NULL && strcmp(chip.fault, step) == 0) {
        (void)fprintf(stderr, "flash: ESMERALDA_SAVE_FAULT=%s, killing the process\n", step);
        (void)raise(SIGKILL);
    }
}

static u8 *sector_bytes(u16 sectorNum)
{
    return gPlatformFlash + (size_t)(sectorNum % SECTOR_COUNT) * SECTOR_SIZE_BYTES;
}

static u16 ProgramByte(u16 sectorNum, u32 offset, u8 data)
{
    if (sectorNum >= SECTOR_COUNT || offset >= SECTOR_SIZE_BYTES)
        return 1;
    sector_bytes(sectorNum)[offset] &= data;
    chip.dirty = true;
    return 0;
}

static u16 EraseSector(u16 sectorNum)
{
    if (sectorNum >= SECTOR_COUNT)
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

/* path's temporary file: path plus ".tmp". */
static void temp_path(char *out, size_t size, const char *path)
{
    (void)snprintf(out, size, "%s.tmp", path);
}

/* A flush that stopped part way leaves path.tmp (flash_flush). With path
 * still there, the crash came before the old file was removed: path is the
 * last complete save and the temporary is dropped. Without path, the crash
 * came between the remove and the rename, after the temporary was synced:
 * it is the newest save and becomes path. Only a whole image counts, since a
 * first save that stopped while writing it leaves a short temporary. */
static int recover_interrupted_flush(const char *path)
{
    char temp[HOST_FILE_PATH_SIZE + sizeof ".tmp"];
    uint64_t size;

    temp_path(temp, sizeof temp, path);
    if (host_file_size(temp, &size) != 0)
        return 0;
    if (host_file_size(path, &size) != 0 && errno == ENOENT && host_file_size(temp, &size) == 0
        && size == GBA_SRAM_SIZE) {
        (void)fprintf(stderr, "flash: recovering %s from an interrupted save\n", temp);
        if (host_file_rename(temp, path) != 0)
            return -1;
        (void)host_file_sync_directory_of(path);
        return 0;
    }
    (void)fprintf(stderr, "flash: dropping %s left by an interrupted save\n", temp);
    return host_file_remove(temp);
}

int flash_init(const char *path)
{
    int fd;
    ptrdiff_t got = 0;

    memset(gPlatformFlash, ERASED, GBA_SRAM_SIZE);
    chip.dirty = false;
    chip.path[0] = '\0';
    chip.fault = getenv("ESMERALDA_SAVE_FAULT");
    if (path == NULL)
        return 0;
    if (strlen(path) + 5 >= sizeof chip.path) {
        (void)fprintf(stderr, "flash: save path too long\n");
        return -1;
    }
    strcpy(chip.path, path);
    if (recover_interrupted_flush(path) != 0) {
        (void)fprintf(stderr, "flash: could not clean up after an interrupted save of %s: %s\n", path,
                      strerror(errno));
        return -1;
    }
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

/* Atomic on a FAT volume too, where rename cannot replace a file: the image
 * goes to path.tmp and is synced, then path is removed and path.tmp renamed
 * to it. A crash at any step leaves a whole save, path or path.tmp, which
 * flash_init recovers. */
int flash_flush(void)
{
    char temp[HOST_FILE_PATH_SIZE + sizeof ".tmp"];
    int fd;

    if (!chip.dirty || chip.path[0] == '\0')
        return 0;
    temp_path(temp, sizeof temp, chip.path);
    fd = host_file_open(temp, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0 || host_file_write_all(fd, gPlatformFlash, GBA_SRAM_SIZE) != 0 || host_file_sync(fd) != 0) {
        if (fd >= 0)
            (void)close(fd);
        (void)fprintf(stderr, "flash: could not write %s\n", temp);
        return -1;
    }
    (void)close(fd);
    fault_point("temp-written");
    if (host_file_remove(chip.path) != 0) {
        (void)fprintf(stderr, "flash: could not remove %s to replace it\n", chip.path);
        return -1;
    }
    fault_point("old-removed");
    if (host_file_rename(temp, chip.path) != 0) {
        (void)fprintf(stderr, "flash: could not rename %s to %s\n", temp, chip.path);
        return -1;
    }
    (void)host_file_sync_directory_of(chip.path);
    chip.dirty = false;
    return 0;
}

const char *flash_default_path(const char *argv0)
{
    static char path[HOST_FILE_PATH_SIZE];
    const char *env = getenv("ESMERALDA_SAVE");
    const char *slash;
    ptrdiff_t length = -1;

    if (env != NULL && env[0] != '\0')
        return env;
#if defined(__linux__)
    length = readlink("/proc/self/exe", path, sizeof path - 1);
    if (length >= 0)
        path[length] = '\0';
#endif
    if (length < 0 && argv0 != NULL && strlen(argv0) < sizeof path)
        strcpy(path, argv0);
    else if (length < 0)
        path[0] = '\0';
    slash = strrchr(path, '/');
    if (slash == NULL)
        return "emerald.sav";
    length = slash - path + 1;
    if ((size_t)length + sizeof "emerald.sav" > sizeof path)
        return "emerald.sav";
    strcpy(path + length, "emerald.sav");
    return path;
}
