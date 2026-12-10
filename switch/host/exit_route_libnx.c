#include "exit_route_libnx.h"

#include <string.h>
#include <switch.h>

#include "startup_libnx.h"
#include "switch_milestone.h"

void exit_route_after_game(void)
{
    if (!switch_milestone_stopped()) return; /* the game never ran: the loader may take the process back */
    const char *line = "SIMS2_SWITCH_EXIT route=svcExitProcess";
    svcOutputDebugString(line, strlen(line));
    launcher_log_line(line);
    envSetExitFuncPtr((LoaderReturnFn)&svcExitProcess);
}
