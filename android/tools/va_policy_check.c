/* Host check for the Switch guest address placement policy (E16): backed ranges first, then plain first fit. */
#include "va_policy.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIMIT 0xFFFEu
#define GRANULE VA_POLICY_GRANULE_BYTES
#define EXPECT(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); exit(1); } } while (0)

static uint8_t blocked_granule[LIMIT];
static uint8_t backed_granule[LIMIT];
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

static const struct va_policy_view VIEW = { fake_blocked, fake_backed, NULL };

static void reset(void)
{
    memset(blocked_granule, 0, sizeof blocked_granule);
    memset(backed_granule, 0, sizeof backed_granule);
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
    puts("va_policy checks passed");
    return 0;
}
