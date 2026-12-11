/* Host check for the Switch guest address placement policy (E16, E17): backed ranges first, below 2 GiB before above. */
#include "va_policy.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIMIT 0xFFFEu
#define TWO_GIB 0x8000u              /* first granule at or above 0x80000000 */
#define EXE_CHUNK 0xA200u            /* a mapped range above 2 GiB, like the chunk that holds the EXE */
#define GRANULE VA_POLICY_GRANULE_BYTES
#define EXPECT(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); exit(1); } } while (0)

static uint8_t blocked_granule[LIMIT];
static uint8_t backed_granule[LIMIT];
static uint8_t affordable_granule[LIMIT];
static uint32_t backed_calls;
static uint32_t last_span;

static int fake_blocked(uint32_t granule, void *context)
{
    (void)context;
    return blocked_granule[granule];
}

static int fake_backed(uint32_t base, uint32_t span, void *context)
{
    (void)context;
    backed_calls++;
    last_span = span;
    for (uint32_t granule = base / GRANULE; granule < (base + span) / GRANULE; granule++)
        if (!backed_granule[granule])
            return 0;
    return 1;
}

static int fake_affordable(uint32_t base, uint32_t span, void *context)
{
    (void)context;
    for (uint32_t granule = base / GRANULE; granule < (base + span) / GRANULE; granule++)
        if (!backed_granule[granule] && !affordable_granule[granule])
            return 0;
    return 1;
}

static const struct va_policy_view VIEW = { fake_blocked, fake_backed, fake_affordable, NULL };

static void reset(void)
{
    memset(blocked_granule, 0, sizeof blocked_granule);
    memset(backed_granule, 0, sizeof backed_granule);
    memset(affordable_granule, 0, sizeof affordable_granule);
    backed_calls = 0;
    last_span = 0;
}

static void mark(uint8_t *map, uint32_t first, uint32_t end)
{
    for (uint32_t granule = first; granule < end; granule++)
        map[granule] = 1;
}

static uint32_t pick(uint32_t size, int top_down)
{
    return va_policy_pick(&VIEW, size, LIMIT, top_down);
}

static void check_without_backing_it_is_plain_first_fit(void)
{
    reset();
    mark(blocked_granule, 1, 4);
    EXPECT(pick(3 * GRANULE, 0) == 4 * GRANULE);
    EXPECT(pick(3 * GRANULE, 1) == (LIMIT - 3) * GRANULE);
    mark(blocked_granule, 4, 6);
    EXPECT(pick(GRANULE, 0) == 6 * GRANULE);
}

static void check_prefers_the_lowest_backed_run(void)
{
    reset();
    mark(backed_granule, 100, 120);
    EXPECT(pick(4 * GRANULE, 0) == 100 * GRANULE);
    EXPECT(last_span == 4 * GRANULE);
    mark(blocked_granule, 100, 103);
    EXPECT(pick(4 * GRANULE, 0) == 103 * GRANULE);
}

static void check_top_down_prefers_the_highest_backed_run(void)
{
    reset();
    mark(backed_granule, 100, 120);
    mark(backed_granule, 200, 210);
    EXPECT(pick(4 * GRANULE, 1) == 206 * GRANULE);
    EXPECT(pick(4 * GRANULE, 0) == 100 * GRANULE);
}

static void check_falls_back_when_no_backed_run_fits(void)
{
    reset();
    mark(backed_granule, 100, 104);
    EXPECT(pick(5 * GRANULE, 0) == 1 * GRANULE);
    mark(blocked_granule, 1, 50);
    EXPECT(pick(5 * GRANULE, 0) == 50 * GRANULE);
}

static void check_a_run_across_the_backed_edge_is_not_backed(void)
{
    reset();
    mark(backed_granule, 100, 104);
    mark(blocked_granule, 1, 102);
    EXPECT(pick(4 * GRANULE, 0) == 102 * GRANULE);
    mark(blocked_granule, 104, 110);
    EXPECT(pick(4 * GRANULE, 0) == 110 * GRANULE);
}

static void check_blocked_granules_inside_backed_memory_are_skipped(void)
{
    reset();
    mark(backed_granule, 100, 120);
    mark(blocked_granule, 100, 120);
    blocked_granule[110] = 0;
    EXPECT(pick(GRANULE, 0) == 110 * GRANULE);
    EXPECT(pick(2 * GRANULE, 0) == 1 * GRANULE);
}

static void check_sizes_round_up_to_whole_granules(void)
{
    reset();
    mark(backed_granule, 100, 120);
    EXPECT(pick(1, 0) == 100 * GRANULE && last_span == GRANULE);
    EXPECT(pick(GRANULE + 1, 0) == 100 * GRANULE && last_span == 2 * GRANULE);
}

static void check_degenerate_requests(void)
{
    reset();
    EXPECT(pick(0, 0) == 0);
    EXPECT(pick(0xFFFFFFFFu, 0) == 0);
    EXPECT(va_policy_pick(&VIEW, GRANULE, 1, 0) == 0);
    mark(blocked_granule, 1, LIMIT);
    EXPECT(pick(GRANULE, 0) == 0 && pick(GRANULE, 1) == 0);
}

static void check_untouched_address_zero_and_limit(void)
{
    reset();
    EXPECT(pick(GRANULE, 0) == 1 * GRANULE);
    EXPECT(pick(GRANULE, 1) == (LIMIT - 1) * GRANULE);
    EXPECT(pick((LIMIT - 1) * GRANULE, 0) == 1 * GRANULE);
    EXPECT(pick(LIMIT * GRANULE, 0) == 0);
}

static void check_below_two_gib_beats_backed_above_two_gib(void)
{
    reset();
    mark(affordable_granule, 1, TWO_GIB);
    mark(backed_granule, EXE_CHUNK, EXE_CHUNK + 32);
    EXPECT(pick(4 * GRANULE, 0) == 1 * GRANULE);
    mark(blocked_granule, 1, 300);
    EXPECT(pick(4 * GRANULE, 0) == 300 * GRANULE);
}

static void check_backed_below_two_gib_still_comes_first(void)
{
    reset();
    mark(affordable_granule, 1, TWO_GIB);
    mark(backed_granule, 100, 120);
    mark(backed_granule, EXE_CHUNK, EXE_CHUNK + 32);
    EXPECT(pick(4 * GRANULE, 0) == 100 * GRANULE);
    mark(blocked_granule, 100, 120);
    EXPECT(pick(4 * GRANULE, 0) == 1 * GRANULE);
}

static void check_a_full_budget_still_uses_the_backed_range_above_two_gib(void)
{
    reset();
    mark(backed_granule, EXE_CHUNK, EXE_CHUNK + 32);
    EXPECT(pick(4 * GRANULE, 0) == EXE_CHUNK * GRANULE);
    mark(blocked_granule, EXE_CHUNK, EXE_CHUNK + 32);
    EXPECT(pick(4 * GRANULE, 0) == 1 * GRANULE);
}

static void check_above_two_gib_is_the_last_resort(void)
{
    reset();
    mark(blocked_granule, 1, TWO_GIB);
    mark(backed_granule, EXE_CHUNK, EXE_CHUNK + 32);
    mark(affordable_granule, TWO_GIB, LIMIT);
    EXPECT(pick(4 * GRANULE, 0) == EXE_CHUNK * GRANULE);
    mark(blocked_granule, EXE_CHUNK, EXE_CHUNK + 32);
    EXPECT(pick(4 * GRANULE, 0) == TWO_GIB * GRANULE);
    memset(affordable_granule, 0, sizeof affordable_granule);
    EXPECT(pick(4 * GRANULE, 0) == TWO_GIB * GRANULE);
}

static void check_a_low_run_never_crosses_two_gib(void)
{
    reset();
    mark(blocked_granule, 1, TWO_GIB - 2);
    EXPECT(pick(2 * GRANULE, 0) == (TWO_GIB - 2) * GRANULE);
    EXPECT(pick(4 * GRANULE, 0) == (TWO_GIB - 2) * GRANULE);
    EXPECT(va_policy_pick(&VIEW, GRANULE, TWO_GIB, 0) == (TWO_GIB - 2) * GRANULE);
}

static void check_top_down_is_not_limited_to_the_low_half(void)
{
    reset();
    mark(backed_granule, 100, 120);
    mark(backed_granule, EXE_CHUNK, EXE_CHUNK + 16);
    EXPECT(pick(4 * GRANULE, 1) == (EXE_CHUNK + 12) * GRANULE);
    reset();
    EXPECT(pick(GRANULE, 1) == (LIMIT - 1) * GRANULE);
}

int main(void)
{
    check_without_backing_it_is_plain_first_fit();
    check_prefers_the_lowest_backed_run();
    check_top_down_prefers_the_highest_backed_run();
    check_falls_back_when_no_backed_run_fits();
    check_a_run_across_the_backed_edge_is_not_backed();
    check_blocked_granules_inside_backed_memory_are_skipped();
    check_sizes_round_up_to_whole_granules();
    check_degenerate_requests();
    check_untouched_address_zero_and_limit();
    check_below_two_gib_beats_backed_above_two_gib();
    check_backed_below_two_gib_still_comes_first();
    check_a_full_budget_still_uses_the_backed_range_above_two_gib();
    check_above_two_gib_is_the_last_resort();
    check_a_low_run_never_crosses_two_gib();
    check_top_down_is_not_limited_to_the_low_half();
    puts("va_policy checks passed");
    return 0;
}
