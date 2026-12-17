#ifndef SWITCH_LAUNCHER_MODE_PROFILE_H
#define SWITCH_LAUNCHER_MODE_PROFILE_H

#include "input_frame.h"
#include "gfx_options.h"

struct mode_profile {
    int render_width, render_height, render_scale, ui_scale, fps_limit;
    int upscaler, aa, msaa, cpu_clock, gpu_clock;
    int pointer_acceleration; /* percentage, 100 = 1.0 */
    bool touch;
    bool ui_fsr, adaptive_ui, minimal_graphics; /* Android launcher options (PORT_OPTION_*) */
    struct gfx_values gfx;
};

struct mode_profile mode_profile_default(enum input_mode mode);

#endif
