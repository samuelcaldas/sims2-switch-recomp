/* Switch runtime: a libnx fatalThrow (switch-mesa calls it when an nwindow buffer call fails) or a libnx
 * diagnostic abort ends the process without a word on the log channel. Linked with --wrap=fatalThrow, this
 * prints one "SIMS2_SWITCH_STOP fatal <detail>" line with the result and the caller's offset in the ELF,
 * then hands over to the real handler. Spike, not playable. */
#include <switch.h>
#include "switch_milestone.h"
#include "switch_text_base.h"

void NX_NORETURN __real_fatalThrow(Result result);

static void stop_fatal(Result result, const void *caller)
{
    char detail[96];
    uintptr_t offset = (uintptr_t)caller - switch_text_base();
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
