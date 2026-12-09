/* Best effort fault report. libnx calls __libnx_exception_handler on a fault when the application defines
 * it, so defining it is the installation. When the handler returns, libnx ends the process with svcBreak(0, 0, 0)
 * (nx/source/runtime/exception.s, __libnx_exception_returnentry), so the Atmosphere crash report shows only that
 * break: the pc, far and esr of the fault are in the dump this handler gets and nowhere else. It logs them on one
 * SIMS2_SWITCH_EXCEPTION line (outside the STOP latch) and then the usual STOP line. Delivery under Ryujinx is
 * UNVERIFIED. */
#include <stdio.h>
#include <switch.h>
#include "guest_base.h"
#include "switch_exception_detail.h"
#include "switch_milestone.h"
#include "switch_text_base.h"

/* libnx runs the handler on __nx_exception_stack, 0x400 bytes by default: less than the 1 KiB marker line buffer
 * the log call fills, which then wrote into the memory below the stack. */
#define EXCEPTION_STACK_BYTES 16384u
#define EXCEPTION_DETAIL_BYTES 224u

u8 __nx_exception_stack[EXCEPTION_STACK_BYTES] __attribute__((aligned(16)));
u64 __nx_exception_stack_size = sizeof(__nx_exception_stack);

void switch_install_exception_hook(void)
{
}

void __libnx_exception_handler(ThreadExceptionDump *context)
{
    char detail[EXCEPTION_DETAIL_BYTES];
    struct switch_exception_facts facts = {context->error_desc, context->esr, context->pc.x, context->far.x,
                                           context->lr.x, context->sp.x, context->fp.x,
                                           (uint64_t)g_void_guest_base, (uint64_t)switch_text_base()};
    if (switch_exception_detail(detail, sizeof detail, &facts) == 0)
        snprintf(detail, sizeof detail, "pc=%llx far=%llx", (unsigned long long)context->pc.x,
                 (unsigned long long)context->far.x);
    switch_milestone_exception(detail);
    switch_milestone_stop("exception", detail);
}
