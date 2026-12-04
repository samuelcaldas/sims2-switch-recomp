#include <stdatomic.h>
#include <switch.h>
#include "startup_libnx.h"
#include "../runtime/switch_hooks.h"

static struct mode_profile profiles[INPUT_MODE_COUNT];
static AppletHookCookie hook;
static atomic_int pending = ATOMIC_VAR_INIT(INPUT_MODE_COUNT);

static void mode_event(AppletHookType event, void *context)
{
    (void)context;
    if (event != AppletHookType_OnOperationMode)
        return;
    bool docked = appletGetOperationMode() == AppletOperationMode_Console;
    atomic_store(&pending, docked ? INPUT_MODE_DOCKED : INPUT_MODE_HANDHELD);
}

void launcher_start_modes(const struct launcher_config *config)
{
    for (enum input_mode mode = INPUT_MODE_HANDHELD; mode < INPUT_MODE_COUNT; ++mode)
        profiles[mode] = config->profiles[mode];
    appletHook(&hook, mode_event, NULL);
}

int switch_take_display_profile(int *scale, int *cap, int *render)
{
    int mode = atomic_exchange(&pending, INPUT_MODE_COUNT);
    if (mode == INPUT_MODE_COUNT)
        return 0;
    *scale = profiles[mode].ui_scale;
    *cap = profiles[mode].fps_limit;
    *render = profiles[mode].render_scale;
    return 1;
}
