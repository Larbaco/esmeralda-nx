/*
 * host_file.h: the few file and clock calls the copied rtc modules need.
 *
 * esmeralda-nx's POSIX version of the interface of uehlbran's
 * platform/host_file.h (MIT; THIRD_PARTY.md), cut to what rtc.c and
 * rtc_offset_store.c and audio_dump.c call. Also used by flash.c and
 * settings.c, which keep their files with host_file_replace.
 */
#ifndef HOST_FILE_H
#define HOST_FILE_H

#include <fcntl.h>
#include <stdbool.h>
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
/* Replaces the file at path with bytes, atomically on a FAT volume too,
 * where rename cannot replace a file: bytes go to path.tmp and are synced,
 * then path is removed and path.tmp renamed to it. A crash at any step
 * leaves a whole file, path or path.tmp, which host_file_recover finds.
 * step, when given, runs after the temporary is written ("temp-written")
 * and after path is removed ("old-removed"), for fault-injection tests.
 * 0, or -1 with the step that failed on stderr. */
int host_file_replace(const char *path, const void *bytes, size_t size, void (*step)(const char *name));
/* Before reading path: finishes or drops a host_file_replace a crash
 * interrupted. With path still there, the crash came before it was removed:
 * path is the last whole file and path.tmp is dropped. Without path, the
 * crash came between the remove and the rename and path.tmp becomes path,
 * if whole(path.tmp) says it was written in full (a first write leaves no
 * path either). 0, or -1 on a file error. */
int host_file_recover(const char *path, bool (*whole)(const char *temp));
/* out = name in the executable's directory (argv0's where the host cannot
 * say where that is), or name alone. */
void host_file_beside_executable(char out[HOST_FILE_PATH_SIZE], const char *argv0, const char *name);
/* localtime_r of seconds since the epoch; 0 or -1. */
int host_file_local_time(int64_t seconds, struct tm *out);

#endif /* HOST_FILE_H */
