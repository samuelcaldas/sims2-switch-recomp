/* Host checks for the portable Switch page-pool bookkeeping model. */
#include "page_pool.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define PAGE_SIZE_BYTES 4096u
#define POOL_PAGES 4u
#define PAGES_PER_WINDOW (1ull << 20)
#define BIG_PAGE_NEAR_4GIB_LIMIT (1ull << 32)
#define BIG_PAGE_2_POW_40 (1ull << 40)
#define MANY_PAGES 1000u
#define CYCLE_POOL_PAGES 16u
#define CYCLE_ITERATIONS 1000u

static void expect(int condition, const char *what)
{
    if (condition)
        return;
    fprintf(stderr, "FAIL: %s\n", what);
    exit(1);
}

static void check_create_validation(void)
{
    expect(page_pool_create(0, POOL_PAGES) == NULL, "page_size 0 rejected");
    expect(page_pool_create(3, POOL_PAGES) == NULL, "non power-of-two rejected");
    expect(page_pool_create(PAGE_SIZE_BYTES, 0) == NULL, "page_count 0 rejected");
    expect(page_pool_create(PAGE_SIZE_BYTES, SIZE_MAX) == NULL, "huge page_count rejected");
    page_pool_destroy(NULL);
}

static void check_exhaustion_is_all_or_nothing(void)
{
    page_pool *pool = page_pool_create(PAGE_SIZE_BYTES, POOL_PAGES);
    expect(pool != NULL, "create");
    expect(page_pool_free_count(pool) == POOL_PAGES, "initially all free");
    expect(page_pool_map(pool, 10, 3) == 0, "map 3");
    expect(page_pool_free_count(pool) == 1, "1 free after map 3");
    expect(page_pool_map(pool, 100, 2) == -ENOMEM, "map 2 more exhausts");
    expect(page_pool_free_count(pool) == 1, "free unchanged after ENOMEM");
    expect(page_pool_map(pool, 100, 1) == 0, "the page left was not consumed");
    expect(page_pool_free_count(pool) == 0, "empty");
    page_pool_destroy(pool);
}

static void check_conflicts_leave_state_unchanged(void)
{
    page_pool *pool = page_pool_create(PAGE_SIZE_BYTES, POOL_PAGES);
    expect(page_pool_map(pool, 5, 1) == 0, "map 5");
    expect(page_pool_map(pool, 5, 1) == -EEXIST, "same page twice");
    expect(page_pool_map(pool, 4, 3) == -EEXIST, "range overlapping mapped page");
    expect(page_pool_free_count(pool) == POOL_PAGES - 1, "no partial map on EEXIST");
    expect(page_pool_map(pool, 4, 1) == 0, "page 4 still unmapped");
    expect(page_pool_unmap(pool, 7, 1) == -ENOENT, "unmap unmapped");
    expect(page_pool_unmap(pool, 4, 3) == -ENOENT, "range with unmapped page 6");
    expect(page_pool_free_count(pool) == POOL_PAGES - 2, "no partial unmap on ENOENT");
    expect(page_pool_unmap(pool, 4, 2) == 0, "pages 4 and 5 still mapped");
    page_pool_destroy(pool);
}

static void check_unmap_then_remap(void)
{
    page_pool *pool = page_pool_create(PAGE_SIZE_BYTES, POOL_PAGES);
    expect(page_pool_map(pool, 0, POOL_PAGES) == 0, "fill pool");
    expect(page_pool_unmap(pool, 1, 2) == 0, "unmap middle");
    expect(page_pool_free_count(pool) == 2, "2 free");
    expect(page_pool_unmap(pool, 1, 1) == -ENOENT, "double unmap");
    expect(page_pool_map(pool, 1, 2) == 0, "remap succeeds");
    expect(page_pool_free_count(pool) == 0, "full again");
    page_pool_destroy(pool);
}

static void check_counts_zero_one_many(void)
{
    page_pool *pool = page_pool_create(PAGE_SIZE_BYTES, MANY_PAGES);
    expect(page_pool_map(pool, 1, 0) == -EINVAL, "map count 0");
    expect(page_pool_unmap(pool, 1, 0) == -EINVAL, "unmap count 0");
    expect(page_pool_map(pool, 1, 1) == 0, "map 1");
    expect(page_pool_map(pool, 2, MANY_PAGES - 1) == 0, "map many");
    expect(page_pool_free_count(pool) == 0, "all used");
    expect(page_pool_unmap(pool, 1, MANY_PAGES) == 0, "unmap many");
    expect(page_pool_free_count(pool) == MANY_PAGES, "all free");
    expect(page_pool_map(pool, 0, MANY_PAGES + 1) == -ENOMEM, "more than pool");
    expect(page_pool_unmap(pool, 2, SIZE_MAX) == -EINVAL, "unmap overflowing count");
    page_pool_destroy(pool);
}

static void check_large_and_overflowing_ranges(void)
{
    page_pool *pool = page_pool_create(PAGE_SIZE_BYTES, POOL_PAGES);
    expect(page_pool_map(pool, BIG_PAGE_NEAR_4GIB_LIMIT - 1, 2) == 0, "near 2^32");
    expect(page_pool_map(pool, BIG_PAGE_2_POW_40, 1) == 0, "2^40");
    expect(page_pool_map(pool, UINT64_MAX, 2) == -EINVAL, "wraps uint64");
        expect(page_pool_unmap(pool, UINT64_MAX, 2) == -EINVAL, "unmap wraps uint64");
    expect(page_pool_map(pool, UINT64_MAX - 1, SIZE_MAX) == -EINVAL, "huge count wraps");
    expect(page_pool_free_count(pool) == 1, "state intact after rejects");
    expect(page_pool_map(pool, UINT64_MAX, 1) == 0, "last page is mappable");
    expect(page_pool_map(pool, 0, 1) == -ENOMEM, "pool now full");
    expect(page_pool_unmap(pool, BIG_PAGE_NEAR_4GIB_LIMIT - 1, 2) == 0, "unmap near 2^32");
    expect(page_pool_unmap(pool, BIG_PAGE_2_POW_40, 1) == 0, "unmap 2^40");
    expect(page_pool_free_count(pool) == POOL_PAGES - 1, "accounted");
    expect(page_pool_unmap(pool, UINT64_MAX, 1) == 0, "unmap last page");
    page_pool_destroy(pool);
}

static void check_window_sized_sparse_use(void)
{
    page_pool *pool = page_pool_create(PAGE_SIZE_BYTES, POOL_PAGES);
    expect(page_pool_map(pool, PAGES_PER_WINDOW - 1, 1) == 0, "top of 4 GiB window");
    expect(page_pool_map(pool, 0, 1) == 0, "bottom of window");
    expect(page_pool_unmap(pool, 0, 1) == 0, "unmap bottom");
    page_pool_destroy(pool);
}

static void check_leak_cycle(void)
{
    page_pool *pool = page_pool_create(PAGE_SIZE_BYTES, CYCLE_POOL_PAGES);
    expect(pool != NULL, "create cycle pool");
    for (unsigned cycle = 0; cycle < CYCLE_ITERATIONS; cycle++) {
        expect(page_pool_map(pool, 0, CYCLE_POOL_PAGES) == 0, "cycle map");
        expect(page_pool_free_count(pool) == 0, "cycle pool full");
        expect(page_pool_unmap(pool, 0, CYCLE_POOL_PAGES) == 0, "cycle unmap");
        expect(page_pool_free_count(pool) == CYCLE_POOL_PAGES, "no leak after cycle");
    }
    expect(page_pool_map(pool, 0, 0) == -EINVAL, "map 0 pages is EINVAL");
    page_pool_destroy(pool);
}

static void check_is_mapped(void)
{
    page_pool *pool = page_pool_create(PAGE_SIZE_BYTES, POOL_PAGES);
    expect(page_pool_is_mapped(NULL, 5) == 0, "NULL pool is not mapped");
    expect(page_pool_is_mapped(pool, 5) == 0, "empty pool: not mapped");
    expect(page_pool_map(pool, 10, 3) == 0, "map 10..12");
    expect(page_pool_is_mapped(pool, 9) == 0, "below run");
    expect(page_pool_is_mapped(pool, 10) == 1, "run start");
    expect(page_pool_is_mapped(pool, 12) == 1, "run end");
    expect(page_pool_is_mapped(pool, 13) == 0, "above run");
    expect(page_pool_is_mapped(pool, UINT64_MAX) == 0, "top page unmapped");
    expect(page_pool_unmap(pool, 10, 3) == 0, "unmap run");
    expect(page_pool_is_mapped(pool, 11) == 0, "not mapped after unmap");
    page_pool_destroy(pool);
}

int main(void)
{
    check_is_mapped();
    check_create_validation();
    check_exhaustion_is_all_or_nothing();
    check_conflicts_leave_state_unchanged();
    check_unmap_then_remap();
    check_counts_zero_one_many();
    check_large_and_overflowing_ranges();
    check_window_sized_sparse_use();
    check_leak_cycle();
    puts("page_pool checks passed");
    return 0;
}
