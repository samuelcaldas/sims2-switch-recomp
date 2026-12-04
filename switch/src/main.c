#include <stdio.h>
#include <string.h>
#include <switch.h>

#include "../gen_probe/window_exerciser.h"
#include "../platform/svc_port_libnx.h"
#include "window_selftest.h"

#define BOOT_MARKER "SIMS2_SWITCH_BOOT_OK"

static void emit_debug_line(const char *line)
{
    printf("%s\n", line);
    fflush(stdout);
    svcOutputDebugString(line, strlen(line));
}

static void run_window_selftest(void)
{
    struct selftest_deps deps = {svc_port_libnx(), window_exerciser_fill_and_sum, emit_debug_line};
    window_selftest_run(&deps);
}

int main(void)
{
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    printf("%s\n", BOOT_MARKER);
    fflush(stdout);
    /* Also emit via the kernel debug log so emulators can capture it headlessly. */
    svcOutputDebugString(BOOT_MARKER, strlen(BOOT_MARKER));
    run_window_selftest();

    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
            break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
    return 0;
}
