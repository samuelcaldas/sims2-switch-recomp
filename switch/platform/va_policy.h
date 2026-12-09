#ifndef SWITCH_PLATFORM_VA_POLICY_H
#define SWITCH_PLATFORM_VA_POLICY_H

#include <stdint.h>

/* Granule of the guest address space allocator (GUEST_GRANULARITY in android/host/host.h). */
#define VA_POLICY_GRANULE_BYTES 0x10000u

/*
 * Placement of new guest address ranges on the Switch (E16, docs/sot/emulator-errors-todo.md).
 *
 * The guest window is backed by a few kernel code-memory objects (chunks); a chunk is mapped when its first page
 * is committed and costs one of the few live objects. The plain first fit of android/host/memory.c ignores that: it
 * opens a new chunk at the lowest free address while chunks that are already mapped (the ones holding the EXE, the
 * DLL and the thunks) still have free addresses, and the object budget runs out with most of the backing unused.
 * This policy prefers a run that lies entirely in mapped memory. Pure: the caller supplies both queries.
 */
struct va_policy_view {
    int (*blocked)(uint32_t granule, void *context);             /* 1 when the granule is not free */
    int (*backed)(uint32_t base, uint32_t span, void *context);  /* 1 when [base, base + span) needs no new chunk */
    void *context;
};

/*
 * Returns the base of a run of ceil(size / granule) free granules inside [1, limit_granule): the lowest run
 * (top_down == 0) or the highest one that lies entirely in backed memory; else the plain first fit (the lowest
 * or highest free run); else 0 (also for size 0 or a size that cannot fit).
 */
uint32_t va_policy_pick(const struct va_policy_view *view, uint32_t size, uint32_t limit_granule, int top_down);

#endif
