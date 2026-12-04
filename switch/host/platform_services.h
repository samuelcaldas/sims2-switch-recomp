/* platform_services: the clock and random-bytes seams for the Switch host layer.
 *
 * Purpose: logic never calls the system directly; it receives these tables. Implementations:
 * platform_posix.c (host tests and any POSIX build) and platform_libnx.c (armGetSystemTick and
 * randomGet, compile-checked under devkitA64 and exercised by the app-layer probe NRO).
 * Contract: now_ms is monotonic (never decreases) and starts near zero or at an arbitrary epoch;
 * callers use differences only. fill returns false when the platform cannot supply randomness.
 */
#ifndef SWITCH_HOST_PLATFORM_SERVICES_H
#define SWITCH_HOST_PLATFORM_SERVICES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct monotonic_clock {
    void *user;
    uint64_t (*now_ms)(void *user);
};

struct random_source {
    void *user;
    bool (*fill)(void *user, void *out, size_t length);
};

struct monotonic_clock monotonic_clock_platform(void);
struct random_source random_source_platform(void);

#endif
