/* pad_trace: the few log lines that say what the controller gave the port.
 *
 * Purpose: on the console of 2026-12-06 the Joy-Cons did nothing and the log could not say why, because
 * only touch events were counted. These lines separate the causes: style=0x0 means libnx recognises no
 * controller for this process; a style with no first-buttons line means a controller is seen but sends
 * nothing; both present with the pointer still dead points downstream of the HID read.
 * Rules: pure and host-tested (no libnx). At most one line per call, and at most PAD_TRACE_MAX_LINES in a
 * whole run (the last of them says the budget is spent). A state line (mode, style set, attributes) comes
 * first and again whenever one of the three changes; then the first non-zero button mask; then the first
 * stick push beyond PAD_TRACE_STICK_THRESHOLD (raw libnx units, a quarter of the range) on either stick.
 * Failure: a NULL argument, a zero capacity or a bad mode logs nothing (returns 0). A line that does not fit
 * is cut and still NUL terminated.
 */
#ifndef SWITCH_HOST_PAD_TRACE_H
#define SWITCH_HOST_PAD_TRACE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hid_snapshot.h"

#define PAD_TRACE_LINE_BYTES 128
#define PAD_TRACE_MAX_LINES 24
#define PAD_TRACE_STICK_THRESHOLD 8000

struct pad_trace {
    uint32_t style_set, attributes;
    enum input_mode mode;
    unsigned lines;
    bool started, buttons_seen, stick_seen;
};

void pad_trace_init(struct pad_trace *trace);

/* Writes the next line into `line` and returns its length, or 0 when there is nothing new to say. */
size_t pad_trace_observe(struct pad_trace *trace, const struct hid_snapshot *snapshot, enum input_mode mode,
                         char *line, size_t capacity);

#endif
