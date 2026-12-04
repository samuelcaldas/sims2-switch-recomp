#include "page_bitmap.h"

#include <stdint.h>
#include <stdlib.h>

struct page_bitmap {
    size_t pages;
    uint8_t *bits;
};

page_bitmap *page_bitmap_create(size_t pages)
{
    if (pages == 0)
        return NULL;
    page_bitmap *bitmap = calloc(1, sizeof *bitmap);
    if (bitmap == NULL)
        return NULL;
    bitmap->bits = calloc((pages + 7) / 8, 1);
    bitmap->pages = pages;
    if (bitmap->bits != NULL)
        return bitmap;
    free(bitmap);
    return NULL;
}

void page_bitmap_destroy(page_bitmap *bitmap)
{
    if (bitmap == NULL)
        return;
    free(bitmap->bits);
    free(bitmap);
}

int page_bitmap_test(const page_bitmap *bitmap, size_t page)
{
    if (bitmap == NULL || page >= bitmap->pages)
        return 0;
    return (bitmap->bits[page / 8] >> (page % 8)) & 1;
}

static size_t clamped_end(const page_bitmap *bitmap, size_t first, size_t count)
{
    if (first >= bitmap->pages)
        return first;
    return count > bitmap->pages - first ? bitmap->pages : first + count;
}

void page_bitmap_set(page_bitmap *bitmap, size_t first, size_t count)
{
    for (size_t page = first; page < clamped_end(bitmap, first, count); page++)
        bitmap->bits[page / 8] |= (uint8_t)(1u << (page % 8));
}

void page_bitmap_clear(page_bitmap *bitmap, size_t first, size_t count)
{
    for (size_t page = first; page < clamped_end(bitmap, first, count); page++)
        bitmap->bits[page / 8] &= (uint8_t)~(1u << (page % 8));
}

size_t page_bitmap_count(const page_bitmap *bitmap, size_t first, size_t count)
{
    size_t total = 0;
    for (size_t page = first; page < clamped_end(bitmap, first, count); page++)
        total += (size_t)page_bitmap_test(bitmap, page);
    return total;
}
