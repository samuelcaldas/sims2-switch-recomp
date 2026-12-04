/* Clock and random source over POSIX. See platform_services.h. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <time.h>

#include "platform_services.h"

static uint64_t posix_now_ms(void *user)
{
    struct timespec now;
    (void)user;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000u + (uint64_t)now.tv_nsec / 1000000u;
}

static bool urandom_fill(void *user, void *out, size_t length)
{
    FILE *source = fopen("/dev/urandom", "rb");
    size_t got;
    (void)user;
    if (!source)
        return false;
    got = fread(out, 1, length, source);
    fclose(source);
    return got == length;
}

struct monotonic_clock monotonic_clock_platform(void)
{
    struct monotonic_clock clock = {0, posix_now_ms};
    return clock;
}

struct random_source random_source_platform(void)
{
    struct random_source source = {0, urandom_fill};
    return source;
}
