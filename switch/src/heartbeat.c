/* Soak heartbeat: one numbered line per second so the emulator runner can count liveness. */
#include "heartbeat.h"

#include <stdio.h>

#define HEARTBEAT_PREFIX "SIMS2_SWITCH_HEARTBEAT "
#define HEARTBEAT_LINE_CAPACITY 48u

size_t heartbeat_format_line(char *buffer, size_t capacity, uint32_t sequence)
{
    if (buffer == NULL || capacity == 0)
        return 0;
    char line[HEARTBEAT_LINE_CAPACITY];
    int length = snprintf(line, sizeof line, HEARTBEAT_PREFIX "%lu", (unsigned long)sequence);
    if (length < 0 || (size_t)length >= capacity)
        return 0;
    snprintf(buffer, capacity, "%s", line);
    return (size_t)length;
}

void heartbeat_run(const struct heartbeat_deps *deps, uint32_t count)
{
    char line[HEARTBEAT_LINE_CAPACITY];
    for (uint32_t sequence = 1; sequence <= count; sequence++) {
        heartbeat_format_line(line, sizeof line, sequence);
        deps->emit_line(line);
        deps->sleep_milliseconds(HEARTBEAT_INTERVAL_MS);
        if (sequence == UINT32_MAX)
            return;
    }
}
