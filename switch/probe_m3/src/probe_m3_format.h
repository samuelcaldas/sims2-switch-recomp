#ifndef SIMS2_PROBE_M3_FORMAT_H
#define SIMS2_PROBE_M3_FORMAT_H

#include <stddef.h>
#include <stdint.h>

/*
 * Format "PROBE3 <key>=<value>" (decimal, negative allowed) into buffer.
 * Returns the characters written, excluding the terminator. Returns 0 on invalid
 * input (NULL or empty key, NULL buffer, zero capacity) or when the line plus
 * terminator does not fit in capacity; the buffer is not written past capacity.
 */
size_t probe3_format_value(char *buffer, size_t capacity, const char *key, int64_t value);

#endif
