/* Shared by the thread_profile sources only: the line writer and the number formatting. */
#ifndef SWITCH_HOST_THREAD_PROFILE_INTERNAL_H
#define SWITCH_HOST_THREAD_PROFILE_INTERNAL_H

#include "thread_profile.h"

#define THREAD_PROFILE_ENTRY_BYTES 128u
/* Room kept on the last line for " | +NN more". */
#define THREAD_PROFILE_TAIL_RESERVE 16u

/* Builds the lines of one report: "[thread-profile] <title> | entry | entry", a new "(cont.)" line when an entry
 * does not fit, at most THREAD_PROFILE_MAX_LINES lines, then "+N more" for the entries that did not fit. */
struct thread_profile_lines {
    struct thread_profile_report *report;
    const char *title;
    unsigned hidden, entries;
};

void thread_profile_lines_begin(struct thread_profile_lines *lines, struct thread_profile_report *report, const char *title);
void thread_profile_lines_add(struct thread_profile_lines *lines, const char *entry);
void thread_profile_lines_end(struct thread_profile_lines *lines);

struct window_span {
    uint64_t elapsed, frequency;   /* system ticks of the window just closed, and per second */
};

/* The one-time "start" lines (thread count, window, platform facts, names), and the lines of a closed window
 * (reads of the threads already stored in the slots' deltas). Both fill report. */
unsigned thread_profile_write_header(const struct thread_profile *profile, struct thread_profile_report *report);
void thread_profile_write_window(const struct thread_profile *profile, struct thread_profile_report *report, const struct window_span *span);

/* "name: core0 61% core1 3% other 12%": the cores that had ticks, then what only the total counted (from 1%),
 * as shares of window_ticks. */
void thread_profile_format_entry(char *out, size_t capacity, const struct thread_profile_slot *slot, uint64_t window_ticks);

/* part / whole in percent, rounded, never above THREAD_PROFILE_PERCENT_CEILING; 0 for a zero whole. */
uint64_t thread_profile_percent(uint64_t part, uint64_t whole);

/* The ticks a thread spent in the window: its total, or its cores' sum when that is larger (saturating). */
uint64_t thread_profile_slot_total(const struct thread_profile_slot *slot);

/* True from 1% of the window on (the threshold for being listed). */
bool thread_profile_is_busy(const struct thread_profile_slot *slot, uint64_t window_ticks);

#endif
