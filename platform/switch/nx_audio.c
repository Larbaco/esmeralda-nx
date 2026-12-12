/* Audio: a single-producer single-consumer ring between the game thread
 * (nx_host_queue_audio) and SDL's audio callback, which runs on SDL's
 * audren thread whenever the device wants the next buffer.
 *
 * Underrun definition (dw3 lesson: its first counter could not see a starved
 * pass): the callback is the moment the device consumes, so a callback that
 * finds fewer frames than it must hand over is an underrun, counted there,
 * and the gap is played as silence. After one the ring re-primes (waits for
 * PRIME_FRAMES again), so a starved stream regains its latency instead of
 * underrunning on every buffer. Frames past MAX_QUEUED are dropped and
 * counted, which is what fast-forward does to a 1x stream.
 */
#include "nx_internal.h"
#include "nx_host.h"

#include <stdatomic.h>
#include <string.h>

#include <SDL.h>

#define RING_FRAMES 8192u          /* 170 ms; power of two */
#define DEVICE_FRAMES 1024         /* SDL buffer per callback, 21.3 ms */
#define PRIME_FRAMES (2 * DEVICE_FRAMES)
/* Queue cap, 85 ms. Under FF the producer outruns the device; without a cap
 * the ring fills to 170 ms and stays there after FF ends (measured: 6923
 * frames queued at 1x after a ZR hold). */
#define MAX_QUEUED (4 * DEVICE_FRAMES)

static uint32_t s_ring[RING_FRAMES]; /* one stereo s16 pair per entry */
static _Atomic uint32_t s_head;      /* frames written, monotonic */
static _Atomic uint32_t s_tail;      /* frames read, monotonic */
static _Atomic uint32_t s_underruns;
static _Atomic uint64_t s_played;
static _Atomic uint64_t s_dropped;
static bool s_primed;                /* callback thread only */
static SDL_AudioDeviceID s_dev;

static void audio_callback(void *userdata, Uint8 *stream, int len) {
    uint32_t *out = (uint32_t *)stream;
    uint32_t want = (uint32_t)len / 4u;
    uint32_t tail = atomic_load_explicit(&s_tail, memory_order_relaxed);
    uint32_t avail = atomic_load_explicit(&s_head, memory_order_acquire) - tail;
    uint32_t n;

    (void)userdata;
    if (!s_primed && avail >= PRIME_FRAMES) {
        s_primed = true;
    }
    if (!s_primed) {
        memset(stream, 0, (size_t)len);
        return;
    }
    n = avail < want ? avail : want;
    for (uint32_t i = 0; i < n; i++) {
        out[i] = s_ring[(tail + i) & (RING_FRAMES - 1)];
    }
    atomic_store_explicit(&s_tail, tail + n, memory_order_release);
    atomic_fetch_add_explicit(&s_played, n, memory_order_relaxed);
    if (n < want) {
        memset(out + n, 0, (size_t)(want - n) * 4u);
        atomic_fetch_add_explicit(&s_underruns, 1, memory_order_relaxed);
        s_primed = false;
    }
}

int nx_audio_init(void) {
    SDL_AudioSpec want, have;

    memset(&want, 0, sizeof(want));
    want.freq = NX_HOST_AUDIO_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = DEVICE_FRAMES;
    want.callback = audio_callback;
    s_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (s_dev == 0) {
        nx_host_log("audio: SDL_OpenAudioDevice failed: %s", SDL_GetError());
        return -1;
    }
    nx_host_log("audio: device %u, %d Hz, %d ch, format 0x%x, %d frames per callback; "
                "queue cap %u frames, prime %u",
                (unsigned)s_dev, have.freq, have.channels, (unsigned)have.format,
                have.samples, (unsigned)MAX_QUEUED, (unsigned)PRIME_FRAMES);
    SDL_PauseAudioDevice(s_dev, 0);
    return 0;
}

void nx_audio_shutdown(void) {
    if (s_dev != 0) {
        SDL_CloseAudioDevice(s_dev); /* joins SDL's audio thread */
        s_dev = 0;
    }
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
