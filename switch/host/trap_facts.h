/* trap_facts: extra lines for the guest-trap state dump on the Switch build.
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
#define TRAP_FACTS_RIID_STACK_SLOT_NONE UINT32_MAX

/* Reads one guest word; returns 1 and fills *value, or 0 when the address is not readable. */
typedef int (*trap_facts_reader)(void *user, uint32_t address, uint32_t *value);
/* Reads one stack word at a byte offset; returns 1 and fills *value, or 0 when unreadable. */
typedef int (*trap_facts_stack_reader)(void *user, uint32_t offset, uint32_t *value);

/* Find a RIID among the plausible GetResource QueryInterface stack slots (0, 4, and 8). */
uint32_t trap_facts_find_riid_stack_slot(trap_facts_stack_reader reader, void *user, uint32_t riid);

enum trap_facts_resource_phase {
    TRAP_FACTS_RESOURCE_ENTRY,
    TRAP_FACTS_RESOURCE_RETURN,
    TRAP_FACTS_RESOURCE_IN_FLIGHT,
};

/* Values captured around the E12 cGZPersistResourceManager::GetResource call. `tmp` is the object
 * passed to QueryInterface; the host supplies its vtable and AL after the call returns. */
struct trap_facts_resource_call {
    uint32_t key_address, riid, tmp, vtable, qi_target, al, output;
    enum trap_facts_resource_phase phase;
    int tmp_seen, vtable_readable, qi_seen, al_valid, output_readable;
};

size_t trap_facts_icall(char *line, size_t capacity, uint32_t from, uint32_t to);

size_t trap_facts_low_memory(char *line, size_t capacity, trap_facts_reader reader, void *user);

size_t trap_facts_words(char *line, size_t capacity, const char *label, uint32_t base, const int32_t *offsets,
                        size_t count, trap_facts_reader reader, void *user);

/* Follow a frame-relative object pointer through its vtable and print one method slot, without address wrap. */
size_t trap_facts_vtable_slot(char *line, size_t capacity, const char *label, uint32_t base,
                              int32_t object_offset, int32_t slot_offset, trap_facts_reader reader,
                              void *user);

/* Print the four dwords at key_address and the resource/QI result in one bounded line. */
size_t trap_facts_get_resource(char *line, size_t capacity, const struct trap_facts_resource_call *call,
                               trap_facts_reader reader, void *user);

#endif
