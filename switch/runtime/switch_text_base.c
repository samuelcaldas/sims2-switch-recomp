#include <switch.h>
#include "switch_text_base.h"

uintptr_t switch_text_base(void)
{
    MemoryInfo info = {0};
    u32 page_info = 0;
    if (R_FAILED(svcQueryMemory(&info, &page_info, (u64)(uintptr_t)switch_text_base)))
        return 0;
    return (uintptr_t)info.addr;
}
