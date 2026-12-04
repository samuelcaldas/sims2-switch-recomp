#ifndef SWITCH_AUDIO_NULL_SINK_H
#define SWITCH_AUDIO_NULL_SINK_H

#include <stdbool.h>
#include <stdint.h>

struct audio_null_sink {
    uint64_t deadline, frames;
};

bool audio_null_ready(const struct audio_null_sink *sink, uint64_t now_ns);
void audio_null_submit(struct audio_null_sink *sink, unsigned frames, uint64_t now_ns);

#endif
