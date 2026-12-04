#include <stdio.h>
#include <string.h>
#include <switch.h>

#include "../gen_probe/window_exerciser.h"
#include "../platform/svc_port_libnx.h"
#include "heartbeat.h"
#include "window_selftest.h"

#define BOOT_MARKER "SIMS2_SWITCH_BOOT_OK"

static void emit_debug_line(const char *line)
{
    printf("%s\n", line);
    fflush(stdout);
    svcOutputDebugString(line, strlen(line));
}

static void sleep_milliseconds(uint32_t milliseconds)
{
    svcSleepThread((int64_t)milliseconds * 1000000);
}

/* The heartbeat runs only after SIMS2_SWITCH_WINDOW_OK; a WINDOW_FAIL never reaches it. */
static void run_window_selftest_then_heartbeat(void)
{
    struct selftest_deps deps = {svc_port_libnx(), window_exerciser_fill_and_sum, emit_debug_line};
    if (window_selftest_run(&deps) != 0)
        return;
    struct heartbeat_deps heartbeat = {sleep_milliseconds, emit_debug_line};
    heartbeat_run(&heartbeat, UINT32_MAX);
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
    run_window_selftest_then_heartbeat();

    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
            break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
    return 0;
}
