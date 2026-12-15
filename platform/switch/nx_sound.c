/* audio.h on the Switch: the game's 65536 Hz stereo, resampled to audren's
 * 48 kHz and queued with nx_host_queue_audio.
 *
 * The resampler is linear interpolation at the fixed ratio 65536 / 48000.
 * The host paces frames at the GBA's 59.7275 Hz, so one frame of input
 * (about 1097 samples) becomes about 804 output samples, what audren plays
 * in that time. At speed N only one frame in N makes sound (frame.c's
 * sound clock), so the producer keeps the device's pace at every speed;
 * when it outruns the device anyway nx_audio drops the excess (counted).
 *
 * The device starts as soon as nx_audio has enough queued, so pause only
 * gates queuing; frame.c unpauses after its pre-roll frames.
 */
#include <stdio.h>

#include "audio.h"
#include "nx_host.h"

#define IN_RATE 65536.0
#define STEP (IN_RATE / NX_HOST_AUDIO_RATE)
#define OUT_MAX 4096

static struct {
    bool open;
    bool to_device;
    bool paused;
    uint32_t in_rate;
    double pos;           /* input position of the next output frame; -1 = prev */
    int16_t prev[2];      /* last input frame of the previous block */
    int16_t out[OUT_MAX * 2];
    uint64_t total_frames;
    uint64_t dropped_frames;
} s;

int audio_init(uint32_t sample_rate_hz, enum audio_output output)
{
    if (sample_rate_hz != (uint32_t)IN_RATE) {
        (void)fprintf(stderr, "audio: the Switch resampler takes %u Hz, not %u\n", (unsigned)IN_RATE,
                      (unsigned)sample_rate_hz);
        return -1;
    }
    s.open = true;
    s.to_device = output == AUDIO_DEVICE;
    s.paused = true;
    s.in_rate = sample_rate_hz;
    s.pos = 0.0;
    s.prev[0] = s.prev[1] = 0;
    return 0;
}

static int16_t lerp(int16_t a, int16_t b, double f)
{
    return (int16_t)((double)a + ((double)b - (double)a) * f);
}

int audio_queue(const int16_t *stereo, size_t frames)
{
    size_t n = 0;

    if (!s.open || (stereo == NULL && frames != 0))
        return -1;
    s.total_frames += frames;
    if (frames == 0)
        return 0;
    while (s.pos < (double)(frames - 1) && n < OUT_MAX) {
        long i = (long)(s.pos + 1.0) - 1; /* floor, for pos >= -1 */
        double f = s.pos - (double)i;
        const int16_t *a = i < 0 ? s.prev : stereo + 2 * i;
        const int16_t *b = stereo + 2 * (i + 1);
        s.out[2 * n] = lerp(a[0], b[0], f);
        s.out[2 * n + 1] = lerp(a[1], b[1], f);
        n++;
        s.pos += STEP;
    }
    s.pos -= (double)frames;
    s.prev[0] = stereo[2 * (frames - 1)];
    s.prev[1] = stereo[2 * (frames - 1) + 1];
    if (s.to_device && !s.paused) {
        int accepted = nx_host_queue_audio(s.out, (int)n);
        s.dropped_frames += n - (size_t)accepted;
    }
    return 0;
}

int audio_set_paused(bool paused)
{
    s.paused = paused;
    return 0;
}

bool audio_paused(void)
{
    return !s.open || s.paused;
}

void audio_clear(void)
{
}

/* nx_host_shutdown closes the device. */
void audio_shutdown(void)
{
    s.open = false;
}

size_t audio_max_queued_frames(uint32_t sample_rate_hz)
{
    return (size_t)(4.0 * sample_rate_hz * NX_HOST_FRAME_NS / 1e9);
}

uint32_t audio_queued_bytes(void)
{
    return 0;
}

uint64_t audio_dropped_frames(void)
{
    return s.dropped_frames;
}

uint64_t audio_underruns(void)
{
    return 0;
}

uint64_t audio_total_frames(void)
{
    return s.total_frames;
}
