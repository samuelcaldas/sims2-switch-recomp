/* Pure validation of a guest window against allowed address regions. No svc calls. */
#ifndef WINDOW_PLACEMENT_H
#define WINDOW_PLACEMENT_H

#include <stddef.h>
#include <stdint.h>

struct address_range {
    uint64_t base;
    uint64_t size;
};

enum window_placement_result {
    WINDOW_PLACEMENT_OK,
    WINDOW_PLACEMENT_ZERO_SIZE,
    WINDOW_PLACEMENT_OVERFLOW,
    WINDOW_PLACEMENT_OUTSIDE_REGION,
    WINDOW_PLACEMENT_OVERLAPS_EXCLUDED
};

/* Checks that window lies fully inside region. Zero size and overflow are reported first. */
enum window_placement_result window_placement_check(struct address_range window,
                                                    struct address_range region);

/* OK if window fits inside at least one region. count 0 or NULL regions -> OUTSIDE_REGION.
   ZERO_SIZE / OVERFLOW of the window are reported before scanning. */
enum window_placement_result window_placement_check_any(struct address_range window,
                                                        const struct address_range *regions,
                                                        size_t count);

/*
 * Like window_placement_check, then rejects a window that overlaps any excluded range
 * (alias, heap and stack regions on Horizon). count > 0 with NULL excluded is a caller
 * error and is reported as OVERLAPS_EXCLUDED (fail closed).
 */
enum window_placement_result window_placement_check_excluding(struct address_range window,
                                                              struct address_range region,
                                                              const struct address_range *excluded,
                                                              size_t count);

/* 1 if the ranges share at least one byte; 0 if disjoint, touching or zero sized. */
int window_ranges_overlap(struct address_range first, struct address_range second);

#endif
