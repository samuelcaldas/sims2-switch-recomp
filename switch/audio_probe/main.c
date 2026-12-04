#include <math.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include "mixer.h"

enum { CHUNK_FRAMES = 1024, CHUNKS = 4, PAGE_BYTES = 4096 };
static int16_t output[CHUNK_FRAMES * AUDIO_CHANNELS] __attribute__((aligned(PAGE_BYTES)));
static int16_t input[CHUNK_FRAMES * AUDIO_CHANNELS];
static struct audio_mixer mixer;

static void debug(const char *message)
{
    svcOutputDebugString(message, strlen(message));
}

static void fill_input(void)
{
    for (unsigned frame = 0; frame < CHUNK_FRAMES; ++frame) {
        int16_t sample = (int16_t)(6000.0 * sin(2.0 * M_PI * (frame % 64) / 64.0));
        input[frame * 2] = sample;
        input[frame * 2 + 1] = sample;
    }
}

static uint32_t mix_chunk(uint32_t checksum)
{
    audio_source_write(&mixer.sources[0], input, CHUNK_FRAMES);
    audio_mix(&mixer, output, CHUNK_FRAMES);
    for (size_t i = 0; i < sizeof output / sizeof output[0]; ++i)
        checksum = (checksum ^ (uint16_t)output[i]) * 16777619u;
    return checksum;
}

static Result submit(AudioOutBuffer *buffer)
{
    AudioOutBuffer *released = NULL;
    u32 count = 0;
    Result result = audoutAppendAudioOutBuffer(buffer);
    if (R_SUCCEEDED(result))
        result = audoutWaitPlayFinish(&released, &count, 2000000000ull);
    if (R_SUCCEEDED(result) && (count != 1 || released != buffer))
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    return result;
}

static Result play(uint32_t *checksum, unsigned *frames)
{
    AudioOutBuffer buffer = {.buffer = output, .buffer_size = sizeof output, .data_size = sizeof output};
    Result result = audoutStartAudioOut();
    for (unsigned chunk = 0; R_SUCCEEDED(result) && chunk < CHUNKS; ++chunk) {
        *checksum = mix_chunk(*checksum);
        result = submit(&buffer);
        if (R_SUCCEEDED(result))
            *frames += CHUNK_FRAMES;
    }
    return result;
}

int main(void)
{
    char message[128];
    uint32_t checksum = 2166136261u;
    unsigned frames = 0;
    audio_source_open(&mixer.sources[0], AUDIO_RATE, 100);
    fill_input();
    for (unsigned chunk = 0; chunk < CHUNKS; ++chunk)
        checksum = mix_chunk(checksum);
    snprintf(message, sizeof message, "SIMS2_SWITCH_AUDIO sink=null frames=%u checksum=%08x\n",
             CHUNK_FRAMES * CHUNKS, checksum);
    debug(message);
    Result result = audoutInitialize();
    if (R_SUCCEEDED(result)) {
        checksum = 2166136261u;
        result = play(&checksum, &frames);
        audoutExit();
    }
    if (R_SUCCEEDED(result))
        snprintf(message, sizeof message, "SIMS2_SWITCH_AUDIO_OK %08x frames=%u\n", checksum, frames);
    else
        snprintf(message, sizeof message, "SIMS2_SWITCH_AUDIO error=0x%x frames=%u\n", result, frames);
    debug(message);
    return R_FAILED(result);
}
