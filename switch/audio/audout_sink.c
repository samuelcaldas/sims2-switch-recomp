#include "audout_sink.h"

Result audio_device_open(struct audio_device_sink *sink)
{
    Result result = audoutInitialize();
    if (R_FAILED(result))
        return result;
    sink->opened = true;
    if (audoutGetSampleRate() != AUDIO_RATE || audoutGetChannelCount() != AUDIO_CHANNELS ||
        audoutGetPcmFormat() != PcmFormat_Int16)
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    sink->buffer = (AudioOutBuffer){.buffer = sink->samples, .buffer_size = sizeof sink->samples,
                                   .data_size = OUTPUT_FRAMES * AUDIO_CHANNELS * sizeof(int16_t)};
    return audoutStartAudioOut();
}

void audio_device_close(struct audio_device_sink *sink)
{
    if (sink->opened)
        audoutExit();
    sink->opened = false;
    sink->queued = false;
}

Result audio_device_poll(struct audio_device_sink *sink)
{
    if (!sink->queued)
        return 0;
    AudioOutBuffer *released = NULL;
    u32 count = 0;
    Result result = audoutGetReleasedAudioOutBuffer(&released, &count);
    if (R_FAILED(result) || !count)
        return result;
    if (count != 1 || released != &sink->buffer)
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    sink->queued = false;
    return 0;
}

Result audio_device_submit(struct audio_device_sink *sink)
{
    Result result = audoutAppendAudioOutBuffer(&sink->buffer);
    sink->queued = R_SUCCEEDED(result);
    return result;
}
