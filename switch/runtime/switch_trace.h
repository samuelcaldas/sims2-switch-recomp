/* Switch bring-up trace (spike, not playable): low-noise "SIMS2_SWITCH_TRACE <point> <detail>" lines and a
 * progress record the heartbeat prints only when it changed, so a frozen point means blocked and a climbing
 * count means spinning. Thread-safe; the trace line budget is TRACE_LINE_BUDGET. */
#ifndef SWITCH_TRACE_H
#define SWITCH_TRACE_H

#include <stddef.h>
#include "switch_milestone.h"

#define TRACE_LINE_BUDGET 400u

/* Bind where trace lines go; NULL restores printf. */
void switch_trace_bind(const struct milestone_sink *sink);

/* Records point as the latest progress point, counts it, and emits one line while the budget lasts. */
void switch_trace(const char *point, const char *format, ...) __attribute__((format(printf, 2, 3)));

/* Writes "SIMS2_SWITCH_PROGRESS point=<p> count=<n>" and returns its length when the record changed since the
 * previous call, else 0 (nothing written). */
size_t switch_trace_progress(char *buffer, size_t capacity);

/* Test only: clears the record and the budget. */
void switch_trace_reset_for_test(void);

#endif
