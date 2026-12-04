#include "null_sink.h"
#include "mixer.h"

bool audio_null_ready(const struct audio_null_sink *sink, uint64_t now_ns)
{
    return now_ns >= sink->deadline;
}

void audio_null_submit(struct audio_null_sink *sink, unsigned frames, uint64_t now_ns)
{
    uint64_t duration = ((uint64_t)frames * 1000000000 + AUDIO_RATE - 1) / AUDIO_RATE;
    sink->deadline = now_ns + duration;
    sink->frames += frames;
}
