#include "page_pool.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

/*
 * Mapped pages live in an array sorted by virtual page (unique keys), so a
 * range is validated with one binary search: O(log n). Insert/remove shift
 * the tail with memmove: O(n + count). Free backing pages sit on a stack.
 */
typedef struct {
    uint64_t virtual_page;
    size_t backing_index;
} page_mapping;

struct page_pool {
    size_t page_count;
    size_t mapped_count;
    size_t free_count;
    page_mapping *mappings;
    size_t *free_backing;
};

static int is_power_of_two(size_t value)
{
    return value != 0 && (value & (value - 1)) == 0;
}

static int range_wraps(uint64_t virtual_page, size_t count)
{
    return (uint64_t)count - 1 > UINT64_MAX - virtual_page;
}

/* Index of the first mapping whose virtual page is >= virtual_page. */
static size_t lower_bound(const page_pool *pool, uint64_t virtual_page)
{
    size_t low = 0;
    size_t high = pool->mapped_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        if (pool->mappings[middle].virtual_page < virtual_page)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}

page_pool *page_pool_create(size_t page_size, size_t page_count)
{
    if (!is_power_of_two(page_size) || page_count == 0)
        return NULL;
    if (page_count > SIZE_MAX / sizeof(page_mapping))
        return NULL;
    page_pool *pool = calloc(1, sizeof(*pool));
    if (pool == NULL)
        return NULL;
    pool->mappings = malloc(page_count * sizeof(*pool->mappings));
    pool->free_backing = malloc(page_count * sizeof(*pool->free_backing));
    if (pool->mappings == NULL || pool->free_backing == NULL) {
        page_pool_destroy(pool);
        return NULL;
    }
    pool->page_count = page_count;
    pool->free_count = page_count;
    for (size_t index = 0; index < page_count; index++)
        pool->free_backing[index] = page_count - 1 - index;
    return pool;
}

void page_pool_destroy(page_pool *pool)
{
    if (pool == NULL)
        return;
    free(pool->mappings);
    free(pool->free_backing);
    free(pool);
}

size_t page_pool_free_count(const page_pool *pool)
{
    return pool->free_count;
}

int page_pool_is_mapped(const page_pool *pool, uint64_t virtual_page)
{
    if (pool == NULL)
        return 0;
    size_t position = lower_bound(pool, virtual_page);
    return position < pool->mapped_count && pool->mappings[position].virtual_page == virtual_page;
}

int page_pool_map(page_pool *pool, uint64_t virtual_page, size_t count)
{
    if (count == 0 || range_wraps(virtual_page, count))
        return -EINVAL;
    size_t position = lower_bound(pool, virtual_page);
    int overlaps = position < pool->mapped_count &&
                   pool->mappings[position].virtual_page - virtual_page < count;
    if (overlaps)
        return -EEXIST;
    if (count > pool->free_count)
        return -ENOMEM;
    size_t tail = pool->mapped_count - position;
    memmove(&pool->mappings[position + count], &pool->mappings[position],
            tail * sizeof(*pool->mappings));
    for (size_t offset = 0; offset < count; offset++) {
        pool->mappings[position + offset].virtual_page = virtual_page + offset;
        pool->mappings[position + offset].backing_index = pool->free_backing[--pool->free_count];
    }
    pool->mapped_count += count;
    return 0;
}

int page_pool_unmap(page_pool *pool, uint64_t virtual_page, size_t count)
{
    if (count == 0 || range_wraps(virtual_page, count))
        return -EINVAL;
    size_t position = lower_bound(pool, virtual_page);
    if (count > pool->mapped_count - position)
        return -ENOENT;
    /* Keys are unique and sorted, so matching ends proves the whole run is present. */
    uint64_t last_page = virtual_page + (count - 1);
    if (pool->mappings[position].virtual_page != virtual_page ||
        pool->mappings[position + count - 1].virtual_page != last_page)
        return -ENOENT;
    for (size_t offset = 0; offset < count; offset++)
        pool->free_backing[pool->free_count++] = pool->mappings[position + offset].backing_index;
    size_t tail = pool->mapped_count - position - count;
    memmove(&pool->mappings[position], &pool->mappings[position + count],
            tail * sizeof(*pool->mappings));
    pool->mapped_count -= count;
    return 0;
}
