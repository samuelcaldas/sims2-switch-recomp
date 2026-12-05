#ifndef SWITCH_AUDIO_TONE_440_H
#define SWITCH_AUDIO_TONE_440_H

#include <stddef.h>
#include <stdint.h>

struct tone_440 {
    int enabled;
    size_t phase;
};

void tone_440_fill(struct tone_440 *state, int16_t *stereo_out, size_t frames);

#endif
