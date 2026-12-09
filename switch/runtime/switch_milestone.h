/* Switch milestone markers and the budgeted log sink (spike, not playable).
 * Every marker is one line on the debug output; the emulator gate reads them. */
#ifndef SWITCH_MILESTONE_H
#define SWITCH_MILESTONE_H

#include <stddef.h>
#include <stdint.h>
#include "switch_hooks.h"

struct milestone_sink {
    void (*emit_line)(const char *line);
};

/* Bind where lines go; NULL restores the default (svcOutputDebugString plus printf on device). */
void switch_milestone_bind(const struct milestone_sink *sink);

/* "<tag> <first>[ <second>]" into buffer; returns the length, or 0 when it does not fit. */
size_t switch_milestone_format(char *buffer, size_t capacity, const char *tag,
                               const char *first, const char *second);

int switch_milestone_stopped(void);

/* "SIMS2_SWITCH_EXCEPTION <detail>": the facts of a native CPU exception (switch_exception_detail.h). Unlike
 * a STOP line it is not subject to the STOP latch, so an earlier STOP cannot hide it. */
void switch_milestone_exception(const char *detail);

/* Detail of a "STOP fatal" line: "rc=0x<8 hex> module=<m> description=<d> caller=+0x<8 hex>"; caller is
 * the call site's offset from the start of the executable. Returns the length, or 0 when it does not fit. */
size_t switch_fatal_detail(char *buffer, size_t capacity, uint32_t result, uintptr_t caller_offset);
unsigned switch_log_dropped(void);

/* Test only: clears the latch, the budgets and the import set. */
void switch_milestone_reset_for_test(void);

#endif
