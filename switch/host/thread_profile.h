/* thread_profile: which cores each thread of the process ran on, and how much CPU it used (R1 of
 * docs/sot/switch-cpu-cores.md). Pure logic, no libnx: the table of threads, the per-window deltas and the
 * log lines. The libnx side (the pthread_create wrapper, svcGetInfo, the system tick) is
 * switch/runtime/switch_thread_profile_libnx.c, which plugs into the source seam below.
 *
 * Usage: every thread takes a slot (thread_profile_reserve, from its creator), attaches its kernel handle
 * from its own start (thread_profile_attach) and frees the slot when its routine returns
 * (thread_profile_release). thread_profile_sample is called often (the heartbeat); it only does work when a
 * window of THREAD_PROFILE_WINDOW_SECONDS has passed, and then fills the log lines for that window:
 *   "[thread-profile] 2.0 s | game: core0 61% core1 3% | t+0x1234#3: core1 38% | idle 5"
 * ("untracked N" comes first: N threads did not fit the table, so the lines are incomplete)
 * A percentage is the thread's ticks on that core in the window over the window's system ticks, so 100% is
 * one whole core and a thread can never exceed it (a larger value means the two counters use other units).
 * "other N%" is what the thread's total counted beyond its cores (from 1%): a platform that cannot split the
 * ticks by core, as the Ryujinx emulator cannot, shows its threads as "other" only.
 * Threads under 1% in total are only counted ("idle N"). Lines never exceed THREAD_PROFILE_LINE_BYTES and
 * never cut an entry; more entries than THREAD_PROFILE_MAX_LINES lines hold end in "+N more".
 *
 * Failure rules: a tick read that fails before any read has worked turns the profile off with one line
 * "[thread-profile] unavailable (rc=0x...)" and no further reads; a read that fails later drops only that
 * thread. A thread that appears later starts from zero ticks, so a new thread is never shown with its
 * lifetime in one window, and a counter that goes backwards counts as no ticks (never negative).
 *
 * Not thread safe: the caller serialises every call (the libnx glue holds one mutex).
 */
#ifndef SWITCH_HOST_THREAD_PROFILE_H
#define SWITCH_HOST_THREAD_PROFILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define THREAD_PROFILE_CAPACITY 64u
#define THREAD_PROFILE_CORES 4u
#define THREAD_PROFILE_NAME_BYTES 24u
#define THREAD_PROFILE_LINE_BYTES 200u
#define THREAD_PROFILE_MAX_LINES 6u
#define THREAD_PROFILE_WINDOW_SECONDS 2u
/* About 30 minutes of 2 s windows, at most 900 x 6 x 200 bytes (about 1 MiB). The bound dates from the file log
 * that stopped for everyone at 1 MiB; the log now rolls (switch/launcher/file_log.c), so it only keeps the profile
 * from taking over the rolling window. */
#define THREAD_PROFILE_MAX_WINDOWS 900u
#define THREAD_PROFILE_NO_SLOT (-1)
#define THREAD_PROFILE_PERCENT_CEILING 9999u
#define THREAD_PROFILE_FACTS_BYTES 96u

/* The ticks a thread has spent since it started: on each core, and in all (total >= the cores' sum when the
 * platform counts both; a platform that cannot tell the total reports 0 or the sum). */
struct thread_profile_ticks {
    uint64_t core[THREAD_PROFILE_CORES];
    uint64_t total;
};

/* What the platform supplies. read_ticks returns 0 or a Horizon result and fills the thread's ticks.
 * describe (optional) fills a short fact string for the header line. */
struct thread_profile_source {
    void *user;
    uint64_t (*now_ticks)(void *user);
    uint64_t (*ticks_per_second)(void *user);
    uint32_t (*read_ticks)(void *user, uint32_t handle, struct thread_profile_ticks *out);
    void (*describe)(void *user, char *out, size_t capacity);
};

enum thread_profile_state { THREAD_PROFILE_FREE, THREAD_PROFILE_RESERVED, THREAD_PROFILE_LIVE, THREAD_PROFILE_FAILED };

struct thread_profile_slot {
    char name[THREAD_PROFILE_NAME_BYTES];
    uint32_t handle;
    enum thread_profile_state state;
    struct thread_profile_ticks baseline, delta;
};

struct thread_profile {
    struct thread_profile_source source;
    struct thread_profile_slot slots[THREAD_PROFILE_CAPACITY];
    uint64_t window_start;
    uint32_t unnamed, refused, windows, reads_succeeded;
    bool started, disabled, finished;
};

/* Room for the window's lines plus one extra whole line (the cap notice). */
struct thread_profile_report {
    char lines[THREAD_PROFILE_MAX_LINES + 1u][THREAD_PROFILE_LINE_BYTES];
    unsigned count;
};

void thread_profile_init(struct thread_profile *profile, const struct thread_profile_source *source);

/* A slot for a thread about to start. A NULL or empty name becomes "t+0x<routine - image_base>#<n>" (n counts
 * the threads that did not name themselves), or "t@0x<routine>" when the routine lies below the image base.
 * Names are cut to THREAD_PROFILE_NAME_BYTES - 1. Returns THREAD_PROFILE_NO_SLOT when all slots are in use (the
 * refusal is counted and shown as "untracked N") or when profile is NULL. */
int thread_profile_reserve(struct thread_profile *profile, const char *name, uintptr_t routine, uintptr_t image_base);

/* The thread's own kernel handle, once it runs. Ignored for a slot that is not reserved. */
void thread_profile_attach(struct thread_profile *profile, int slot, uint32_t handle);

/* Frees the slot (the thread ended, or never started). Ignored for a bad or free slot. */
void thread_profile_release(struct thread_profile *profile, int slot);

/* Threads that have a slot (reserved, live or failed). */
unsigned thread_profile_thread_count(const struct thread_profile *profile);

/* The log lines due now, in report->lines. Returns report->count: 0 when no window has passed, after the profile
 * turned itself off or after the window cap. The first call only starts the first window and returns the header. */
unsigned thread_profile_sample(struct thread_profile *profile, struct thread_profile_report *report);

/* "t+0x1234" for a routine inside the image, "t@0x..." for one below image_base. */
void thread_profile_routine_name(char *out, size_t capacity, uintptr_t routine, uintptr_t image_base);

#endif
