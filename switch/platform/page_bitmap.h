#ifndef SWITCH_PLATFORM_PAGE_BITMAP_H
#define SWITCH_PLATFORM_PAGE_BITMAP_H

#include <stddef.h>

/* First-class collection: one bit per guest page (committed or not). Not thread-safe. */
typedef struct page_bitmap page_bitmap;

/* Returns NULL if pages is 0 or allocation fails. All bits start clear. */
page_bitmap *page_bitmap_create(size_t pages);

/* Safe on NULL. */
void page_bitmap_destroy(page_bitmap *bitmap);

/* Returns 1 if the page bit is set; 0 if clear or out of range. */
int page_bitmap_test(const page_bitmap *bitmap, size_t page);

/* Set or clear count bits from first; bits past the end are ignored. */
void page_bitmap_set(page_bitmap *bitmap, size_t first, size_t count);
void page_bitmap_clear(page_bitmap *bitmap, size_t first, size_t count);

/* Number of set bits in [first, first + count), ignoring bits past the end. */
size_t page_bitmap_count(const page_bitmap *bitmap, size_t first, size_t count);

#endif
