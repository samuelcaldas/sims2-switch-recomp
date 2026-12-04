#include <assert.h>
#include "mixer.h"
#include "null_sink.h"

int main(void)
{
    struct audio_mixer mixer = {0};
    int16_t output[8];
    int16_t samples[] = {20000, -20000, 10000, -10000};
    assert(audio_mix(&mixer, output, 1) == 1);
    assert(output[0] == 0 && output[1] == 0);
    assert(audio_source_open(&mixer.sources[0], 24000, 180));
    assert(audio_source_open(&mixer.sources[1], 48000, 100));
    assert(!audio_source_open(&mixer.sources[2], 0, 100));
    mixer.sources[0].read = AUDIO_RING_FRAMES - 1;
    assert(audio_source_write(&mixer.sources[0], samples, 2) == 2);
    assert(audio_source_write(&mixer.sources[1], samples, 2) == 2);
    assert(audio_mix(&mixer, output, 4) == 0);
    assert(output[0] == 32767 && output[1] == -32768);
    assert(output[2] == 30000 && output[3] == -30000);
    assert(output[4] == 10000 && output[6] == 10000);
    assert(audio_mix(&mixer, output, 1) == 1);
    for (unsigned i = 0; i < AUDIO_RING_FRAMES; ++i)
        assert(audio_source_write(&mixer.sources[0], samples, 1) == 1);
    assert(audio_source_write(&mixer.sources[0], samples, 1) == 0);
    mixer.sources[0].muted = true;
    assert(audio_mix(&mixer, output, 1) == 0 && output[0] == 0);
    struct audio_null_sink sink = {0};
    assert(audio_null_ready(&sink, 1234));
    audio_null_submit(&sink, 48, 1234);
    assert(sink.frames == 48 && !audio_null_ready(&sink, 1001233));
    assert(audio_null_ready(&sink, 1001234));
    return 0;
}
