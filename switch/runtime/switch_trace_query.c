/* Switch-only half of the bring-up trace: Horizon memory state of a page (svcQueryMemory). */
#include <stdint.h>
#include <switch.h>
#include "switch_trace.h"

void switch_trace_query(const char *label, const void *address)
{
    MemoryInfo info = {0};
    u32 page_info = 0;
    Result result = svcQueryMemory(&info, &page_info, (u64)(uintptr_t)address);
    switch_trace("query", "%s addr=%p rc=%08X base=%llx size=%llx type=%x attr=%x perm=%x", label ? label : "?",
                 address, (unsigned)result, (unsigned long long)info.addr, (unsigned long long)info.size,
                 (unsigned)info.type, (unsigned)info.attr, (unsigned)info.perm);
}
