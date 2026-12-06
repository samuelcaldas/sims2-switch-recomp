#include "stall_watchdog.h"

void audio_stall_submitted(struct audio_stall_watchdog *watchdog, uint64_t now_ns)
{
    watchdog->submitted_ns = now_ns;
    watchdog->armed = true;
}

void audio_stall_released(struct audio_stall_watchdog *watchdog)
{
    watchdog->armed = false;
}

bool audio_stall_expired(const struct audio_stall_watchdog *watchdog, uint64_t now_ns)
{
    return watchdog->armed && now_ns - watchdog->submitted_ns >= AUDIO_STALL_NS;
}

bool audio_progress_due(uint64_t frames)
{
    if (!frames || frames % AUDIO_PROGRESS_FRAMES)
        return false;
    return frames / AUDIO_PROGRESS_FRAMES <= AUDIO_PROGRESS_REPORTS;
}
