#ifndef SWITCH_PLATFORM_PAGE_POOL_H
#define SWITCH_PLATFORM_PAGE_POOL_H

#include <stddef.h>
#include <stdint.h>

/*
 * Portable bookkeeping for a fixed pool of backing pages that are mapped at
 * arbitrary virtual page numbers (the M2 libnx backend drives code memory:
 * svcCreateCodeMemory and svcControlCodeMemory with it). Memory use is
 * proportional to page_count, never to the size of the virtual window. Not thread-safe: the caller serializes all calls.
 */
typedef struct page_pool page_pool;

/* Returns NULL if page_size is 0 or not a power of two, page_count is 0, or allocation fails. */
page_pool *page_pool_create(size_t page_size, size_t page_count);

/*
 * Maps count consecutive virtual pages starting at virtual_page, all or nothing.
 * Returns 0, -EINVAL (count 0 or range wraps uint64), -EEXIST (a page is
 * already mapped; checked first), or -ENOMEM (not enough free backing pages).
 */
int page_pool_map(page_pool *pool, uint64_t virtual_page, size_t count);

/*
 * Unmaps count consecutive virtual pages, all or nothing.
 * Returns 0, -EINVAL (count 0 or range wraps uint64), or -ENOENT (a page is not mapped).
 */
int page_pool_unmap(page_pool *pool, uint64_t virtual_page, size_t count);

/* Returns 1 if virtual_page is mapped, else 0 (also 0 for a NULL pool). */
int page_pool_is_mapped(const page_pool *pool, uint64_t virtual_page);

size_t page_pool_free_count(const page_pool *pool);

/* Safe on NULL. */
void page_pool_destroy(page_pool *pool);

#endif
