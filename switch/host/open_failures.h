/* open_failures: names the file a game keeps failing to open.
 *
 * Purpose: the console run of 2026-12-06 (hw-run-20261206-184614) spent 509 s on the "intro town" loading
 * screen with about 10 000 file opens per 2 s, none succeeding (no close, no read), and then lost an object
 * the game had asked a service for. The iostat line counts the opens but not which file; this module finds
 * the paths that fail again and again so the next log says what the game is waiting for.
 * Rules: pure and host-tested. Each failing open is counted per path (FNV-1a hash plus the path, in a table
 * of OPEN_FAILURES_SLOTS entries probed OPEN_FAILURES_PROBES deep). A line is produced when a path reaches
 * OPEN_FAILURES_HOT failures and again at OPEN_FAILURES_REPEAT; paths failing once or twice (normal probing of
 * optional files) say nothing. When the probe window is full, a path with a single failure is evicted for the
 * new one; paths already failing repeatedly are kept. At most OPEN_FAILURES_MAX_LINES lines per run, the last
 * one saying the budget is spent. A path longer than OPEN_FAILURES_PATH_BYTES - 1 is cut in the line only.
 * Failure: a NULL argument, an empty path or a zero capacity yields 0 (no line). Not thread safe: the caller
 * serialises.
 */
#ifndef SWITCH_HOST_OPEN_FAILURES_H
#define SWITCH_HOST_OPEN_FAILURES_H

#include <stddef.h>
#include <stdint.h>

#define OPEN_FAILURES_SLOTS 1024
#define OPEN_FAILURES_PROBES 32
#define OPEN_FAILURES_PATH_BYTES 160
#define OPEN_FAILURES_LINE_BYTES 256
#define OPEN_FAILURES_HOT 50u
#define OPEN_FAILURES_REPEAT 5000u
#define OPEN_FAILURES_MAX_LINES 24u

struct open_failure_slot {
    uint32_t hash;
    uint32_t count;
    char path[OPEN_FAILURES_PATH_BYTES];
};

struct open_failures {
    struct open_failure_slot slots[OPEN_FAILURES_SLOTS];
    unsigned lines;
};

void open_failures_init(struct open_failures *failures);

/* Counts one failed open; returns the length of the line to log, or 0 when there is nothing to say. */
size_t open_failures_note(struct open_failures *failures, const char *path, uint32_t access, uint32_t disposition,
                          uint32_t win32_error, char *line, size_t capacity);

#endif
