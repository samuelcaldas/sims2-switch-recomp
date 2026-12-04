/* Clock and random source over libnx. See platform_services.h. Switch only. */
#include <switch.h>

#include "platform_services.h"

#define NANOSECONDS_PER_MILLISECOND 1000000u

static uint64_t libnx_now_ms(void *user)
{
    (void)user;
    return armTicksToNs(armGetSystemTick()) / NANOSECONDS_PER_MILLISECOND;
}

static bool libnx_fill(void *user, void *out, size_t length)
{
    (void)user;
    randomGet(out, length);
    return true;
}

struct monotonic_clock monotonic_clock_platform(void)
{
    struct monotonic_clock clock = {0, libnx_now_ms};
    return clock;
}

struct random_source random_source_platform(void)
{
    struct random_source source = {0, libnx_fill};
    return source;
}
