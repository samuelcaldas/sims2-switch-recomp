#ifndef SWITCH_PLATFORM_POOL_PLAN_H
#define SWITCH_PLATFORM_POOL_PLAN_H

#include <stddef.h>
#include <stdint.h>

/* Asks whether the host can still allocate `bytes` (the Switch build probes with chunk-sized aligned_alloc blocks, the
 * way the pool itself is allocated, and frees them again). It must be monotone: if n bytes fit, fewer bytes fit. */
typedef int (*pool_plan_fits)(uint64_t bytes, void *context);

/*
 * Sizes the guest backing pool at boot (E16, backing_config.h): the largest chunk count n in
 * [min_chunks, max_chunks] for which the host still fits n * chunk_bytes + reserve_bytes, so the pool never takes
 * what the rest of the process needs. Chunk counts are tried from max_chunks down; the first fit wins.
 * Returns min_chunks when nothing fits (the pool must exist; this is not a promise that the reserve is left),
 * max_chunks when min_chunks > max_chunks, and min_chunks for a NULL probe. A byte count that overflows
 * uint64_t never fits.
 */
size_t pool_plan_chunks(pool_plan_fits fits, void *context, size_t max_chunks, size_t min_chunks,
                        uint64_t chunk_bytes, uint64_t reserve_bytes);

/*
 * The largest byte count, in whole multiples of step_bytes and at most ceiling_bytes, for which fits() answers yes
 * (a diagnostic for the boot log: how much the heap can really give). Bisection, so about log2(ceiling / step) probes.
 * Returns 0 for a NULL probe, a zero step, or when not even one step fits.
 */
uint64_t pool_plan_largest(pool_plan_fits fits, void *context, uint64_t ceiling_bytes, uint64_t step_bytes);

#endif
