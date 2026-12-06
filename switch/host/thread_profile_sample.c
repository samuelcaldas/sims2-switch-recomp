#include <stdio.h>
#include <string.h>

#include "thread_profile_internal.h"

static bool source_is_complete(const struct thread_profile *profile)
{
    const struct thread_profile_source *source = &profile->source;
    return source->now_ticks != NULL && source->ticks_per_second != NULL && source->read_ticks != NULL;
}

static uint64_t window_ticks(uint64_t frequency)
{
    return frequency > UINT64_MAX / THREAD_PROFILE_WINDOW_SECONDS ? UINT64_MAX : frequency * THREAD_PROFILE_WINDOW_SECONDS;
}

static unsigned turn_off(struct thread_profile *profile, struct thread_profile_report *report, uint32_t result)
{
    profile->disabled = true;
    snprintf(report->lines[0], THREAD_PROFILE_LINE_BYTES, "[thread-profile] unavailable (rc=0x%x)", (unsigned)result);
    report->count = 1;
    return 1;
}

static uint64_t since(uint64_t ticks, uint64_t baseline)
{
    return ticks >= baseline ? ticks - baseline : 0;
}

static void store_ticks(struct thread_profile_slot *slot, const struct thread_profile_ticks *ticks)
{
    for (unsigned core = 0; core < THREAD_PROFILE_CORES; ++core)
        slot->delta.core[core] = since(ticks->core[core], slot->baseline.core[core]);
    slot->delta.total = since(ticks->total, slot->baseline.total);
    slot->baseline = *ticks;
}

/* Reads one thread: its deltas since the last read. Returns 0, or the result that turns the profile off (a
 * failure before any read has worked); a later failure only drops this thread. */
static uint32_t measure_slot(struct thread_profile *profile, struct thread_profile_slot *slot)
{
    struct thread_profile_ticks ticks = {{0}, 0};
    uint32_t result = profile->source.read_ticks(profile->source.user, slot->handle, &ticks);
    if (result != 0) {
        slot->state = THREAD_PROFILE_FAILED;
        return profile->reads_succeeded == 0 ? result : 0;
    }
    ++profile->reads_succeeded;
    store_ticks(slot, &ticks);
    return 0;
}

static uint32_t measure_index(struct thread_profile *profile, unsigned index)
{
    struct thread_profile_slot *slot = &profile->slots[index];
    return slot->state == THREAD_PROFILE_LIVE ? measure_slot(profile, slot) : 0;
}

static uint32_t measure_live_threads(struct thread_profile *profile)
{
    uint32_t result = 0;
    for (unsigned index = 0; index < THREAD_PROFILE_CAPACITY && result == 0; ++index)
        result = measure_index(profile, index);
    return result;
}

static unsigned finish_with_notice(struct thread_profile *profile, struct thread_profile_report *report)
{
    profile->finished = true;
    snprintf(report->lines[report->count], THREAD_PROFILE_LINE_BYTES,
             "[thread-profile] stopped after %u windows (the file log has a size cap)", THREAD_PROFILE_MAX_WINDOWS);
    return ++report->count;
}

static unsigned close_window(struct thread_profile *profile, struct thread_profile_report *report, uint64_t now, uint64_t frequency)
{
    struct window_span span = {now - profile->window_start, frequency};
    uint32_t result = measure_live_threads(profile);
    if (result != 0)
        return turn_off(profile, report, result);
    profile->window_start = now;
    ++profile->windows;
    thread_profile_write_window(profile, report, &span);
    return profile->windows < THREAD_PROFILE_MAX_WINDOWS ? report->count : finish_with_notice(profile, report);
}

static unsigned open_first_window(struct thread_profile *profile, struct thread_profile_report *report, uint64_t now)
{
    uint32_t result = measure_live_threads(profile);
    if (result != 0)
        return turn_off(profile, report, result);
    profile->started = true;
    profile->window_start = now;
    return thread_profile_write_header(profile, report);
}

static unsigned sample_at(struct thread_profile *profile, struct thread_profile_report *report, uint64_t frequency)
{
    uint64_t now = profile->source.now_ticks(profile->source.user);
    if (!profile->started)
        return open_first_window(profile, report, now);
    if (now < profile->window_start)
        profile->window_start = now;
    if (now - profile->window_start < window_ticks(frequency))
        return 0;
    return close_window(profile, report, now, frequency);
}

unsigned thread_profile_sample(struct thread_profile *profile, struct thread_profile_report *report)
{
    if (profile == NULL || report == NULL)
        return 0;
    report->count = 0;
    if (profile->disabled || profile->finished || !source_is_complete(profile))
        return 0;
    uint64_t frequency = profile->source.ticks_per_second(profile->source.user);
    return frequency == 0 ? 0 : sample_at(profile, report, frequency);
}
