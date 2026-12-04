#ifndef SWITCH_AUDIO_AUDOUT_SINK_H
#define SWITCH_AUDIO_AUDOUT_SINK_H

#include <switch.h>
#include "mixer.h"

enum { OUTPUT_FRAMES = 512, OUTPUT_ALIGNMENT = 4096 };

struct audio_device_sink {
    AudioOutBuffer buffer;
    _Alignas(OUTPUT_ALIGNMENT) int16_t samples[OUTPUT_ALIGNMENT / sizeof(int16_t)];
    bool opened, queued;
};

Result audio_device_open(struct audio_device_sink *sink);
void audio_device_close(struct audio_device_sink *sink);
Result audio_device_poll(struct audio_device_sink *sink);
Result audio_device_submit(struct audio_device_sink *sink);

#endif
