/* Switch runtime: a libnx fatalThrow (switch-mesa calls it when an nwindow buffer call fails) or a libnx
 * diagnostic abort ends the process without a word on the log channel. Linked with --wrap=fatalThrow, this
 * prints one "SIMS2_SWITCH_STOP fatal <detail>" line with the result and the caller's offset in the ELF,
 * then hands over to the real handler. Spike, not playable. */
#include <switch.h>
#include "switch_milestone.h"

void NX_NORETURN __real_fatalThrow(Result result);

/* The executable's text region starts at ELF address 0, so the region base turns a runtime address into an
 * address addr2line understands. */
static uintptr_t text_base(void)
{
    MemoryInfo info = {0};
    u32 page_info = 0;
    if (R_FAILED(svcQueryMemory(&info, &page_info, (u64)(uintptr_t)text_base)))
        return 0;
    return (uintptr_t)info.addr;
}

static void stop_fatal(Result result, const void *caller)
{
    char detail[96];
    uintptr_t offset = (uintptr_t)caller - text_base();
    if (switch_fatal_detail(detail, sizeof detail, (uint32_t)result, offset) != 0)
        switch_milestone_stop("fatal", detail);
}

void NX_NORETURN __wrap_fatalThrow(Result result)
{
    stop_fatal(result, __builtin_return_address(0));
    __real_fatalThrow(result);
}

/* Replaces libnx's weak default, which breaks without a message. */
void NX_NORETURN diagAbortWithResult(Result result)
{
    stop_fatal(result, __builtin_return_address(0));
    svcBreak(BreakReason_Panic, (uintptr_t)&result, sizeof(result));
    __builtin_unreachable();
}
