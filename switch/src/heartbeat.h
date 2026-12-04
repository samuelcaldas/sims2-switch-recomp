#ifndef SWITCH_SRC_HEARTBEAT_H
#define SWITCH_SRC_HEARTBEAT_H

#include <stddef.h>
#include <stdint.h>

#define HEARTBEAT_INTERVAL_MS 1000u

struct heartbeat_deps {
    void (*sleep_milliseconds)(uint32_t milliseconds); /* svcSleepThread wrapper on device */
    void (*emit_line)(const char *line);               /* svcOutputDebugString on device */
};

/*
 * Writes "SIMS2_SWITCH_HEARTBEAT <sequence>" (decimal, no newline) and returns its length.
 * Returns 0 on a NULL buffer or when capacity cannot hold the line plus a terminator.
 */
size_t heartbeat_format_line(char *buffer, size_t capacity, uint32_t sequence);

/* Emits one line, then sleeps HEARTBEAT_INTERVAL_MS, for each of count iterations (sequence from 1). */
void heartbeat_run(const struct heartbeat_deps *deps, uint32_t count);

#endif
