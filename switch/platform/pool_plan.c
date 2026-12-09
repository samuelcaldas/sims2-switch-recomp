/* Backing pool sizing: the largest pool that leaves the host its reserve (see pool_plan.h). */
#include "pool_plan.h"

/* 1 and the byte count in *out when chunks * chunk_bytes + reserve_bytes fits in uint64_t, else 0. */
static int bytes_for(size_t chunks, uint64_t chunk_bytes, uint64_t reserve_bytes, uint64_t *out)
{
    if (chunk_bytes != 0 && chunks > (UINT64_MAX - reserve_bytes) / chunk_bytes)
        return 0;
    *out = (uint64_t)chunks * chunk_bytes + reserve_bytes;
    return 1;
}

static int affordable(pool_plan_fits fits, void *context, size_t chunks, uint64_t chunk_bytes, uint64_t reserve_bytes)
{
    uint64_t bytes = 0;
    if (!bytes_for(chunks, chunk_bytes, reserve_bytes, &bytes))
        return 0;
    return fits(bytes, context);
}

size_t pool_plan_chunks(pool_plan_fits fits, void *context, size_t max_chunks, size_t min_chunks,
                        uint64_t chunk_bytes, uint64_t reserve_bytes)
{
    if (min_chunks > max_chunks)
        return max_chunks;
    if (fits == 0)
        return min_chunks;
    for (size_t chunks = max_chunks; chunks > min_chunks; chunks--)
        if (affordable(fits, context, chunks, chunk_bytes, reserve_bytes))
            return chunks;
    return min_chunks;
}

uint64_t pool_plan_largest(pool_plan_fits fits, void *context, uint64_t ceiling_bytes, uint64_t step_bytes)
{
    if (fits == 0 || step_bytes == 0)
        return 0;
    uint64_t low = 0;
    uint64_t high = ceiling_bytes / step_bytes;
    while (low < high) {
        uint64_t middle = low + (high - low + 1) / 2;
        if (fits(middle * step_bytes, context))
            low = middle;
        else
            high = middle - 1;
    }
    return low * step_bytes;
}
