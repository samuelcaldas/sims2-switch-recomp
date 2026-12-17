#ifndef SWITCH_LAUNCHER_GFX_INI_H
#define SWITCH_LAUNCHER_GFX_INI_H

#include <stdbool.h>
#include <stdint.h>
#include "gfx_presets.h"

struct gfx_ini_mode {
    struct gfx_values keys;
    bool has_preset;
    enum gfx_preset preset;
    uint32_t seen;
};

enum gfx_ini_result { GFX_INI_NOT_GRAPHICS, GFX_INI_OK, GFX_INI_DUPLICATE, GFX_INI_INVALID };
enum gfx_ini_result gfx_ini_assign(struct gfx_ini_mode *mode, const char *key, const char *value);
void gfx_ini_resolve(const struct gfx_ini_mode *mode, struct gfx_values *out);

#endif
