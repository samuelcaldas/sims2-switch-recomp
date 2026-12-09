/* Host check for the backing pool sizing plan (E16): the largest pool that still leaves the host its reserve. */
#include "pool_plan.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define MIB (1024ull * 1024ull)
#define EXPECT(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); exit(1); } } while (0)

static uint64_t largest_fit;
static uint64_t asked[16];
static size_t ask_count;

static int fits_up_to_largest(uint64_t bytes, void *context)
{
    (void)context;
    if (ask_count < sizeof asked / sizeof asked[0])
        asked[ask_count++] = bytes;
    return bytes <= largest_fit;
}

static size_t plan(uint64_t chunk, uint64_t reserve, size_t max_chunks, size_t min_chunks, uint64_t heap_bytes)
{
    largest_fit = heap_bytes;
    ask_count = 0;
    return pool_plan_chunks(fits_up_to_largest, NULL, max_chunks, min_chunks, chunk, reserve);
}

static void check_everything_fits(void)
{
    EXPECT(plan(256 * MIB, 1024 * MIB, 8, 4, 64 * 1024 * MIB) == 8);
    EXPECT(ask_count == 1 && asked[0] == 8 * 256 * MIB + 1024 * MIB);
}

static void check_the_reserve_is_kept(void)
{
    /* the console: 3189 MiB of memory leave room for 8 chunks plus 1024 MiB only if the heap is that big */
    EXPECT(plan(256 * MIB, 1024 * MIB, 8, 4, 3189 * MIB) == 8);
    EXPECT(plan(256 * MIB, 1024 * MIB, 8, 4, 3071 * MIB) == 7);
    EXPECT(plan(256 * MIB, 1024 * MIB, 8, 4, 2560 * MIB) == 6);
    EXPECT(plan(256 * MIB, 1024 * MIB, 8, 4, 2559 * MIB) == 5);
}

static void check_it_asks_from_the_largest_down_and_stops_at_the_first_fit(void)
{
    EXPECT(plan(256 * MIB, 1024 * MIB, 8, 4, 2560 * MIB) == 6);
    EXPECT(ask_count == 3);
    EXPECT(asked[0] == 3072 * MIB && asked[1] == 2816 * MIB && asked[2] == 2560 * MIB);
}

static void check_it_never_goes_below_the_minimum(void)
{
    EXPECT(plan(256 * MIB, 1024 * MIB, 8, 4, 0) == 4);
    EXPECT(ask_count == 4 && asked[3] == 2304 * MIB); /* the minimum itself is never probed */
    EXPECT(plan(256 * MIB, 1024 * MIB, 8, 8, 0) == 8);
    EXPECT(plan(256 * MIB, 1024 * MIB, 4, 4, 100000 * MIB) == 4);
}

static void check_degenerate_arguments(void)
{
    EXPECT(plan(256 * MIB, 1024 * MIB, 0, 0, 100000 * MIB) == 0);
    EXPECT(plan(256 * MIB, 1024 * MIB, 3, 5, 100000 * MIB) == 3);
    EXPECT(pool_plan_chunks(NULL, NULL, 8, 4, 256 * MIB, 1024 * MIB) == 4);
    EXPECT(plan(0, 1024 * MIB, 8, 4, 100000 * MIB) == 8);
}

static void check_sizes_that_overflow_do_not_fit(void)
{
    uint64_t huge_chunk = 1ull << 62;
    EXPECT(plan(huge_chunk, 0, 8, 1, UINT64_MAX) == 3);
    for (size_t index = 0; index < ask_count; index++)
        EXPECT(asked[index] <= UINT64_MAX && asked[index] >= huge_chunk);
    EXPECT(plan(256 * MIB, UINT64_MAX - MIB, 8, 4, UINT64_MAX) == 4);
}

static void check_the_largest_fit_is_found_by_bisection(void)
{
    largest_fit = 2000 * MIB;
    ask_count = 0;
    EXPECT(pool_plan_largest(fits_up_to_largest, NULL, 4096 * MIB, 32 * MIB) == 1984 * MIB);
    EXPECT(ask_count <= 8); /* 128 steps of 32 MiB: seven halvings and one more */
    largest_fit = 10 * MIB;
    EXPECT(pool_plan_largest(fits_up_to_largest, NULL, 4096 * MIB, 32 * MIB) == 0);
    largest_fit = 1ull << 60;
    EXPECT(pool_plan_largest(fits_up_to_largest, NULL, 4096 * MIB, 32 * MIB) == 4096 * MIB);
    largest_fit = 4096 * MIB;
    EXPECT(pool_plan_largest(fits_up_to_largest, NULL, 4010 * MIB, 32 * MIB) == 4000 * MIB); /* whole steps only */
}

static void check_the_largest_fit_degenerate_arguments(void)
{
    largest_fit = 1ull << 60;
    EXPECT(pool_plan_largest(NULL, NULL, 4096 * MIB, 32 * MIB) == 0);
    EXPECT(pool_plan_largest(fits_up_to_largest, NULL, 4096 * MIB, 0) == 0);
    EXPECT(pool_plan_largest(fits_up_to_largest, NULL, 0, 32 * MIB) == 0);
    EXPECT(pool_plan_largest(fits_up_to_largest, NULL, 16 * MIB, 32 * MIB) == 0);
}

int main(void)
{
    check_the_largest_fit_is_found_by_bisection();
    check_the_largest_fit_degenerate_arguments();
    check_everything_fits();
    check_the_reserve_is_kept();
    check_it_asks_from_the_largest_down_and_stops_at_the_first_fit();
    check_it_never_goes_below_the_minimum();
    check_degenerate_arguments();
    check_sizes_that_overflow_do_not_fit();
    puts("pool_plan checks passed");
    return 0;
}
