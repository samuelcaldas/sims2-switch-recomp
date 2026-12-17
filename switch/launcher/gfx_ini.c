#include "gfx_ini.h"
#include <ctype.h>
#include <string.h>

static bool equal_fold(const char *left, const char *right)
{
    while (*left && *right && tolower((unsigned char)*left) == tolower((unsigned char)*right)) { ++left; ++right; }
    return *left == *right;
}

static enum gfx_ini_result mark_seen(struct gfx_ini_mode *mode, unsigned id)
{
    uint32_t bit = UINT32_C(1) << id;
    enum gfx_ini_result result = mode->seen & bit ? GFX_INI_DUPLICATE : GFX_INI_OK;
    mode->seen |= bit;
    return result;
}

enum gfx_ini_result gfx_ini_assign(struct gfx_ini_mode *mode, const char *key, const char *value)
{
    if (equal_fold(key, "graphics")) {
        enum gfx_preset preset;
        if (!gfx_preset_find(value, &preset)) return GFX_INI_INVALID;
        mode->has_preset = true; mode->preset = preset;
        return mark_seen(mode, 0);
    }
    enum gfx_option option;
    if (!gfx_option_find(key, &option)) return GFX_INI_NOT_GRAPHICS;
    int parsed;
    if (!gfx_option_parse(option, value, &parsed)) return GFX_INI_INVALID;
    mode->keys.value[option] = (signed char)parsed;
    return mark_seen(mode, (unsigned)option + 1);
}

void gfx_ini_resolve(const struct gfx_ini_mode *mode, struct gfx_values *out)
{
    gfx_resolve(&mode->keys, mode->has_preset, mode->preset, out);
}
