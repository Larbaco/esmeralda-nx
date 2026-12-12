/*
 * host_file.c: POSIX implementations of host_file.h.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "host_file.h"

int host_file_open(const char *path, int flags)
{
    int fd;

    do {
        fd = open(path, flags | O_CLOEXEC, 0644);
    } while (fd < 0 && errno == EINTR);
    return fd;
}

ptrdiff_t host_file_read(int descriptor, void *buffer, size_t size)
{
    ssize_t n;

    do {
        n = read(descriptor, buffer, size);
    } while (n < 0 && errno == EINTR);
    return n;
}

int host_file_write_all(int descriptor, const void *bytes, size_t size)
{
    const char *p = bytes;

    while (size > 0) {
        ssize_t n = write(descriptor, p, size);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        p += n;
        size -= (size_t)n;
    }
    return 0;
}

int host_file_sync(int descriptor)
{
    return fsync(descriptor) == 0 ? 0 : -1;
}

int host_file_replace(const char *from, const char *path)
{
    return rename(from, path) == 0 ? 0 : -1;
}

int host_file_remove(const char *path)
{
    return unlink(path) == 0 || errno == ENOENT ? 0 : -1;
}

int host_file_rename(const char *from, const char *path)
{
    return rename(from, path) == 0 ? 0 : -1;
}

int host_file_size(const char *path, uint64_t *size)
{
    struct stat st;

    if (stat(path, &st) != 0)
        return -1;
    *size = (uint64_t)st.st_size;
    return 0;
}

int host_file_sync_directory_of(const char *path)
{
    char dir[HOST_FILE_PATH_SIZE];
    const char *slash = strrchr(path, '/');
    int fd, result;

    if (slash == NULL) {
        strcpy(dir, ".");
    } else {
        size_t length = (size_t)(slash - path);
        if (length == 0)
            length = 1;
        if (length >= sizeof dir)
            return -1;
        memcpy(dir, path, length);
        dir[length] = '\0';
    }
    fd = open(dir, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    result = fsync(fd) == 0 ? 0 : -1;
    (void)close(fd);
    return result;
}

int host_file_local_time(int64_t seconds, struct tm *out)
{
    time_t t = (time_t)seconds;

    return localtime_r(&t, out) != NULL ? 0 : -1;
}

int host_file_seek(int descriptor, uint64_t offset)
{
    return lseek(descriptor, (off_t)offset, SEEK_SET) == (off_t)offset ? 0 : -1;
}

int host_file_close(int descriptor)
{
    return close(descriptor) == 0 ? 0 : -1;
}
