/* Per-run logs: sdmc:/switch/esmeralda-nx/logs/<YYYYMMDD-HHMMSS>/.
 *
 * Horizon's FS lets one handle write a file at a time, so one writer thread
 * owns every file in the folder. Callers append to a per-file memory buffer
 * under a mutex; the writer swaps a buffer out and appends it with
 * open/append/close, so no handle stays open and a crash loses at most
 * the last 200 ms. After nx_log_shutdown the caller writes the file itself,
 * still one at a time under the same mutex.
 *
 * Lines other than frames.csv also go to svcOutputDebugString: Ryujinx logs
 * those as they arrive, while its sdmc: mirror lags guest writes (dw3-switch
 * nx_log.c, MIT, same owner).
 *
 * Sync is Mutex + CondVar, not kernel events: an hbl process hit
 * LimitReached creating events (dw3 docs/NX_KERNEL_SYNC_OBJECTS.md).
 */
#include "nx_internal.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/iosupport.h>
#include <sys/stat.h>

#include <switch.h>

#define LOG_ROOT_FS "/switch/esmeralda-nx/logs"
#define LOG_ROOT "sdmc:" LOG_ROOT_FS
#define LOG_BUF_SIZE (64 * 1024)
#define LOG_FLUSH_NS (200ull * 1000000ull)

static const char *const k_names[NX_LOG_COUNT] = {
    "boot.log", "stdout.log", "stderr.log", "frames.csv",
};

static Mutex s_mutex;
static CondVar s_wake;
static char s_buf[NX_LOG_COUNT][LOG_BUF_SIZE];
static size_t s_len[NX_LOG_COUNT];
static uint64_t s_dropped[NX_LOG_COUNT];
static char s_flush_buf[LOG_BUF_SIZE];

static Thread s_thread;
static bool s_thread_running;
static bool s_stop;
static bool s_dir_ok;
static char s_run_dir[96];    /* sdmc:/switch/esmeralda-nx/logs/<id> */
static char s_run_dir_fs[96]; /* /switch/esmeralda-nx/logs/<id> */

static void append_file(NxLogFile f, const char *data, size_t len) {
    char path[128];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/%s", s_run_dir, k_names[f]);
    fp = fopen(path, "ab");
    if (fp == NULL) {
        return;
    }
    fwrite(data, 1, len, fp);
    fclose(fp);
}

/* Moves each buffer to its file. Writer thread only, or the caller after
 * shutdown (then with the mutex held throughout). */
static void flush_all(bool locked) {
    for (int f = 0; f < NX_LOG_COUNT; f++) {
        size_t n;
        uint64_t dropped;

        if (!locked) {
            mutexLock(&s_mutex);
        }
        n = s_len[f];
        memcpy(s_flush_buf, s_buf[f], n);
        s_len[f] = 0;
        dropped = s_dropped[f];
        s_dropped[f] = 0;
        if (!locked) {
            mutexUnlock(&s_mutex);
        }
        if (n > 0 && s_dir_ok) {
            append_file((NxLogFile)f, s_flush_buf, n);
        }
        if (dropped > 0 && s_dir_ok) {
            char line[96];
            int k = snprintf(line, sizeof(line),
                             "log: %s buffer full, dropped %llu bytes\n",
                             k_names[f], (unsigned long long)dropped);
            append_file(NX_LOG_BOOT, line, (size_t)k);
        }
    }
}

static void writer_main(void *arg) {
    (void)arg;
    mutexLock(&s_mutex);
    while (!s_stop) {
        condvarWaitTimeout(&s_wake, &s_mutex, LOG_FLUSH_NS);
        mutexUnlock(&s_mutex);
        flush_all(false);
        mutexLock(&s_mutex);
    }
    mutexUnlock(&s_mutex);
    flush_all(false);
}

void nx_log_write(NxLogFile f, const char *data, size_t len) {
    if (f != NX_LOG_FRAMES) {
        svcOutputDebugString(data, len);
    }
    mutexLock(&s_mutex);
    if (!s_thread_running && s_dir_ok && s_stop) {
        /* After shutdown: no writer thread, so write through. */
        flush_all(true);
        append_file(f, data, len);
        mutexUnlock(&s_mutex);
        return;
    }
    if (s_len[f] + len <= LOG_BUF_SIZE) {
        memcpy(s_buf[f] + s_len[f], data, len);
        s_len[f] += len;
        if (s_len[f] > LOG_BUF_SIZE / 2) {
            condvarWakeOne(&s_wake);
        }
    } else {
        s_dropped[f] += len;
    }
    mutexUnlock(&s_mutex);
}

static ssize_t stdout_write(struct _reent *r, void *fd, const char *ptr, size_t len) {
    (void)r;
    (void)fd;
    nx_log_write(NX_LOG_STDOUT, ptr, len);
    return (ssize_t)len;
}

static ssize_t stderr_write(struct _reent *r, void *fd, const char *ptr, size_t len) {
    (void)r;
    (void)fd;
    nx_log_write(NX_LOG_STDERR, ptr, len);
    return (ssize_t)len;
}

static const devoptab_t s_dot_stdout = {.name = "nxlog-out", .write_r = stdout_write};
static const devoptab_t s_dot_stderr = {.name = "nxlog-err", .write_r = stderr_write};

/* Writes latest.txt with the run id. FAT refuses rename over an existing
 * file (EEXIST), so the old one is removed first. */
static void write_latest(const char *id) {
    FILE *fp = fopen(LOG_ROOT "/latest.txt.tmp", "wb");

    if (fp == NULL) {
        return;
    }
    fprintf(fp, "%s\n", id);
    fclose(fp);
    remove(LOG_ROOT "/latest.txt");
    rename(LOG_ROOT "/latest.txt.tmp", LOG_ROOT "/latest.txt");
}

static void make_run_dir(void) {
    TimeCalendarTime ct = {0};
    TimeCalendarAdditionalInfo info;
    u64 now = 0;
    char id[32];

    if (R_FAILED(timeGetCurrentTime(TimeType_UserSystemClock, &now)) ||
        R_FAILED(timeToCalendarTimeWithMyRule(now, &ct, &info))) {
        memset(&ct, 0, sizeof(ct));
    }
    mkdir("sdmc:/switch", 0777);
    mkdir("sdmc:/switch/esmeralda-nx", 0777);
    mkdir(LOG_ROOT, 0777);
    for (int attempt = 1; attempt < 100; attempt++) {
        int n = snprintf(id, sizeof(id), "%04u%02u%02u-%02u%02u%02u",
                         (unsigned)ct.year, (unsigned)ct.month, (unsigned)ct.day,
                         (unsigned)ct.hour, (unsigned)ct.minute, (unsigned)ct.second);
        if (attempt > 1) {
            snprintf(id + n, sizeof(id) - (size_t)n, "-%d", attempt);
        }
        snprintf(s_run_dir, sizeof(s_run_dir), LOG_ROOT "/%s", id);
        if (mkdir(s_run_dir, 0777) == 0) {
            s_dir_ok = true;
            break;
        }
        if (errno != EEXIST) {
            break;
        }
    }
    if (!s_dir_ok) {
        s_run_dir[0] = '\0';
        return;
    }
    snprintf(s_run_dir_fs, sizeof(s_run_dir_fs), LOG_ROOT_FS "/%s", id);
    write_latest(id);
}

void nx_log_init(void) {
    Result rc;

    mutexInit(&s_mutex);
    condvarInit(&s_wake);
    make_run_dir();

    devoptab_list[STD_OUT] = &s_dot_stdout;
    devoptab_list[STD_ERR] = &s_dot_stderr;
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    /* Core 2: off the game's core 0 and SDL audio's default. -2 = any core. */
    rc = threadCreate(&s_thread, writer_main, NULL, NULL, 0x8000, 0x30, 2);
    if (R_FAILED(rc)) {
        rc = threadCreate(&s_thread, writer_main, NULL, NULL, 0x8000, 0x30, -2);
    }
    if (R_SUCCEEDED(rc)) {
        rc = threadStart(&s_thread);
    }
    s_thread_running = R_SUCCEEDED(rc);

    {
        char line[160];
        int n = snprintf(line, sizeof(line), "log: run dir %s (%s), writer thread rc=0x%x\n",
                         s_dir_ok ? s_run_dir : "none", s_dir_ok ? "ok" : "mkdir failed",
                         (unsigned)rc);
        nx_log_write(NX_LOG_BOOT, line, (size_t)n);
    }
}

void nx_log_shutdown(void) {
    char line[128];
    int n;
    Result wait_rc = 0, close_rc = 0;
    bool was_running = s_thread_running;

    mutexLock(&s_mutex);
    s_stop = true;
    condvarWakeAll(&s_wake);
    mutexUnlock(&s_mutex);
    if (was_running) {
        wait_rc = threadWaitForExit(&s_thread);
        close_rc = threadClose(&s_thread);
    }
    mutexLock(&s_mutex);
    s_thread_running = false;
    flush_all(true); /* what a writer that never started left behind */
    mutexUnlock(&s_mutex);
    n = snprintf(line, sizeof(line),
                 "exit: thread log-writer joined (rc=0x%x) and closed (rc=0x%x)\n",
                 (unsigned)wait_rc, (unsigned)close_rc);
    nx_log_write(NX_LOG_BOOT, line, (size_t)n);
}

const char *nx_log_run_dir(void) {
    return s_run_dir;
}

const char *nx_log_run_dir_fs(void) {
    return s_run_dir_fs;
}
