#ifndef SWITCH_LAUNCHER_GFX_OPTIONS_H
#define SWITCH_LAUNCHER_GFX_OPTIONS_H

#include <stdbool.h>

enum gfx_option {
    GFX_TEXTURE_DETAIL, GFX_OBJECT_DETAIL, GFX_SHADOWS, GFX_EFFECTS, GFX_LIGHTING,
    GFX_REFLECTIONS, GFX_SNOW, GFX_OBJECT_HIDING, GFX_UI_OPAQUE, GFX_LIVE_PIP,
    GFX_LOT_IMPOSTERS, GFX_LOT_OCCUPANTS, GFX_LOT_SKIRT, GFX_ANIMATION_SAMPLING,
    GFX_OPTION_COUNT
};

struct gfx_values { signed char value[GFX_OPTION_COUNT]; };

void gfx_values_clear(struct gfx_values *values);
bool gfx_values_any(const struct gfx_values *values);
const char *gfx_option_key(enum gfx_option option);
const char *gfx_option_manager_name(enum gfx_option option);
bool gfx_option_find(const char *key, enum gfx_option *out);
bool gfx_option_parse(enum gfx_option option, const char *word, int *value);

#endif
