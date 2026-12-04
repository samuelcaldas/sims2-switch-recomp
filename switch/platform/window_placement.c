#include "window_placement.h"

static int range_wraps(struct address_range range)
{
    return range.size > UINT64_MAX - range.base;
}

static int window_fits(struct address_range window, struct address_range region)
{
    if (range_wraps(region))
        return 0;
    if (window.base < region.base)
        return 0;
    return window.base + window.size <= region.base + region.size;
}

static enum window_placement_result validate_window(struct address_range window)
{
    if (window.size == 0)
        return WINDOW_PLACEMENT_ZERO_SIZE;
    if (range_wraps(window))
        return WINDOW_PLACEMENT_OVERFLOW;
    return WINDOW_PLACEMENT_OK;
}

enum window_placement_result window_placement_check(struct address_range window,
                                                    struct address_range region)
{
    enum window_placement_result validity = validate_window(window);
    if (validity != WINDOW_PLACEMENT_OK)
        return validity;
    if (!window_fits(window, region))
        return WINDOW_PLACEMENT_OUTSIDE_REGION;
    return WINDOW_PLACEMENT_OK;
}

enum window_placement_result window_placement_check_any(struct address_range window,
                                                        const struct address_range *regions,
                                                        size_t count)
{
    enum window_placement_result validity = validate_window(window);
    if (validity != WINDOW_PLACEMENT_OK)
        return validity;
    if (regions == NULL)
        return WINDOW_PLACEMENT_OUTSIDE_REGION;
    for (size_t index = 0; index < count; index++)
        if (window_fits(window, regions[index]))
            return WINDOW_PLACEMENT_OK;
    return WINDOW_PLACEMENT_OUTSIDE_REGION;
}

int window_ranges_overlap(struct address_range first, struct address_range second)
{
    if (first.size == 0 || second.size == 0)
        return 0;
    if (first.base >= second.base + second.size && !range_wraps(second))
        return 0;
    if (second.base >= first.base + first.size && !range_wraps(first))
        return 0;
    return 1;
}

enum window_placement_result window_placement_check_excluding(struct address_range window,
                                                              struct address_range region,
                                                              const struct address_range *excluded,
                                                              size_t count)
{
    enum window_placement_result inside = window_placement_check(window, region);
    if (inside != WINDOW_PLACEMENT_OK)
        return inside;
    if (count > 0 && excluded == NULL)
        return WINDOW_PLACEMENT_OVERLAPS_EXCLUDED;
    for (size_t index = 0; index < count; index++)
        if (window_ranges_overlap(window, excluded[index]))
            return WINDOW_PLACEMENT_OVERLAPS_EXCLUDED;
    return WINDOW_PLACEMENT_OK;
}
