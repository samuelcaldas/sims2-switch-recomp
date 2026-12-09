/* Boot-time heap facts and the pool plan probe (E16). libnx only; the sizing logic is switch/platform/pool_plan.c. */
#include "heap_probe.h"

#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <switch.h>

#include "../../platform/backing_config.h"
#include "../../platform/pool_plan.h"

#define PIECE_LIMIT 16u
#define PAGE_BYTES 4096u
#define BLOCK_STEP_BYTES (32ull << 20)
#define MIB (1ull << 20)

extern char *fake_heap_start;
extern char *fake_heap_end;

/* The heap can give `bytes` as chunk-sized aligned blocks (allocate, then free: nothing is touched). */
static int pieces_fit(uint64_t bytes, void *context)
{
    void *pieces[PIECE_LIMIT];
    size_t taken = 0;
    uint64_t wanted = (bytes + SWITCH_CHUNK_BYTES - 1) / SWITCH_CHUNK_BYTES;
    (void)context;
    if (wanted > PIECE_LIMIT)
        return 0;
    while (taken < wanted) {
        pieces[taken] = aligned_alloc(PAGE_BYTES, SWITCH_CHUNK_BYTES);
        if (pieces[taken] == NULL)
            break;
        taken++;
    }
    int fitted = taken == wanted;
    while (taken > 0)
        free(pieces[--taken]);
    return fitted;
}

/* The heap can give `bytes` as one block. */
static int block_fits(uint64_t bytes, void *context)
{
    (void)context;
    void *block = malloc((size_t)bytes);
    free(block);
    return block != NULL;
}

size_t heap_probe_pool_chunks(void)
{
    return pool_plan_chunks(pieces_fit, NULL, SWITCH_CODEMEM_MAX_OBJECTS, SWITCH_BACKING_MIN_CHUNKS,
                            SWITCH_CHUNK_BYTES, SWITCH_HOST_RESERVE_BYTES);
}

void heap_probe_describe(char *out, size_t capacity)
{
    uint64_t total = 0;
    uint64_t used = 0;
    svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    struct mallinfo info = mallinfo();
    uint64_t block = pool_plan_largest(block_fits, NULL, total, BLOCK_STEP_BYTES);
    uint64_t pieces = pool_plan_largest(pieces_fit, NULL, (uint64_t)PIECE_LIMIT * SWITCH_CHUNK_BYTES, SWITCH_CHUNK_BYTES);
    snprintf(out, capacity,
             "SIMS2_SWITCH_HEAP override=%d heap_mib=%llu total_mib=%llu used_mib=%llu arena_mib=%llu in_use_mib=%llu "
             "largest_block_mib=%llu largest_pieces_mib=%llu",
             envHasHeapOverride() ? 1 : 0, (unsigned long long)((uint64_t)(fake_heap_end - fake_heap_start) / MIB),
             (unsigned long long)(total / MIB), (unsigned long long)(used / MIB),
             (unsigned long long)((uint64_t)info.arena / MIB), (unsigned long long)((uint64_t)info.uordblks / MIB),
             (unsigned long long)(block / MIB), (unsigned long long)(pieces / MIB));
}
