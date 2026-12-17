#include "gfx_options.h"
#include <ctype.h>
#include <stddef.h>

enum gfx_domain { GFX_LEVELS, GFX_OBJECT_LEVELS, GFX_BINARY, GFX_SKIRT, GFX_ANIMATION };
static const struct { const char *key, *name; enum gfx_domain domain; } options[] = {
    {"texture_detail","MaterialDetail",GFX_LEVELS}, {"object_detail","ObjectDetail",GFX_OBJECT_LEVELS},
    {"shadows","Shadows",GFX_LEVELS}, {"effects","EffectsQuality",GFX_LEVELS},
    {"lighting","LightingQuality",GFX_LEVELS}, {"reflections","Reflection",GFX_BINARY},
    {"snow","SnowOnGround",GFX_BINARY}, {"object_hiding","ObjectHiding",GFX_BINARY},
    {"ui_opaque","OpaqueUI",GFX_BINARY}, {"live_pip","LivePIP",GFX_BINARY},
    {"lot_imposters","EnableLotImpostersInLot",GFX_BINARY},
    {"lot_occupants","EnableNeighborhoodOccupantsInLot",GFX_BINARY},
    {"lot_skirt","LotSkirtSizeIncrease",GFX_SKIRT}, {"animation_sampling","AnimationSamplingLevel",GFX_ANIMATION}
};

static bool equal_fold(const char *left, const char *right)
{
    while (*left && *right && tolower((unsigned char)*left) == tolower((unsigned char)*right)) { ++left; ++right; }
    return *left == *right;
}

void gfx_values_clear(struct gfx_values *values)
{
    for (int i = 0; i < GFX_OPTION_COUNT; ++i) values->value[i] = -1;
}

bool gfx_values_any(const struct gfx_values *values)
{
    for (int i = 0; i < GFX_OPTION_COUNT; ++i) if (values->value[i] >= 0) return true;
    return false;
}

const char *gfx_option_key(enum gfx_option option)
{
    return (unsigned)option < GFX_OPTION_COUNT ? options[option].key : NULL;
}

const char *gfx_option_manager_name(enum gfx_option option)
{
    return (unsigned)option < GFX_OPTION_COUNT ? options[option].name : NULL;
}

bool gfx_option_find(const char *key, enum gfx_option *out)
{
    if (!key) return false;
    for (int i = 0; i < GFX_OPTION_COUNT; ++i)
        if (equal_fold(key, options[i].key)) { if (out) *out = (enum gfx_option)i; return true; }
    return false;
}

static bool word_value(enum gfx_domain domain, const char *word, int *value)
{
    if (domain == GFX_BINARY && equal_fold(word, "off")) { *value = 0; return true; }
    if (domain == GFX_BINARY && equal_fold(word, "on")) { *value = 1; return true; }
    if (domain == GFX_SKIRT && word[0] >= '0' && word[0] <= '3' && !word[1]) { *value = word[0] - '0'; return true; }
    if ((domain == GFX_LEVELS || domain == GFX_ANIMATION) && equal_fold(word, "low")) { *value = 1; return true; }
    if ((domain == GFX_LEVELS || domain == GFX_OBJECT_LEVELS || domain == GFX_ANIMATION) && equal_fold(word, "medium")) { *value = 2; return true; }
    if ((domain == GFX_LEVELS || domain == GFX_OBJECT_LEVELS) && equal_fold(word, "high")) { *value = 3; return true; }
    return false;
}

bool gfx_option_parse(enum gfx_option option, const char *word, int *value)
{
    return word && value && (unsigned)option < GFX_OPTION_COUNT && word_value(options[option].domain, word, value);
}
