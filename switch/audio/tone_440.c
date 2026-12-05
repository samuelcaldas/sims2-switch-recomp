#include "tone_440.h"

#define TONE_SAMPLE_RATE 48000u
#define TONE_FREQ_HZ 440u
#define TONE_AMPLITUDE 8000

void tone_440_fill(struct tone_440 *state, int16_t *stereo_out, size_t frames)
{
    if (!state->enabled)
        return;
    const size_t period = TONE_SAMPLE_RATE / TONE_FREQ_HZ;
    for (size_t i = 0; i < frames; i++) {
        size_t pos = (state->phase + i) % period;
        int16_t sample = (pos < period / 2) ? TONE_AMPLITUDE : -TONE_AMPLITUDE;
        stereo_out[i * 2 + 0] = sample;
        stereo_out[i * 2 + 1] = sample;
    }
    state->phase = (state->phase + frames) % period;
}
