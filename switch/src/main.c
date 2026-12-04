#include <stdio.h>
#include <string.h>
#include <switch.h>

#define BOOT_MARKER "SIMS2_SWITCH_BOOT_OK"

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

    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
            break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
    return 0;
}
