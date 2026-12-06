#include <stdio.h>
#include <string.h>

#include "thread_profile_internal.h"

static void add_facts(const struct thread_profile *profile, struct thread_profile_lines *lines)
{
    char facts[THREAD_PROFILE_FACTS_BYTES] = "";
    if (profile->source.describe == NULL)
        return;
    profile->source.describe(profile->source.user, facts, sizeof facts);
    facts[sizeof facts - 1] = '\0';
    if (facts[0] != '\0')
        thread_profile_lines_add(lines, facts);
}

static void add_names(const struct thread_profile *profile, struct thread_profile_lines *lines)
{
    for (unsigned index = 0; index < THREAD_PROFILE_CAPACITY; ++index)
        if (profile->slots[index].state != THREAD_PROFILE_FREE)
            thread_profile_lines_add(lines, profile->slots[index].name);
}

static void add_summary(struct thread_profile_lines *lines, unsigned threads)
{
    char entry[THREAD_PROFILE_ENTRY_BYTES];
    snprintf(entry, sizeof entry, "%u thread%s", threads, threads == 1 ? "" : "s");
    thread_profile_lines_add(lines, entry);
    snprintf(entry, sizeof entry, "window %u s", THREAD_PROFILE_WINDOW_SECONDS);
    thread_profile_lines_add(lines, entry);
}

unsigned thread_profile_write_header(const struct thread_profile *profile, struct thread_profile_report *report)
{
    struct thread_profile_lines lines;
    thread_profile_lines_begin(&lines, report, "start");
    add_summary(&lines, thread_profile_thread_count(profile));
    add_facts(profile, &lines);
    add_names(profile, &lines);
    thread_profile_lines_end(&lines);
    return report->count;
}

static void insert_by_share(const struct thread_profile *profile, uint8_t *order, unsigned count, unsigned index)
{
    uint64_t total = thread_profile_slot_total(&profile->slots[index]);
    unsigned at = count;
    while (at > 0 && thread_profile_slot_total(&profile->slots[order[at - 1]]) < total) {
        order[at] = order[at - 1];
        --at;
    }
    order[at] = (uint8_t)index;
}

/* 1 when the thread is listed (kept in order, busiest first, equal shares by slot); idle ones are only counted. */
static unsigned tally(const struct thread_profile *profile, unsigned index, uint64_t elapsed, uint8_t *order, unsigned busy, unsigned *idle)
{
    const struct thread_profile_slot *slot = &profile->slots[index];
    if (slot->state != THREAD_PROFILE_LIVE)
        return 0;
    if (!thread_profile_is_busy(slot, elapsed)) {
        ++*idle;
        return 0;
    }
    insert_by_share(profile, order, busy, index);
    return 1;
}

static void add_count(struct thread_profile_lines *lines, const char *label, unsigned count)
{
    char entry[THREAD_PROFILE_ENTRY_BYTES];
    if (count == 0)
        return;
    snprintf(entry, sizeof entry, "%s %u", label, count);
    thread_profile_lines_add(lines, entry);
}

static void add_busy(struct thread_profile_lines *lines, const struct thread_profile *profile, const uint8_t *order, unsigned busy, uint64_t elapsed)
{
    char entry[THREAD_PROFILE_ENTRY_BYTES];
    for (unsigned rank = 0; rank < busy; ++rank) {
        thread_profile_format_entry(entry, sizeof entry, &profile->slots[order[rank]], elapsed);
        thread_profile_lines_add(lines, entry);
    }
}

static unsigned rank_busy(const struct thread_profile *profile, uint64_t elapsed, uint8_t *order, unsigned *idle)
{
    unsigned busy = 0;
    for (unsigned index = 0; index < THREAD_PROFILE_CAPACITY; ++index)
        busy += tally(profile, index, elapsed, order, busy, idle);
    return busy;
}

void thread_profile_write_window(const struct thread_profile *profile, struct thread_profile_report *report, const struct window_span *span)
{
    uint8_t order[THREAD_PROFILE_CAPACITY];
    struct thread_profile_lines lines;
    char title[THREAD_PROFILE_NAME_BYTES];
    unsigned idle = 0, busy = rank_busy(profile, span->elapsed, order, &idle);
    snprintf(title, sizeof title, "%.1f s", (double)span->elapsed / (double)span->frequency);
    thread_profile_lines_begin(&lines, report, title);
    add_busy(&lines, profile, order, busy, span->elapsed);
    add_count(&lines, "idle", idle);
    add_count(&lines, "untracked", profile->refused);
    if (lines.entries == 0)
        thread_profile_lines_add(&lines, "no threads");
    thread_profile_lines_end(&lines);
}
