#ifndef SWITCH_AUDIO_MIXER_H
#define SWITCH_AUDIO_MIXER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { AUDIO_RATE = 48000, AUDIO_CHANNELS = 2, AUDIO_RING_FRAMES = 2048, AUDIO_SOURCES = 4 };

struct audio_source {
    int16_t samples[AUDIO_RING_FRAMES][AUDIO_CHANNELS];
    unsigned read, queued, phase, rate, volume;
    bool muted;
};

struct audio_mixer {
    struct audio_source sources[AUDIO_SOURCES];
};

/* All operations share one owner. A zero-initialized source is closed. */
bool audio_source_open(struct audio_source *source, unsigned rate, unsigned volume);
/* Queue interleaved s16 stereo frames, returning the accepted count. */
size_t audio_source_write(struct audio_source *source, const int16_t *samples, size_t frames);
/* Mix at 48 kHz. Return the number of frames for which no source had data. */
size_t audio_mix(struct audio_mixer *mixer, int16_t *output, size_t frames);

#endif
