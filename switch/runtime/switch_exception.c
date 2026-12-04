/* Best effort fault report. libnx calls __libnx_exception_handler on a fault when the application defines
 * it, so defining it is the installation. Delivery under Ryujinx is UNVERIFIED. */
#include <stdio.h>
#include <switch.h>
#include "switch_milestone.h"

void switch_install_exception_hook(void)
{
}

void __libnx_exception_handler(ThreadExceptionDump *context)
{
    char detail[64];
    snprintf(detail, sizeof detail, "pc=%llx far=%llx", (unsigned long long)context->pc.x,
             (unsigned long long)context->far.x);
    switch_milestone_stop("exception", detail);
}
