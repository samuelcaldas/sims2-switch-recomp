/* Switch compat wrapper: timegm, clock_nanosleep through the sleep seam, and wall-clock CPU-time clocks.
 * The pinned newlib declares clock_nanosleep but the Switch link has no definition (measured with a link probe). */
#ifndef SWITCH_COMPAT_TIME_H
#define SWITCH_COMPAT_TIME_H

#include_next <time.h>
#include <sys/types.h>
#include "switch_compat_redirect.h"

#ifndef TIMER_ABSTIME
#define TIMER_ABSTIME 1
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Days-from-civil UTC conversion; unlike libc timegm it does not write the normalised fields back. */
time_t compat_timegm(struct tm *fields);
/* Sleeps through compat_sleep_ns; returns an error number (never EINTR), like POSIX clock_nanosleep. */
int compat_clock_nanosleep(clockid_t clock, int flags, const struct timespec *request, struct timespec *remain);
/* Always 0: no time zone database on Horizon (owner acknowledgement pending). */
long switch_utc_offset_seconds(time_t at);

#ifdef __cplusplus
}
#endif

#if SWITCH_COMPAT_ACTIVE
#define timegm compat_timegm
#define clock_nanosleep compat_clock_nanosleep
/* Wall time, not CPU time: Horizon's clock_gettime support for the CPU-time ids is not relied on. */
#undef CLOCK_THREAD_CPUTIME_ID
#undef CLOCK_PROCESS_CPUTIME_ID
#define CLOCK_THREAD_CPUTIME_ID CLOCK_MONOTONIC
#define CLOCK_PROCESS_CPUTIME_ID CLOCK_MONOTONIC
#endif

#endif
