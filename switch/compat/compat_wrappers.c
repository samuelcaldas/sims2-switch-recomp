/* Switch compat: portable bodies behind the wrapper headers (sched, time, unistd, fnmatch, pthread, sys/resource).
 * Libnx is reached only through the seams in compat_seams.h. */
#include <ctype.h>
#include <errno.h>
#include <fnmatch.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>
#include "compat_seams.h"

#undef sched_getaffinity
#undef sched_setaffinity
#undef timegm
#undef clock_nanosleep
#undef sysconf
#undef fnmatch
#undef pthread_getattr_np
#undef pthread_setname_np
#undef getpriority
#undef setpriority

enum { APPLICATION_CORES = 3, COMPAT_PAGE_SIZE = 4096, FOLD_BUFFER_SIZE = 1024 };
enum { SECONDS_PER_DAY = 86400, NANOSECONDS_PER_SECOND = 1000000000 };

int compat_cpu_count(const cpu_set_t *set)
{
    int count = 0;
    for (int cpu = 0; cpu < CPU_SETSIZE; cpu++)
        count += CPU_ISSET(cpu, set) ? 1 : 0;
    return count;
}

int compat_sched_getaffinity(pid_t pid, size_t size, cpu_set_t *set)
{
    (void)pid;
    if (set == NULL || size < sizeof(cpu_set_t)) {
        errno = EINVAL;
        return -1;
    }
    CPU_ZERO(set);
    for (int core = 0; core < APPLICATION_CORES; core++)
        CPU_SET(core, set);
    return 0;
}

static int core_mask_of(const cpu_set_t *set, uint64_t *mask)
{
    *mask = 0;
    for (int cpu = 0; cpu < CPU_SETSIZE; cpu++) {
        if (!CPU_ISSET(cpu, set))
            continue;
        if (cpu >= APPLICATION_CORES)
            return -1;
        *mask |= 1ull << cpu;
    }
    return *mask == 0 ? -1 : 0;
}

int compat_sched_setaffinity(pid_t pid, size_t size, const cpu_set_t *set)
{
    uint64_t mask;
    (void)pid;
    if (set == NULL || size < sizeof(cpu_set_t) || core_mask_of(set, &mask) != 0) {
        errno = EINVAL;
        return -1;
    }
    if (compat_set_core_mask(mask) != 0) {
        errno = EINVAL;
        return -1;
    }
    return 0;
}

static int64_t days_from_civil(int64_t year, int month, int day)
{
    int64_t shifted = month <= 2 ? year - 1 : year;
    int64_t era = (shifted >= 0 ? shifted : shifted - 399) / 400;
    int64_t year_of_era = shifted - era * 400;
    int64_t day_of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    int64_t day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
    return era * 146097 + day_of_era - 719468;
}

time_t compat_timegm(struct tm *fields)
{
    int64_t months = (int64_t)fields->tm_year * 12 + fields->tm_mon;
    int64_t year = 1900 + (months >= 0 ? months / 12 : (months - 11) / 12);
    int month = (int)(months - (year - 1900) * 12) + 1;
    int64_t days = days_from_civil(year, month, fields->tm_mday);
    return (time_t)(days * SECONDS_PER_DAY + fields->tm_hour * 3600 + fields->tm_min * 60 + fields->tm_sec);
}

long switch_utc_offset_seconds(time_t at)
{
    (void)at;
    return 0;
}

static int64_t nanoseconds_until(clockid_t clock, const struct timespec *deadline)
{
    struct timespec now;
    if (clock_gettime(clock, &now) != 0)
        return 0;
    return ((int64_t)deadline->tv_sec - now.tv_sec) * NANOSECONDS_PER_SECOND + (deadline->tv_nsec - now.tv_nsec);
}

int compat_clock_nanosleep(clockid_t clock, int flags, const struct timespec *request, struct timespec *remain)
{
    int64_t nanoseconds;
    if (request == NULL || request->tv_nsec < 0 || request->tv_nsec >= NANOSECONDS_PER_SECOND)
        return EINVAL;
    nanoseconds = (flags & TIMER_ABSTIME) ? nanoseconds_until(clock, request)
                                          : (int64_t)request->tv_sec * NANOSECONDS_PER_SECOND + request->tv_nsec;
    if (nanoseconds > 0)
        compat_sleep_ns(nanoseconds);
    if (remain != NULL)
        memset(remain, 0, sizeof *remain);
    return 0;
}

long compat_sysconf(int name)
{
    if (name == _SC_PAGESIZE)
        return COMPAT_PAGE_SIZE;
    if (name == _SC_NPROCESSORS_CONF || name == _SC_NPROCESSORS_ONLN)
        return APPLICATION_CORES;
    errno = EINVAL;
    return -1;
}

static int fold_into(char *buffer, const char *text)
{
    size_t length = strlen(text);
    if (length >= FOLD_BUFFER_SIZE)
        return -1;
    for (size_t index = 0; index <= length; index++)
        buffer[index] = (char)tolower((unsigned char)text[index]);
    return 0;
}

int compat_fnmatch(const char *pattern, const char *name, int flags)
{
    char folded_pattern[FOLD_BUFFER_SIZE];
    char folded_name[FOLD_BUFFER_SIZE];
    if (!(flags & FNM_CASEFOLD))
        return fnmatch(pattern, name, flags);
    if (fold_into(folded_pattern, pattern) != 0 || fold_into(folded_name, name) != 0)
        return fnmatch(pattern, name, flags);
    return fnmatch(folded_pattern, folded_name, flags & ~FNM_CASEFOLD);
}

int compat_pthread_getattr_np(pthread_t thread, pthread_attr_t *attr)
{
    void *base;
    size_t size;
    int status;
    if (!pthread_equal(thread, pthread_self()))
        return EINVAL;
    if (compat_thread_stack(&base, &size) != 0)
        return ENOSYS;
    status = pthread_attr_init(attr);
    if (status != 0)
        return status;
    return pthread_attr_setstack(attr, base, size);
}

int compat_pthread_setname_np(pthread_t thread, const char *name)
{
    (void)thread;
    (void)name;
    return 0;
}

int compat_getpriority(int which, id_t who)
{
    (void)which;
    (void)who;
    return 0;
}

int compat_setpriority(int which, id_t who, int priority)
{
    (void)which;
    (void)who;
    (void)priority;
    return 0;
}
