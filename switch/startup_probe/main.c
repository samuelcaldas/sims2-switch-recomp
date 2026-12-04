#include <stdio.h>
#include <string.h>
#include <switch.h>
#include "startup_libnx.h"

int main(void)
{
    struct launcher_config config;
    if (!launcher_startup(&config))
        return 1;
    launcher_apply_initial_settings(&config);
    char line[160];
    snprintf(line, sizeof line,
             "SIMS2_SWITCH_LAUNCHER_OK edition=%s handheld_fps=%d docked_fps=%d input_script=%u",
             config.edition, config.profiles[INPUT_MODE_HANDHELD].fps_limit,
             config.profiles[INPUT_MODE_DOCKED].fps_limit, config.input_script);
    svcOutputDebugString(line, strlen(line));
    return 0;
}
