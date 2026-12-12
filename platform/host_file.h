/*
 * host_file.h: the few file and clock calls the copied rtc modules need.
 *
 * esmeralda-nx's POSIX version of the interface of uehlbran's
 * platform/host_file.h (MIT; THIRD_PARTY.md), cut to what rtc.c and
 * rtc_offset_store.c and audio_dump.c call. Also used by flash.c.
 */
#ifndef HOST_FILE_H
#define HOST_FILE_H

#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

#define HOST_FILE_PATH_SIZE 4096u

/* open(2) with O_CLOEXEC added, mode 0644 for a new file; -1 on failure. */
int host_file_open(const char *path, int flags);
/* read(2), retried on EINTR. */
ptrdiff_t host_file_read(int descriptor, void *buffer, size_t size);
/* Writes all of bytes; 0, or -1 on failure. */
int host_file_write_all(int descriptor, const void *bytes, size_t size);
/* lseek(2) to offset from the start; 0 or -1. */
int host_file_seek(int descriptor, uint64_t offset);
/* close(2); 0 or -1. */
int host_file_close(int descriptor);
/* fsync(2); 0 or -1. */
int host_file_sync(int descriptor);
/* unlink(2); a missing file is success. 0 or -1. */
int host_file_remove(const char *path);
/* rename(2) to a path that does not exist (all a FAT volume allows); 0 or -1. */
int host_file_rename(const char *from, const char *path);
/* *size of the file at path; 0, or -1 (errno ENOENT when it is missing). */
int host_file_size(const char *path, uint64_t *size);
/* Syncs the directory holding path, so a rename is durable; 0 or -1.
 * On the Switch, where a directory cannot be opened, it does nothing: the
 * SD card's FAT entries are written when the file is closed. */
int host_file_sync_directory_of(const char *path);
/* localtime_r of seconds since the epoch; 0 or -1. */
int host_file_local_time(int64_t seconds, struct tm *out);

#endif /* HOST_FILE_H */
