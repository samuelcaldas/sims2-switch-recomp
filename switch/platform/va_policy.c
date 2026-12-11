/* Switch guest address placement: mapped ranges first, below 2 GiB before above (see va_policy.h). */
#include "va_policy.h"

#define GRANULE_SHIFT 16u

/* What a candidate run must satisfy: any free run, a run inside mapped chunks, or one the chunk budget can map. */
enum pick_mode { MODE_ANY, MODE_BACKED, MODE_AFFORDABLE };

static uint32_t granules_for(uint32_t size)
{
    return (uint32_t)(((uint64_t)size + VA_POLICY_GRANULE_BYTES - 1) / VA_POLICY_GRANULE_BYTES);
}

static int accepts(const struct va_policy_view *view, uint32_t first_granule, uint32_t need, enum pick_mode mode)
{
    uint32_t base = first_granule << GRANULE_SHIFT;
    uint32_t span = need << GRANULE_SHIFT;
    if (mode == MODE_BACKED)
        return view->backed(base, span, view->context);
    if (mode == MODE_AFFORDABLE)
        return view->affordable(base, span, view->context);
    return 1;
}

/* Lowest base first; every free run longer than need offers one candidate per extra granule. */
static uint32_t scan_up(const struct va_policy_view *view, uint32_t need, uint32_t limit, enum pick_mode mode)
{
    uint32_t run = 0;
    for (uint32_t granule = 1; granule < limit; ++granule) {
        run = view->blocked(granule, view->context) ? 0 : run + 1;
        if (run >= need && accepts(view, granule - need + 1, need, mode))
            return (granule - need + 1) << GRANULE_SHIFT;
    }
    return 0;
}

/* Highest base first, with the same candidate rule mirrored. */
static uint32_t scan_down(const struct va_policy_view *view, uint32_t need, uint32_t limit, enum pick_mode mode)
{
    uint32_t run = 0;
    for (uint32_t granule = limit; granule-- > 1;) {
        run = view->blocked(granule, view->context) ? 0 : run + 1;
        if (run >= need && accepts(view, granule, need, mode))
            return granule << GRANULE_SHIFT;
    }
    return 0;
}

/* Mapped runs, then runs the chunk budget can still map, both inside [1, limit). */
static uint32_t pick_mapped(const struct va_policy_view *view, uint32_t need, uint32_t limit)
{
    uint32_t base = scan_up(view, need, limit, MODE_BACKED);
    if (base != 0)
        return base;
    return scan_up(view, need, limit, MODE_AFFORDABLE);
}

/* The whole address range: mapped, affordable, then the plain first fit (its commit may fail, as in E16). */
static uint32_t pick_anywhere(const struct va_policy_view *view, uint32_t need, uint32_t limit)
{
    uint32_t base = pick_mapped(view, need, limit);
    if (base != 0)
        return base;
    return scan_up(view, need, limit, MODE_ANY);
}

static uint32_t pick_top_down(const struct va_policy_view *view, uint32_t need, uint32_t limit)
{
    uint32_t base = scan_down(view, need, limit, MODE_BACKED);
    if (base != 0)
        return base;
    return scan_down(view, need, limit, MODE_ANY);
}

uint32_t va_policy_pick(const struct va_policy_view *view, uint32_t size, uint32_t limit_granule, int top_down)
{
    uint32_t need = granules_for(size);
    if (view == 0 || need == 0 || need >= limit_granule)
        return 0;
    if (top_down)
        return pick_top_down(view, need, limit_granule);
    if (limit_granule <= VA_POLICY_TWO_GIB_GRANULE || need >= VA_POLICY_TWO_GIB_GRANULE)
        return pick_anywhere(view, need, limit_granule);
    uint32_t below = pick_mapped(view, need, VA_POLICY_TWO_GIB_GRANULE);
    if (below != 0)
        return below;
    return pick_anywhere(view, need, limit_granule);
}
