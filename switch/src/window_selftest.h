#ifndef SWITCH_SRC_WINDOW_SELFTEST_H
#define SWITCH_SRC_WINDOW_SELFTEST_H

#include <stddef.h>
#include <stdint.h>

#include "../platform/svc_port.h"

/* Fixed guest window base; a different value needs a recorded hardware probe and owner approval. */
#define WINDOW_BASE 0x2000000000ull

struct selftest_deps {
    const struct svc_port *port;
    uint64_t (*fill_and_sum)(uintptr_t guest_va, size_t length); /* window_exerciser_fill_and_sum on device */
    void (*emit_line)(const char *line);                          /* svcOutputDebugString on device */
};

/* FNV-1a 64 over data. */
uint64_t window_checksum(const uint8_t *data, size_t length);

/* Name of a failure stage code returned by window_selftest_run (1-based). */
const char *window_selftest_stage_name(int stage_code);

/*
 * Runs bind, reserve, commit, fill, decommit, recommit, zero check, refill, reset,
 * zero check, decommit, release in that order. Emits exactly one line: the last one,
 * "SIMS2_SWITCH_WINDOW_OK <16 hex digits>" after every stage passed, or
 * "SIMS2_SWITCH_WINDOW_FAIL <stage name>" at the first failing stage (no later stage runs).
 * Returns 0 or the failing stage code.
 */
int window_selftest_run(const struct selftest_deps *deps);

#endif
