/* stall_watchdog: detect an audio output that accepted a buffer and never released it.
 *
 * SND's clock advances only while its FIFO is consumed (android/host/audio.c); an audout that holds its
 * one buffer forever stops the game without any error (the EA intro stall, switch-android-parity.md#audio).
 * After AUDIO_STALL_NS without a release the runtime switches to the null sink, as Android's watchdog
 * reopens a stalled stream. audio_progress_due paces the SIMS2_SWITCH_AUDIO progress lines. */
#ifndef SWITCH_AUDIO_STALL_WATCHDOG_H
#define SWITCH_AUDIO_STALL_WATCHDOG_H

#include <stdbool.h>
#include <stdint.h>

#define AUDIO_STALL_NS 200000000ull            /* about 19 output buffers of 512 frames at 48 kHz */
#define AUDIO_PROGRESS_FRAMES (512ull * 470ull) /* about 5 s of output, a whole number of buffers */
#define AUDIO_PROGRESS_REPORTS 12ull

struct audio_stall_watchdog {
    uint64_t submitted_ns;
    bool armed;
};

/* A buffer was handed to the device at now_ns. */
void audio_stall_submitted(struct audio_stall_watchdog *watchdog, uint64_t now_ns);
/* The device released the buffer. */
void audio_stall_released(struct audio_stall_watchdog *watchdog);
/* True when the submitted buffer has been held for AUDIO_STALL_NS or longer. */
bool audio_stall_expired(const struct audio_stall_watchdog *watchdog, uint64_t now_ns);
/* True at each AUDIO_PROGRESS_FRAMES boundary of output frames, for the first AUDIO_PROGRESS_REPORTS. */
bool audio_progress_due(uint64_t frames);

#endif
