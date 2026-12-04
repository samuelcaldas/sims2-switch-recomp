/* Host test for the switch/compat wrapper headers and switch/compat/compat_wrappers.c.
 * Built three ways by tools/check_switch_compat_wrappers.py:
 *   plain       no wrapper include path: baseline host-libc output
 *   wrapped     wrappers on the include path, no redirect: output must equal the baseline
 *   redirect    -DSWITCH_COMPAT_REDIRECT plus compat_wrappers.c: shim values are checked */
#include <errno.h>
#include <fnmatch.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#ifndef SWITCH_COMPAT_REDIRECT
static void print_baseline(void)
{
    struct tm fields = {.tm_year = 100, .tm_mon = 1, .tm_mday = 29, .tm_hour = 12};
    struct timespec tiny = {0, 1000};
    printf("timegm %lld\n", (long long)timegm(&fields));
    printf("nanosleep %d\n", nanosleep(&tiny, NULL));
    printf("getpid_stable %d\n", getpid() == getpid());
    printf("pagesize %ld\n", sysconf(_SC_PAGESIZE));
    printf("pthread_self_equal %d\n", pthread_equal(pthread_self(), pthread_self()));
}
#endif

#ifdef SWITCH_COMPAT_REDIRECT
#include "compat_seams.h"

static int failures;

#define CHECK(condition) do { if (!(condition)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); failures++; } } while (0)

static int64_t last_sleep_ns = -1;
static unsigned char fake_stack[65536];

int compat_random_fill(void *buffer, size_t length) { memset(buffer, 0, length); return 0; }
int compat_set_core_mask(uint64_t mask) { (void)mask; return 0; }
void compat_sleep_ns(int64_t nanoseconds) { last_sleep_ns = nanoseconds; }
int compat_thread_stack(void **base, size_t *size) { *base = fake_stack; *size = sizeof fake_stack; return 0; }

static time_t utc(int year, int month, int day, int hour, int minute, int second)
{
    struct tm fields = {.tm_year = year - 1900, .tm_mon = month - 1, .tm_mday = day,
                        .tm_hour = hour, .tm_min = minute, .tm_sec = second};
    return timegm(&fields);
}

static void test_time(void)
{
    CHECK(utc(1970, 1, 1, 0, 0, 0) == 0);
    CHECK(utc(2000, 2, 29, 12, 0, 0) == 951825600);
    CHECK(utc(2038, 1, 19, 3, 14, 8) == 2147483648LL);
    CHECK(switch_utc_offset_seconds(0) == 0);
    CHECK(CLOCK_THREAD_CPUTIME_ID == CLOCK_MONOTONIC && CLOCK_PROCESS_CPUTIME_ID == CLOCK_MONOTONIC);
}

static void test_affinity(void)
{
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(1, &set);
    CHECK(CPU_ISSET(1, &set) && CPU_COUNT(&set) == 1);
    CHECK(sched_setaffinity(0, sizeof set, &set) == 0);
    CPU_SET(3, &set);
    errno = 0;
    CHECK(sched_setaffinity(0, sizeof set, &set) == -1 && errno == EINVAL);
    CPU_ZERO(&set);
    errno = 0;
    CHECK(sched_setaffinity(0, sizeof set, &set) == -1 && errno == EINVAL);
    CHECK(sched_getaffinity(0, sizeof set, &set) == 0 && CPU_COUNT(&set) == 3 && !CPU_ISSET(3, &set));
}

static void test_sleep(void)
{
    struct timespec until;
    clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_nsec += 5000000;
    if (until.tv_nsec >= 1000000000) { until.tv_nsec -= 1000000000; until.tv_sec++; }
    CHECK(clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL) == 0);
    CHECK(last_sleep_ns > 1000000 && last_sleep_ns <= 5000000);
    clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_sec -= 1;
    last_sleep_ns = -1;
    CHECK(clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL) == 0 && last_sleep_ns == -1);
    until.tv_sec = 0;
    until.tv_nsec = 7000;
    CHECK(clock_nanosleep(CLOCK_MONOTONIC, 0, &until, NULL) == 0 && last_sleep_ns == 7000);
    until.tv_nsec = 2000000000L;
    CHECK(clock_nanosleep(CLOCK_MONOTONIC, 0, &until, NULL) == EINVAL);
}

static void test_misc(void)
{
    pthread_attr_t attr;
    void *base = NULL;
    size_t size = 0;
    CHECK(sysconf(_SC_PAGESIZE) == 4096 && sysconf(_SC_NPROCESSORS_CONF) == 3);
    CHECK(fnmatch("*.PACKAGE", "a.package", FNM_CASEFOLD) == 0);
    CHECK(fnmatch("*.PACKAGE", "a.package", 0) == FNM_NOMATCH);
    CHECK(getpriority(PRIO_PROCESS, 0) == 0 && setpriority(PRIO_PROCESS, 0, -16) == 0);
    CHECK(pthread_setname_np(pthread_self(), "x") == 0);
    CHECK(pthread_getattr_np(pthread_self(), &attr) == 0);
    CHECK(pthread_attr_getstack(&attr, &base, &size) == 0 && base == fake_stack && size == sizeof fake_stack);
    pthread_attr_destroy(&attr);
}

static void run_value_tests(void)
{
    test_time();
    test_affinity();
    test_sleep();
    test_misc();
    if (!failures)
        printf("compat_wrapper checks passed\n");
}
#endif

int main(void)
{
#ifdef SWITCH_COMPAT_REDIRECT
    run_value_tests();
    return failures ? 1 : 0;
#else
    print_baseline();
    return 0;
#endif
}
