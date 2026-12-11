#include "gfx_presets.h"
#include <ctype.h>
#include <string.h>

static const char *const names[] = {"high", "medium", "low", "minimal"};
static const signed char presets[][GFX_OPTION_COUNT] = {
    {3,3,3,3,3,1,1,-1,0,-1,1,1,1,2}, {3,3,2,2,2,1,1,-1,1,-1,1,1,1,2},
    {2,2,2,1,1,0,0,-1,1,-1,1,0,1,2}, {1,2,1,1,1,0,0,-1,-1,-1,0,0,0,1}
};

static bool equal_fold(const char *left, const char *right)
{
    while (*left && *right && tolower((unsigned char)*left) == tolower((unsigned char)*right)) { ++left; ++right; }
    return *left == *right;
}

bool gfx_preset_find(const char *word, enum gfx_preset *out)
{
    if (!word) return false;
    for (int i = 0; i < 4; ++i) if (equal_fold(word, names[i])) { if (out) *out = (enum gfx_preset)i; return true; }
    return false;
}

void gfx_preset_values(enum gfx_preset preset, struct gfx_values *out)
{
    for (int i = 0; i < GFX_OPTION_COUNT; ++i)
        out->value[i] = (unsigned)preset < 4 ? presets[preset][i] : -1;
}

void gfx_resolve(const struct gfx_values *keys, bool has_preset, enum gfx_preset preset,
                 struct gfx_values *out)
{
    struct gfx_values base;
    gfx_preset_values(preset, &base);
    for (int i = 0; i < GFX_OPTION_COUNT; ++i)
        out->value[i] = keys->value[i] >= 0 ? keys->value[i] : has_preset ? base.value[i] : -1;
}
