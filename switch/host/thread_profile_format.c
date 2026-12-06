#include <stdio.h>
#include <string.h>

#include "thread_profile_internal.h"

static const char SEPARATOR[] = " | ";

static void start_line(struct thread_profile_lines *lines)
{
    struct thread_profile_report *report = lines->report;
    const char *continuation = report->count == 0 ? "" : " (cont.)";
    snprintf(report->lines[report->count], THREAD_PROFILE_LINE_BYTES, "[thread-profile] %s%s", lines->title, continuation);
    ++report->count;
}

void thread_profile_lines_begin(struct thread_profile_lines *lines, struct thread_profile_report *report, const char *title)
{
    *lines = (struct thread_profile_lines){report, title, 0, 0};
    report->count = 0;
    start_line(lines);
}

static size_t room_on_current_line(const struct thread_profile_lines *lines)
{
    const struct thread_profile_report *report = lines->report;
    size_t used = strlen(report->lines[report->count - 1]);
    size_t reserve = report->count == THREAD_PROFILE_MAX_LINES ? THREAD_PROFILE_TAIL_RESERVE : 0;
    size_t limit = THREAD_PROFILE_LINE_BYTES - 1 - reserve;
    return used < limit ? limit - used : 0;
}

static bool make_room(struct thread_profile_lines *lines, size_t needed)
{
    if (room_on_current_line(lines) >= needed)
        return true;
    if (lines->report->count >= THREAD_PROFILE_MAX_LINES)
        return false;
    start_line(lines);
    return room_on_current_line(lines) >= needed;
}

void thread_profile_lines_add(struct thread_profile_lines *lines, const char *entry)
{
    size_t needed = strlen(SEPARATOR) + strlen(entry);
    ++lines->entries;
    if (lines->hidden == 0 && make_room(lines, needed)) {
        strcat(lines->report->lines[lines->report->count - 1], SEPARATOR);
        strcat(lines->report->lines[lines->report->count - 1], entry);
        return;
    }
    ++lines->hidden;
}

void thread_profile_lines_end(struct thread_profile_lines *lines)
{
    char *last = lines->report->lines[lines->report->count - 1];
    if (lines->hidden == 0)
        return;
    snprintf(last + strlen(last), THREAD_PROFILE_LINE_BYTES - strlen(last), "%s+%u more", SEPARATOR, lines->hidden);
}

uint64_t thread_profile_percent(uint64_t part, uint64_t whole)
{
    if (whole == 0)
        return 0;
    if (part > (UINT64_MAX - whole / 2) / 100)
        return THREAD_PROFILE_PERCENT_CEILING;
    uint64_t percent = (part * 100 + whole / 2) / whole;
    return percent > THREAD_PROFILE_PERCENT_CEILING ? THREAD_PROFILE_PERCENT_CEILING : percent;
}

uint64_t thread_profile_slot_total(const struct thread_profile_slot *slot)
{
    uint64_t total = 0;
    for (unsigned core = 0; core < THREAD_PROFILE_CORES; ++core)
        total = slot->delta[core] > UINT64_MAX - total ? UINT64_MAX : total + slot->delta[core];
    return total;
}

bool thread_profile_is_busy(const struct thread_profile_slot *slot, uint64_t window_ticks)
{
    uint64_t one_percent = window_ticks / 100 + (window_ticks % 100 != 0);
    return window_ticks != 0 && thread_profile_slot_total(slot) >= one_percent;
}

static size_t append_core(char *out, size_t capacity, size_t length, unsigned core, const struct thread_profile_slot *slot, uint64_t window)
{
    if (slot->delta[core] == 0 || length >= capacity)
        return length;
    int written = snprintf(out + length, capacity - length, " core%u %llu%%", core,
                           (unsigned long long)thread_profile_percent(slot->delta[core], window));
    return length + (written > 0 ? (size_t)written : 0);
}

void thread_profile_format_entry(char *out, size_t capacity, const struct thread_profile_slot *slot, uint64_t window_ticks)
{
    int written = snprintf(out, capacity, "%s:", slot->name);
    size_t length = written > 0 ? (size_t)written : 0;
    for (unsigned core = 0; core < THREAD_PROFILE_CORES; ++core)
        length = append_core(out, capacity, length, core, slot, window_ticks);
}
