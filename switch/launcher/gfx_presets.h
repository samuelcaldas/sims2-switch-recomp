#ifndef SWITCH_LAUNCHER_GFX_PRESETS_H
#define SWITCH_LAUNCHER_GFX_PRESETS_H

#include "gfx_options.h"

enum gfx_preset { GFX_PRESET_HIGH, GFX_PRESET_MEDIUM, GFX_PRESET_LOW, GFX_PRESET_MINIMAL };

bool gfx_preset_find(const char *word, enum gfx_preset *out);
void gfx_preset_values(enum gfx_preset preset, struct gfx_values *out);
void gfx_resolve(const struct gfx_values *keys, bool has_preset, enum gfx_preset preset,
                 struct gfx_values *out);

#endif
