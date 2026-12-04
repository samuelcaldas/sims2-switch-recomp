#ifndef SIMS2_PROBE_FORMAT_H
#define SIMS2_PROBE_FORMAT_H

#include <stddef.h>
#include <stdint.h>

/*
 * Format "PROBE <name>=0x<base>+0x<size>" (lowercase hex) into buffer.
 * Returns the characters written, excluding the terminator. Returns 0 on invalid
 * input (NULL or empty name, NULL buffer) or when the line plus terminator does
 * not fit in capacity; the buffer is not written past capacity.
 */
size_t probe_format_region(char *buffer, size_t capacity, const char *name,
                           uint64_t base, uint64_t size);

#endif
