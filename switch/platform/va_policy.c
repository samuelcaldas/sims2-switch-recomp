/* Switch guest address placement: ranges inside already mapped chunks first (see va_policy.h). */
#include "va_policy.h"

#define GRANULE_SHIFT 16u

static uint32_t granules_for(uint32_t size)
{
    return (uint32_t)(((uint64_t)size + VA_POLICY_GRANULE_BYTES - 1) / VA_POLICY_GRANULE_BYTES);
}

static int accepts(const struct va_policy_view *view, uint32_t first_granule, uint32_t need, int backed_only)
{
    if (!backed_only)
        return 1;
    return view->backed(first_granule << GRANULE_SHIFT, need << GRANULE_SHIFT, view->context);
}

/* Lowest base first; every free run longer than need offers one candidate per extra granule. */
static uint32_t scan_up(const struct va_policy_view *view, uint32_t need, uint32_t limit, int backed_only)
{
    uint32_t run = 0;
    for (uint32_t granule = 1; granule < limit; ++granule) {
        run = view->blocked(granule, view->context) ? 0 : run + 1;
        if (run >= need && accepts(view, granule - need + 1, need, backed_only))
            return (granule - need + 1) << GRANULE_SHIFT;
    }
    return 0;
}

/* Highest base first, with the same candidate rule mirrored. */
static uint32_t scan_down(const struct va_policy_view *view, uint32_t need, uint32_t limit, int backed_only)
{
    uint32_t run = 0;
    for (uint32_t granule = limit; granule-- > 1;) {
        run = view->blocked(granule, view->context) ? 0 : run + 1;
        if (run >= need && accepts(view, granule, need, backed_only))
            return granule << GRANULE_SHIFT;
    }
    return 0;
}

static uint32_t scan(const struct va_policy_view *view, uint32_t need, uint32_t limit, int top_down, int backed_only)
{
    return top_down ? scan_down(view, need, limit, backed_only) : scan_up(view, need, limit, backed_only);
}

uint32_t va_policy_pick(const struct va_policy_view *view, uint32_t size, uint32_t limit_granule, int top_down)
{
    uint32_t need = granules_for(size);
    if (view == 0 || need == 0 || need >= limit_granule)
        return 0;
    uint32_t backed = scan(view, need, limit_granule, top_down, 1);
    if (backed != 0)
        return backed;
    return scan(view, need, limit_granule, top_down, 0);
}
