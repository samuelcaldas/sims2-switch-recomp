#include "mode_profile.h"

struct mode_profile mode_profile_default(enum input_mode mode)
{
    bool docked = mode == INPUT_MODE_DOCKED;
    struct mode_profile profile = {
        .render_width = docked ? 1920 : 1280, .render_height = docked ? 1080 : 720,
        .render_scale = 100, .ui_scale = 100, .fps_limit = docked ? 60 : 30,
        .pointer_acceleration = 100, .touch = !docked
    };
    gfx_values_clear(&profile.gfx);
    return profile;
}
