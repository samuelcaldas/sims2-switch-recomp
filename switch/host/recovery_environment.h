/* recovery_environment: wires the recovery_environment of switch/app/neighborhood_recovery.h to
 * real services: SHA-256 over a file read through stdio, a v4 UUID from a random_source, and the
 * monotonic clock in milliseconds.
 *
 * make_uuid cannot report failure (the interface returns void). If the random source fails, the
 * bytes are derived from the clock and a per-host counter so every UUID in this process stays
 * unique; such UUIDs are predictable (INFERRED acceptable: they only name recovery folders).
 */
#ifndef SWITCH_HOST_RECOVERY_ENVIRONMENT_H
#define SWITCH_HOST_RECOVERY_ENVIRONMENT_H

#include <stdint.h>

#include "file_system_posix.h"
#include "neighborhood_recovery.h"
#include "platform_services.h"

struct recovery_host {
    const struct file_system_posix *files_state;
    struct monotonic_clock clock;
    struct random_source random;
    uint64_t fallback_counter;
};

/* `host` must outlive the returned environment. */
struct recovery_environment recovery_environment_make(const struct file_system *files,
                                                      struct recovery_host *host);

#endif
