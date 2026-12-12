/*
 * audio_none.c: audio.h without SDL2: every frame is accepted and dropped.
 */
#include <stdio.h>

#include "audio.h"

static uint64_t total_frames;

int audio_init(uint32_t sample_rate_hz, enum audio_output output)
{
    (void)sample_rate_hz;
    if (output == AUDIO_DEVICE)
        (void)fprintf(stderr, "audio: built without SDL2; no sound output\n");
    return 0;
}

int audio_queue(const int16_t *stereo, size_t frames)
{
    (void)stereo;
    total_frames += frames;
    return 0;
}

int audio_set_paused(bool paused)
{
    (void)paused;
    return 0;
}

bool audio_paused(void)
{
    return false;
}

void audio_clear(void)
{
}

void audio_shutdown(void)
{
}

size_t audio_max_queued_frames(uint32_t sample_rate_hz)
{
    return sample_rate_hz / 4;
}

uint32_t audio_queued_bytes(void)
{
    return 0;
}

uint64_t audio_dropped_frames(void)
{
    return 0;
}

uint64_t audio_underruns(void)
{
    return 0;
}

uint64_t audio_total_frames(void)
{
    return total_frames;
}
