#include <stdatomic.h>
#include <switch.h>
#include "startup_libnx.h"
#include "../host/gfx_live.h"
#include "../runtime/switch_hooks.h"

enum { GFX_SOURCE_NONE, GFX_SOURCE_BOOT, GFX_SOURCE_DOCK, GFX_SOURCE_FLIP };
static struct mode_profile profiles[INPUT_MODE_COUNT];
static AppletHookCookie hook;
static atomic_int pending = ATOMIC_VAR_INIT(INPUT_MODE_COUNT);
static atomic_int pending_graphics = ATOMIC_VAR_INIT(0);

static int graphics_token(enum input_mode mode, int source)
{
    return (source << 2) | ((int)mode + 1);
}

static const char *graphics_source(int source)
{
    return source == GFX_SOURCE_BOOT ? "boot" : source == GFX_SOURCE_FLIP ? "flip" : "dock";
}

static void fill_graphics_request(struct gfx_request *request, enum input_mode mode, int source)
{
    const char *const modes[] = {"handheld", "docked"};
    request->mode = modes[mode]; request->source = graphics_source(source); request->count = 0;
    for (int i = 0; i < GFX_OPTION_COUNT; ++i) {
        int value = profiles[mode].gfx.value[i];
        if (value >= 0) request->wanted[request->count++] =
            (struct gfx_wanted){gfx_option_manager_name((enum gfx_option)i), (uint32_t)value};
    }
}

static void mode_event(AppletHookType event, void *context)
{
    (void)context;
    if (event != AppletHookType_OnOperationMode)
        return;
    bool docked = appletGetOperationMode() == AppletOperationMode_Console;
    enum input_mode mode = docked ? INPUT_MODE_DOCKED : INPUT_MODE_HANDHELD;
    atomic_store(&pending, mode);
    atomic_store(&pending_graphics, graphics_token(mode, GFX_SOURCE_DOCK));
}

void launcher_start_modes(const struct launcher_config *config)
{
    for (enum input_mode mode = INPUT_MODE_HANDHELD; mode < INPUT_MODE_COUNT; ++mode)
        profiles[mode] = config->profiles[mode];
    enum input_mode boot_mode = appletGetOperationMode() == AppletOperationMode_Console ? INPUT_MODE_DOCKED : INPUT_MODE_HANDHELD;
    atomic_store(&pending_graphics, gfx_values_any(&profiles[boot_mode].gfx) ?
                 graphics_token(boot_mode, GFX_SOURCE_BOOT) : 0);
    appletHook(&hook, mode_event, NULL);
}

int switch_take_graphics_profile(struct gfx_request *request)
{
    int token = atomic_exchange(&pending_graphics, 0);
    enum input_mode mode = (enum input_mode)((token & 3) - 1);
    if (!token || !request || (unsigned)mode >= INPUT_MODE_COUNT) return 0;
    fill_graphics_request(request, mode, token >> 2);
    return 1;
}

void switch_request_graphics_flip(int mode)
{
    if ((unsigned)mode < INPUT_MODE_COUNT)
        atomic_store(&pending_graphics, graphics_token((enum input_mode)mode, GFX_SOURCE_FLIP));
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
