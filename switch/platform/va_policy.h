#ifndef SWITCH_PLATFORM_VA_POLICY_H
#define SWITCH_PLATFORM_VA_POLICY_H

#include <stdint.h>

/* Granule of the guest address space allocator (GUEST_GRANULARITY in android/host/host.h). */
#define VA_POLICY_GRANULE_BYTES 0x10000u

/* First granule at or above 0x80000000, where a 32-bit pointer has its sign bit set. */
#define VA_POLICY_TWO_GIB_GRANULE 0x8000u

/*
 * Placement of new guest address ranges on the Switch (E16, docs/sot/emulator-errors-todo.md).
 *
 * The guest window is backed by a few kernel code-memory objects (chunks); a chunk is mapped when its first page
 * is committed and costs one of the few live objects. The plain first fit of android/host/memory.c ignores that: it
 * opens a new chunk at the lowest free address while chunks that are already mapped (the ones holding the EXE, the
 * DLL and the thunks) still have free addresses, and the object budget runs out with most of the backing unused.
 * This policy prefers a run that lies entirely in mapped memory. Pure: the caller supplies the three queries.
 *
 * E17: the chunk that holds the EXE (0xA0000000) is mapped and nearly empty, so "mapped first" put heap blocks above
 * 0x80000000. The game's own D3DX constant table keeps a handle as the negated record pointer and tells a handle
 * from a name by the sign, so a record at 0xA179F988 gave a positive handle that was read as a string (a data abort
 * at 0x5E860678). A bottom-up pick therefore tries below 2 GiB first (mapped, then what the budget can map) and goes
 * above only when nothing fits there, so the EXE chunk stays a last resort and the capacity stays what it was, as the
 * 2 GiB user space the game was written for did. Top-down picks are unchanged.
 */
struct va_policy_view {
    int (*blocked)(uint32_t granule, void *context);                /* 1 when the granule is not free */
    int (*backed)(uint32_t base, uint32_t span, void *context);     /* 1 when [base, base + span) needs no new chunk */
    int (*affordable)(uint32_t base, uint32_t span, void *context); /* 1 when mapping its missing chunks stays within the budget */
    void *context;
};

/*
 * Returns the base of a run of ceil(size / granule) free granules inside [1, limit_granule). Bottom-up
 * (top_down == 0), in this order: the lowest run below 0x80000000 that lies in mapped chunks; the lowest one there that
 * the chunk budget can still map; the same two over the whole range; then the plain first fit (its commit may fail with
 * the capacity error, as in E16). Top-down: the highest run in mapped chunks, else the highest free run. 0 for size 0 or
 * a size that cannot fit.
 */
uint32_t va_policy_pick(const struct va_policy_view *view, uint32_t size, uint32_t limit_granule, int top_down);

#endif
