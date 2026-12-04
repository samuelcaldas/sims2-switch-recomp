/* Host check for the pure window placement validator. */
#include <stdio.h>
#include <stdlib.h>
#include "window_placement.h"

#define EXPECT(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); exit(1); } } while (0)

#define GIB 0x40000000ull

static void check_single_region(void)
{
    struct address_range region = { 0x1000, 0x1000 };
    EXPECT(window_placement_check((struct address_range){ 0x1100, 0x100 }, region) == WINDOW_PLACEMENT_OK);
    EXPECT(window_placement_check((struct address_range){ 0x1F00, 0x100 }, region) == WINDOW_PLACEMENT_OK);
    EXPECT(window_placement_check((struct address_range){ 0x1F01, 0x100 }, region) == WINDOW_PLACEMENT_OUTSIDE_REGION);
    EXPECT(window_placement_check((struct address_range){ 0xFFF, 0x10 }, region) == WINDOW_PLACEMENT_OUTSIDE_REGION);
    EXPECT(window_placement_check((struct address_range){ 0x1100, 0 }, region) == WINDOW_PLACEMENT_ZERO_SIZE);
    EXPECT(window_placement_check((struct address_range){ UINT64_MAX - 3, 8 }, region) == WINDOW_PLACEMENT_OVERFLOW);
}

static void check_four_gib_span(void)
{
    struct address_range region = { 0x2000000000ull, 4 * GIB };
    struct address_range window = { 0x2000000000ull, 0x100000000ull };
    EXPECT(window_placement_check(window, region) == WINDOW_PLACEMENT_OK);
}

static void check_any(void)
{
    struct address_range window = { 0x5000, 0x100 };
    struct address_range miss = { 0x1000, 0x1000 };
    struct address_range hit = { 0x5000, 0x1000 };
    struct address_range none[3] = { miss, miss, miss };
    struct address_range last[3] = { miss, miss, hit };
    EXPECT(window_placement_check_any(window, NULL, 0) == WINDOW_PLACEMENT_OUTSIDE_REGION);
    EXPECT(window_placement_check_any(window, NULL, 2) == WINDOW_PLACEMENT_OUTSIDE_REGION);
    EXPECT(window_placement_check_any(window, &hit, 1) == WINDOW_PLACEMENT_OK);
    EXPECT(window_placement_check_any(window, &miss, 1) == WINDOW_PLACEMENT_OUTSIDE_REGION);
    EXPECT(window_placement_check_any(window, last, 3) == WINDOW_PLACEMENT_OK);
    EXPECT(window_placement_check_any(window, none, 3) == WINDOW_PLACEMENT_OUTSIDE_REGION);
    EXPECT(window_placement_check_any((struct address_range){ 0x5000, 0 }, last, 3) == WINDOW_PLACEMENT_ZERO_SIZE);
    EXPECT(window_placement_check_any((struct address_range){ UINT64_MAX, 2 }, last, 3) == WINDOW_PLACEMENT_OVERFLOW);
}

static void check_overlap(void)
{
    struct address_range base = { 100, 50 };
    EXPECT(window_ranges_overlap(base, (struct address_range){ 150, 10 }) == 0);
    EXPECT(window_ranges_overlap(base, (struct address_range){ 90, 10 }) == 0);
    EXPECT(window_ranges_overlap(base, (struct address_range){ 149, 10 }) == 1);
    EXPECT(window_ranges_overlap(base, (struct address_range){ 99, 2 }) == 1);
    EXPECT(window_ranges_overlap(base, (struct address_range){ 120, 0 }) == 0);
    EXPECT(window_ranges_overlap((struct address_range){ 120, 0 }, base) == 0);
}

static void check_excluding(void)
{
    struct address_range region = { 0x8000000ull, 0xff8000000ull };
    struct address_range window = { 0x380000000ull, 0x100000000ull };
    struct address_range stack = { 0x8000000ull, 0x78000000ull };
    struct address_range alias = { 0x80000000ull, 0x180000000ull };
    struct address_range heap = { 0x200000000ull, 0x180000000ull };
    struct address_range excluded[3] = { stack, alias, heap };
    EXPECT(window_placement_check_excluding(window, region, excluded, 3) == WINDOW_PLACEMENT_OK);
    EXPECT(window_placement_check_excluding(window, region, NULL, 0) == WINDOW_PLACEMENT_OK);
    EXPECT(window_placement_check_excluding((struct address_range){ 0x100000000ull, 0x100000000ull }, region, excluded, 3)
           == WINDOW_PLACEMENT_OVERLAPS_EXCLUDED);
    EXPECT(window_placement_check_excluding((struct address_range){ 0x37fffffffull, 0x100000000ull }, region, excluded, 3)
           == WINDOW_PLACEMENT_OVERLAPS_EXCLUDED);
    EXPECT(window_placement_check_excluding((struct address_range){ 0x380000000ull, 0x100000000ull }, region, excluded, 3)
           == WINDOW_PLACEMENT_OK);
    EXPECT(window_placement_check_excluding((struct address_range){ 0x1000000000ull, 0x1000 }, region, excluded, 3)
           == WINDOW_PLACEMENT_OUTSIDE_REGION);
    EXPECT(window_placement_check_excluding((struct address_range){ 0x380000000ull, 0 }, region, excluded, 3)
           == WINDOW_PLACEMENT_ZERO_SIZE);
    EXPECT(window_placement_check_excluding(window, region, NULL, 2) == WINDOW_PLACEMENT_OVERLAPS_EXCLUDED);
}

int main(void)
{
    check_excluding();
    check_single_region();
    check_four_gib_span();
    check_any();
    check_overlap();
    puts("window_placement checks passed");
    return 0;
}
