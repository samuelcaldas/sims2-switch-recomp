/* trap_facts: extra lines for the guest-trap state dump on the console.
 *
 * Purpose: the dump of 2026-12-06 (neighborhood load, trap at FFFFFFFF) showed registers and a last-icall
 * ring, but not what the guest memory around the failing object held, nor the icall record of the failing
 * call itself. These lines add exactly that, so the next console run can tell a NULL out-parameter from a
 * bad object and say what guest address 0 holds on this platform.
 * Rules: pure and host-tested (no libnx, no guest macros): the caller supplies a word reader. Each function
 * writes one line of at most TRAP_FACTS_LINE_BYTES and returns its length, or 0 on a bad argument. A word
 * the reader cannot supply prints "unreadable"; offsets print as hex (+58, -8). An address that would wrap
 * past 2^32 is unreadable, never wrapped. A line that does not fit is cut and still NUL terminated.
 */
#ifndef SWITCH_HOST_TRAP_FACTS_H
#define SWITCH_HOST_TRAP_FACTS_H

#include <stddef.h>
#include <stdint.h>

#define TRAP_FACTS_LINE_BYTES 256

/* Reads one guest word; returns 1 and fills *value, or 0 when the address is not readable. */
typedef int (*trap_facts_reader)(void *user, uint32_t address, uint32_t *value);

size_t trap_facts_icall(char *line, size_t capacity, uint32_t from, uint32_t to);

size_t trap_facts_low_memory(char *line, size_t capacity, trap_facts_reader reader, void *user);

size_t trap_facts_words(char *line, size_t capacity, const char *label, uint32_t base, const int32_t *offsets,
                        size_t count, trap_facts_reader reader, void *user);

#endif
