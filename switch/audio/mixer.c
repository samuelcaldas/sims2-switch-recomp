#include "mixer.h"
#include <string.h>

bool audio_source_open(struct audio_source *source, unsigned rate, unsigned volume)
{
    if (!rate || rate > AUDIO_RATE * 4)
        return false;
    *source = (struct audio_source){.rate = rate, .volume = volume > 100 ? 100 : volume};
    return true;
}

size_t audio_source_write(struct audio_source *source, const int16_t *samples, size_t frames)
{
    if (!source->rate)
        return 0;
    size_t available = AUDIO_RING_FRAMES - source->queued;
    if (frames > available)
        frames = available;
    if (!frames)
        return 0;
    size_t write = (source->read + source->queued) % AUDIO_RING_FRAMES;
    size_t contiguous = AUDIO_RING_FRAMES - write;
    if (contiguous > frames)
        contiguous = frames;
    memcpy(source->samples[write], samples, contiguous * sizeof source->samples[0]);
    memcpy(source->samples[0], samples + contiguous * AUDIO_CHANNELS,
           (frames - contiguous) * sizeof source->samples[0]);
    source->queued += frames;
    return frames;
}

static void advance(struct audio_source *source)
{
    unsigned step = (source->phase + source->rate) / AUDIO_RATE;
    source->phase = (source->phase + source->rate) % AUDIO_RATE;
    if (step > source->queued)
        step = source->queued;
    source->read = (source->read + step) % AUDIO_RING_FRAMES;
    source->queued -= step;
    if (!source->queued)
        source->phase = 0;
}

static bool mix_source(struct audio_source *source, int32_t *sum)
{
    if (!source->queued)
        return false;
    if (!source->muted) {
        for (size_t channel = 0; channel < AUDIO_CHANNELS; ++channel)
            sum[channel] += source->samples[source->read][channel] * (int32_t)source->volume / 100;
    }
    advance(source);
    return true;
}

static int16_t saturate(int32_t sample)
{
    if (sample > INT16_MAX)
        return INT16_MAX;
    if (sample < INT16_MIN)
        return INT16_MIN;
    return (int16_t)sample;
}

static bool mix_frame(struct audio_mixer *mixer, int16_t *output)
{
    int32_t sum[AUDIO_CHANNELS] = {0};
    bool data = false;
    for (size_t index = 0; index < AUDIO_SOURCES; ++index)
        data |= mix_source(&mixer->sources[index], sum);
    for (size_t channel = 0; channel < AUDIO_CHANNELS; ++channel)
        output[channel] = saturate(sum[channel]);
    return data;
}

size_t audio_mix(struct audio_mixer *mixer, int16_t *output, size_t frames)
{
    size_t underrun = 0;
    for (size_t frame = 0; frame < frames; ++frame)
        underrun += !mix_frame(mixer, output + frame * AUDIO_CHANNELS);
    return underrun;
}
