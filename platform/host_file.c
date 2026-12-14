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
#if defined(__SWITCH__)
    (void)path;
    return 0;
#else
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
#endif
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

static void temp_path(char *out, size_t size, const char *path)
{
    (void)snprintf(out, size, "%s.tmp", path);
}

int host_file_replace(const char *path, const void *bytes, size_t size, void (*step)(const char *name))
{
    char temp[HOST_FILE_PATH_SIZE + sizeof ".tmp"];
    int fd;

    temp_path(temp, sizeof temp, path);
    fd = host_file_open(temp, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0 || host_file_write_all(fd, bytes, size) != 0 || host_file_sync(fd) != 0) {
        if (fd >= 0)
            (void)close(fd);
        (void)fprintf(stderr, "host_file: could not write %s\n", temp);
        return -1;
    }
    (void)close(fd);
    if (step != NULL)
        step("temp-written");
    if (host_file_remove(path) != 0) {
        (void)fprintf(stderr, "host_file: could not remove %s to replace it\n", path);
        return -1;
    }
    if (step != NULL)
        step("old-removed");
    if (host_file_rename(temp, path) != 0) {
        (void)fprintf(stderr, "host_file: could not rename %s to %s\n", temp, path);
        return -1;
    }
    (void)host_file_sync_directory_of(path);
    return 0;
}

int host_file_recover(const char *path, bool (*whole)(const char *temp))
{
    char temp[HOST_FILE_PATH_SIZE + sizeof ".tmp"];
    uint64_t size;

    temp_path(temp, sizeof temp, path);
    if (host_file_size(temp, &size) != 0)
        return 0;
    if (host_file_size(path, &size) != 0 && errno == ENOENT && whole(temp)) {
        (void)fprintf(stderr, "host_file: recovering %s from an interrupted write\n", temp);
        if (host_file_rename(temp, path) != 0)
            return -1;
        (void)host_file_sync_directory_of(path);
        return 0;
    }
    (void)fprintf(stderr, "host_file: dropping %s left by an interrupted write\n", temp);
    return host_file_remove(temp);
}

void host_file_beside_executable(char out[HOST_FILE_PATH_SIZE], const char *argv0, const char *name)
{
    const char *slash;
    ptrdiff_t length = -1;

#if defined(__linux__)
    length = readlink("/proc/self/exe", out, HOST_FILE_PATH_SIZE - 1);
    if (length >= 0)
        out[length] = '\0';
#endif
    if (length < 0 && argv0 != NULL && strlen(argv0) < HOST_FILE_PATH_SIZE)
        strcpy(out, argv0);
    else if (length < 0)
        out[0] = '\0';
    slash = strrchr(out, '/');
    length = slash == NULL ? 0 : slash - out + 1;
    if ((size_t)length + strlen(name) + 1 > HOST_FILE_PATH_SIZE)
        length = 0;
    strcpy(out + length, name);
}
