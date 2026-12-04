/* Switch compat: the only compat file that includes libnx. Implements the seams of compat_seams.h. */
#include <switch.h>
#include "compat_seams.h"

#define KEEP_PREFERRED_CORE (-2)

int compat_random_fill(void *buffer, size_t length)
{
    if (buffer == NULL)
        return -1;
    randomGet(buffer, length);
    return 0;
}

int compat_set_core_mask(uint64_t mask)
{
    if (mask == 0 || mask > UINT32_MAX)
        return -1;
    return R_SUCCEEDED(svcSetThreadCoreMask(CUR_THREAD_HANDLE, KEEP_PREFERRED_CORE, (uint32_t)mask)) ? 0 : -1;
}

void compat_sleep_ns(int64_t nanoseconds)
{
    if (nanoseconds <= 0)
        return;
    svcSleepThread(nanoseconds);
}

int compat_thread_stack(void **base, size_t *size)
{
    Thread *self = threadGetSelf();
    if (base == NULL || size == NULL || self == NULL || self->stack_mem == NULL)
        return -1;
    *base = self->stack_mem;
    *size = self->stack_sz;
    return 0;
}
