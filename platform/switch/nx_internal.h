/* Interfaces between the files of platform/switch. Not for the game. */
#ifndef NX_INTERNAL_H
#define NX_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    NX_LOG_BOOT,   /* boot.log: host lines (nx_host_log) */
    NX_LOG_STDOUT, /* stdout.log */
    NX_LOG_STDERR, /* stderr.log */
    NX_LOG_FRAMES, /* frames.csv */
    NX_LOG_COUNT
} NxLogFile;

/* nx_log.c: one folder per run, one writer thread that owns every file. */
void nx_log_init(void);
void nx_log_write(NxLogFile f, const char *data, size_t len);
/* Stops and threadCloses the writer; later writes go straight to the file. */
void nx_log_shutdown(void);
const char *nx_log_run_dir(void);
/* Device-relative ("/switch/...") run folder, for the crash handler's raw fs. */
const char *nx_log_run_dir_fs(void);

/* nx_audio.c: SPSC ring between nx_host_queue_audio and the SDL callback. */
typedef struct {
    uint32_t queued;     /* frames waiting in the ring */
    uint32_t underruns;  /* callbacks that found fewer frames than they needed */
    uint64_t played;     /* frames handed to the device */
    uint64_t dropped;    /* frames refused because the ring was full */
} NxAudioStats;

int nx_audio_init(void);
void nx_audio_shutdown(void);
int nx_audio_queue(const int16_t *stereo, int frames);
NxAudioStats nx_audio_stats(void);

/* nx_crash.c */
void nx_crash_init(void);
/* Reports with this thread's live registers, then svcBreaks (Ryujinx does
 * not deliver guest data aborts to the libnx handler). */
void nx_crash_simulate(void) __attribute__((noreturn));
uint64_t nx_crash_module_base(void);

/* Counts heap pages still borrowed by a thread stack that was never
 * threadClosed (the 0xD401 hazard), logging each. */
int nx_heap_probe(const char *when);

#endif /* NX_INTERNAL_H */
