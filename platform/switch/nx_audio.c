/* Audio: libnx audren with our own thread, fed by a single-producer
 * single-consumer ring from the game thread (nx_host_queue_audio).
 *
 * Not SDL's driver: it keeps 2 wavebufs and, in Ryujinx, once stopped taking
 * samples for good (docked run, 2026-12-12: the callback stopped at 275598
 * frames for 55 s while the queue sat full). This follows dw3-switch
 * nx_audio.c (MIT, same owner, proven on the OLED): 4 wavebufs, refilled
 * as audren finishes them, and the voice restarted if it ever stops.
 *
 * Underrun definition (dw3 lesson: its first counter could not see a starved
 * pass): refilling a finished wavebuf is the moment the device needs samples,
 * so a refill that finds fewer frames queued than one wavebuf holds is an
 * underrun, counted there, and the gap is silence. The ring then re-primes
 * (waits for PRIME_FRAMES), so a starved stream regains its latency instead
 * of underrunning on every buffer. Frames past MAX_QUEUED are dropped and
 * counted, which is what fast-forward does to a 1x stream.
 */
#include "nx_internal.h"
#include "nx_host.h"

#include <malloc.h>
#include <stdatomic.h>
#include <string.h>

#include <switch.h>

#define BUF_FRAMES 512    /* 10.7 ms per wavebuf */
#define NUM_BUFS 4
#define RING_FRAMES 8192u /* power of two */
#define PRIME_FRAMES (2 * BUF_FRAMES)
/* Queue cap, 64 ms. Under FF the producer outruns the device; without a cap
 * the ring fills and stays full after FF ends (measured: 6923 frames queued
 * at 1x after a ZR hold, 144 ms of latency). */
#define MAX_QUEUED (6 * BUF_FRAMES)

static uint32_t s_ring[RING_FRAMES]; /* one stereo s16 pair per entry */
static _Atomic uint32_t s_head;      /* frames written, monotonic */
static _Atomic uint32_t s_tail;      /* frames read, monotonic */
static _Atomic uint32_t s_underruns;
static _Atomic uint32_t s_restarts;
static _Atomic uint64_t s_played;
static _Atomic uint64_t s_dropped;

static AudioDriver s_drv;
static AudioDriverWaveBuf s_wavebufs[NUM_BUFS];
static int16_t *s_pool; /* NUM_BUFS * BUF_FRAMES stereo frames */
static size_t s_pool_size;
static Thread s_thread;
static volatile bool s_stop;
static bool s_primed; /* audio thread only */
static int s_stage;   /* init steps done, for shutdown */

/* Copies up to BUF_FRAMES queued frames into dst, silence for the rest. */
static void fill(int16_t *dst) {
    uint32_t *out = (uint32_t *)dst;
    uint32_t tail = atomic_load_explicit(&s_tail, memory_order_relaxed);
    uint32_t avail = atomic_load_explicit(&s_head, memory_order_acquire) - tail;
    uint32_t n;

    if (!s_primed && avail >= PRIME_FRAMES) {
        s_primed = true;
    }
    if (!s_primed) {
        memset(dst, 0, BUF_FRAMES * 4);
        return;
    }
    n = avail < BUF_FRAMES ? avail : BUF_FRAMES;
    for (uint32_t i = 0; i < n; i++) {
        out[i] = s_ring[(tail + i) & (RING_FRAMES - 1)];
    }
    atomic_store_explicit(&s_tail, tail + n, memory_order_release);
    atomic_fetch_add_explicit(&s_played, n, memory_order_relaxed);
    if (n < BUF_FRAMES) {
        memset(out + n, 0, (BUF_FRAMES - n) * 4u);
        atomic_fetch_add_explicit(&s_underruns, 1, memory_order_relaxed);
        s_primed = false;
    }
}

static void audio_main(void *arg) {
    (void)arg;
    while (!s_stop) {
        for (int i = 0; i < NUM_BUFS; i++) {
            AudioDriverWaveBuf *wb = &s_wavebufs[i];
            if (wb->state == AudioDriverWaveBufState_Free || wb->state == AudioDriverWaveBufState_Done) {
                fill(s_pool + (size_t)i * BUF_FRAMES * 2);
                armDCacheFlush(s_pool + (size_t)i * BUF_FRAMES * 2, BUF_FRAMES * 4);
                audrvVoiceAddWaveBuf(&s_drv, 0, wb);
            }
        }
        audrvUpdate(&s_drv);
        if (!audrvVoiceIsPlaying(&s_drv, 0)) {
            /* Every wavebuf played out: the device ran dry. */
            atomic_fetch_add_explicit(&s_restarts, 1, memory_order_relaxed);
            audrvVoiceStart(&s_drv, 0);
            audrvUpdate(&s_drv);
        }
        audrenWaitFrame();
    }
}

int nx_audio_init(void) {
    static const AudioRendererConfig cfg = {
        .output_rate = AudioRendererOutputRate_48kHz,
        .num_voices = 4,
        .num_effects = 0,
        .num_sinks = 1,
        .num_mix_objs = 1,
        .num_mix_buffers = 2,
    };
    static const u8 sink_channels[2] = {0, 1};
    Result rc;
    int pool_id;

    rc = audrenInitialize(&cfg);
    if (R_FAILED(rc)) {
        nx_host_log("audio: audrenInitialize failed rc=0x%x", (unsigned)rc);
        return -1;
    }
    s_stage = 1;
    rc = audrvCreate(&s_drv, &cfg, 2);
    if (R_FAILED(rc)) {
        nx_host_log("audio: audrvCreate failed rc=0x%x", (unsigned)rc);
        return -1;
    }
    s_stage = 2;
    s_pool_size = (NUM_BUFS * BUF_FRAMES * 4 + 0xFFF) & ~(size_t)0xFFF;
    s_pool = memalign(AUDREN_MEMPOOL_ALIGNMENT, s_pool_size);
    if (s_pool == NULL) {
        nx_host_log("audio: no memory for the wavebuf pool");
        return -1;
    }
    memset(s_pool, 0, s_pool_size);
    armDCacheFlush(s_pool, s_pool_size);
    pool_id = audrvMemPoolAdd(&s_drv, s_pool, s_pool_size);
    audrvMemPoolAttach(&s_drv, pool_id);
    audrvDeviceSinkAdd(&s_drv, AUDREN_DEFAULT_DEVICE_NAME, 2, sink_channels);
    audrvUpdate(&s_drv);
    rc = audrenStartAudioRenderer();
    if (R_FAILED(rc)) {
        nx_host_log("audio: audrenStartAudioRenderer failed rc=0x%x", (unsigned)rc);
        return -1;
    }
    audrvVoiceInit(&s_drv, 0, 2, PcmFormat_Int16, NX_HOST_AUDIO_RATE);
    audrvVoiceSetDestinationMix(&s_drv, 0, AUDREN_FINAL_MIX_ID);
    audrvVoiceSetMixFactor(&s_drv, 0, 1.0f, 0, 0);
    audrvVoiceSetMixFactor(&s_drv, 0, 0.0f, 0, 1);
    audrvVoiceSetMixFactor(&s_drv, 0, 0.0f, 1, 0);
    audrvVoiceSetMixFactor(&s_drv, 0, 1.0f, 1, 1);
    /* Four silent buffers queued before the voice starts (dw3's order). */
    for (int i = 0; i < NUM_BUFS; i++) {
        s_wavebufs[i] = (AudioDriverWaveBuf){
            .data_raw = s_pool + (size_t)i * BUF_FRAMES * 2,
            .size = BUF_FRAMES * 4,
            .start_sample_offset = 0,
            .end_sample_offset = BUF_FRAMES,
        };
        audrvVoiceAddWaveBuf(&s_drv, 0, &s_wavebufs[i]);
    }
    audrvUpdate(&s_drv);
    audrvVoiceStart(&s_drv, 0);
    s_stage = 3;

    /* Core 1, above the game's priority so a refill is never late behind
     * a frame; -2 (any core) if core 1 is refused. */
    rc = threadCreate(&s_thread, audio_main, NULL, NULL, 0x8000, 0x2A, 1);
    if (R_FAILED(rc)) {
        rc = threadCreate(&s_thread, audio_main, NULL, NULL, 0x8000, 0x2A, -2);
    }
    if (R_SUCCEEDED(rc)) {
        rc = threadStart(&s_thread);
    }
    if (R_FAILED(rc)) {
        nx_host_log("audio: thread start failed rc=0x%x", (unsigned)rc);
        return -1;
    }
    s_stage = 4;
    nx_host_log("audio: audren %d Hz stereo, %d wavebufs x %d frames, queue cap %d, prime %d",
                NX_HOST_AUDIO_RATE, NUM_BUFS, BUF_FRAMES, MAX_QUEUED, PRIME_FRAMES);
    return 0;
}

void nx_audio_shutdown(void) {
    if (s_stage >= 4) {
        Result wait_rc, close_rc;
        s_stop = true;
        wait_rc = threadWaitForExit(&s_thread);
        close_rc = threadClose(&s_thread);
        nx_host_log("exit: thread audio joined (rc=0x%x) and closed (rc=0x%x); voice restarts %u",
                    (unsigned)wait_rc, (unsigned)close_rc, (unsigned)atomic_load(&s_restarts));
    }
    if (s_stage >= 3) {
        audrvVoiceStop(&s_drv, 0);
    }
    if (s_stage >= 2) {
        audrvClose(&s_drv);
    }
    if (s_stage >= 1) {
        audrenExit();
    }
    free(s_pool);
    s_pool = NULL;
    s_stage = 0;
}

int nx_audio_queue(const int16_t *stereo, int frames) {
    uint32_t head = atomic_load_explicit(&s_head, memory_order_relaxed);
    uint32_t used = head - atomic_load_explicit(&s_tail, memory_order_acquire);
    uint32_t room = used < MAX_QUEUED ? MAX_QUEUED - used : 0;
    uint32_t n = (uint32_t)frames < room ? (uint32_t)frames : room;

    for (uint32_t i = 0; i < n; i++) {
        uint32_t v;
        memcpy(&v, stereo + 2 * i, sizeof(v));
        s_ring[(head + i) & (RING_FRAMES - 1)] = v;
    }
    atomic_store_explicit(&s_head, head + n, memory_order_release);
    if (n < (uint32_t)frames) {
        atomic_fetch_add_explicit(&s_dropped, (uint32_t)frames - n, memory_order_relaxed);
    }
    return (int)n;
}

NxAudioStats nx_audio_stats(void) {
    NxAudioStats s;

    s.queued = atomic_load(&s_head) - atomic_load(&s_tail);
    s.underruns = atomic_load(&s_underruns);
    s.played = atomic_load(&s_played);
    s.dropped = atomic_load(&s_dropped);
    return s;
}
