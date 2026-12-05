/* Minimal libnx audout probe: 440 Hz stereo s16 square/triangle wave for ~3s. */
#include <stdio.h>
#include <string.h>
#include <switch.h>

#define SAMPLE_RATE 48000
#define CHANNELS 2
#define BUFFER_FRAMES 4096
#define BUFFER_SAMPLES (BUFFER_FRAMES * CHANNELS)
#define BUFFER_BYTES (BUFFER_SAMPLES * sizeof(int16_t))
#define ALIGNED_BYTES ((BUFFER_BYTES + 0xFFFu) & ~0xFFFu)
#define TOTAL_BUFFERS 35

static void emit(const char *line)
{
    svcOutputDebugString(line, strlen(line));
}

static void fill_sine(int16_t *samples, int frames, int frame_offset)
{
    const int period = SAMPLE_RATE / 440;
    for (int i = 0; i < frames; i++) {
        int phase = (frame_offset + i) % period;
        int16_t v = (phase < period / 2) ? 8000 : -8000;
        samples[i * 2 + 0] = v;
        samples[i * 2 + 1] = v;
    }
}

int main(void)
{
    static int16_t pcm[2][ALIGNED_BYTES / sizeof(int16_t)] __attribute__((aligned(0x1000)));
    AudioOutBuffer bufs[2];
    char line[96];

    Result rc = audoutInitialize();
    Result start_rc = R_SUCCEEDED(rc) ? audoutStartAudioOut() : rc;
    snprintf(line, sizeof line, "SIMS2_SWITCH_AUDIO_OPEN init=0x%x start=0x%x", rc, start_rc);
    emit(line);
    if (R_FAILED(start_rc)) {
        emit("SIMS2_SWITCH_BOOT_OK");
        return 1;
    }

    int offset = 0;
    for (int i = 0; i < TOTAL_BUFFERS; i++) {
        int idx = i & 1;
        fill_sine(pcm[idx], BUFFER_FRAMES, offset);
        offset += BUFFER_FRAMES;
        bufs[idx].next = NULL;
        bufs[idx].buffer = pcm[idx];
        bufs[idx].buffer_size = ALIGNED_BYTES;
        bufs[idx].data_size = BUFFER_BYTES;
        bufs[idx].data_offset = 0;
        AudioOutBuffer *released = NULL;
        Result prc = audoutPlayBuffer(&bufs[idx], &released);
        if (i == 0 || R_FAILED(prc)) {
            snprintf(line, sizeof line, "SIMS2_SWITCH_AUDIO_WRITE idx=%d rc=0x%x", i, prc);
            emit(line);
        }
        if (R_FAILED(prc))
            break;
        svcSleepThread(85000000);
    }

    audoutStopAudioOut();
    audoutExit();
    emit("SIMS2_SWITCH_AUDIO_DONE");
    emit("SIMS2_SWITCH_BOOT_OK");
    return 0;
}
