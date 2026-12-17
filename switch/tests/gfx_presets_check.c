#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../launcher/gfx_options.h"
#include "../launcher/gfx_presets.h"

static const signed char expected[4][GFX_OPTION_COUNT] = {
    {3,3,3,3,3,1,1,-1,0,-1,1,1,1,2}, {3,3,2,2,2,1,1,-1,1,-1,1,1,1,2},
    {2,2,2,1,1,0,0,-1,1,-1,1,0,1,2}, {1,2,1,1,1,0,0,-1,-1,-1,0,0,0,1}
};
static const struct { enum gfx_option option; const char *word; int value; } valid_words[] = {
    {GFX_TEXTURE_DETAIL,"low",1},{GFX_TEXTURE_DETAIL,"medium",2},{GFX_TEXTURE_DETAIL,"high",3},
    {GFX_OBJECT_DETAIL,"medium",2},{GFX_OBJECT_DETAIL,"high",3},
    {GFX_SHADOWS,"low",1},{GFX_SHADOWS,"medium",2},{GFX_SHADOWS,"high",3},
    {GFX_EFFECTS,"low",1},{GFX_EFFECTS,"medium",2},{GFX_EFFECTS,"high",3},
    {GFX_LIGHTING,"low",1},{GFX_LIGHTING,"medium",2},{GFX_LIGHTING,"high",3},
    {GFX_REFLECTIONS,"off",0},{GFX_REFLECTIONS,"on",1},{GFX_SNOW,"off",0},{GFX_SNOW,"on",1},
    {GFX_OBJECT_HIDING,"off",0},{GFX_OBJECT_HIDING,"on",1},{GFX_UI_OPAQUE,"off",0},{GFX_UI_OPAQUE,"on",1},
    {GFX_LIVE_PIP,"off",0},{GFX_LIVE_PIP,"on",1},{GFX_LOT_IMPOSTERS,"off",0},{GFX_LOT_IMPOSTERS,"on",1},
    {GFX_LOT_OCCUPANTS,"off",0},{GFX_LOT_OCCUPANTS,"on",1},
    {GFX_LOT_SKIRT,"0",0},{GFX_LOT_SKIRT,"1",1},{GFX_LOT_SKIRT,"2",2},{GFX_LOT_SKIRT,"3",3},
    {GFX_ANIMATION_SAMPLING,"low",1},{GFX_ANIMATION_SAMPLING,"medium",2},{GFX_TEXTURE_DETAIL,"HIGH",3}
};

static void preset_columns(void)
{
    for (int preset = 0; preset < 4; ++preset) {
        struct gfx_values values;
        gfx_preset_values((enum gfx_preset)preset, &values);
        for (int option = 0; option < GFX_OPTION_COUNT; ++option)
            assert(values.value[option] == expected[preset][option]);
    }
}

static void valid_option_words(void)
{
    for (size_t i = 0; i < sizeof valid_words / sizeof valid_words[0]; ++i) {
        int value = -1;
        assert(gfx_option_parse(valid_words[i].option, valid_words[i].word, &value) && value == valid_words[i].value);
    }
}

static void invalid_option_words(void)
{
    int value;
    assert(!gfx_option_parse(GFX_OBJECT_DETAIL, "low", &value));
    assert(!gfx_option_parse(GFX_ANIMATION_SAMPLING, "high", &value));
    assert(!gfx_option_parse(GFX_LOT_SKIRT, "4", &value) && !gfx_option_parse(GFX_LOT_SKIRT, "-1", &value));
    assert(!gfx_option_parse(GFX_TEXTURE_DETAIL, "", &value));
    assert(gfx_option_find("SHADOWS", NULL) && !gfx_option_find("shadow", NULL));
}

static void manager_names(void)
{
    static const char *const names[GFX_OPTION_COUNT] = {
        "MaterialDetail","ObjectDetail","Shadows","EffectsQuality","LightingQuality","Reflection",
        "SnowOnGround","ObjectHiding","OpaqueUI","LivePIP","EnableLotImpostersInLot",
        "EnableNeighborhoodOccupantsInLot","LotSkirtSizeIncrease","AnimationSamplingLevel"
    };
    for (int i = 0; i < GFX_OPTION_COUNT; ++i)
        assert(!strcmp(gfx_option_manager_name((enum gfx_option)i), names[i]));
}

static void option_keys(void)
{
    static const char *const keys[GFX_OPTION_COUNT] = {
        "texture_detail","object_detail","shadows","effects","lighting","reflections","snow",
        "object_hiding","ui_opaque","live_pip","lot_imposters","lot_occupants","lot_skirt","animation_sampling"
    };
    for (int i = 0; i < GFX_OPTION_COUNT; ++i) {
        enum gfx_option found;
        assert(!strcmp(gfx_option_key((enum gfx_option)i), keys[i]));
        assert(gfx_option_find(keys[i], &found) && found == (enum gfx_option)i);
    }
}

static void explicit_key_wins(void)
{
    struct gfx_values keys, values;
    gfx_values_clear(&keys);
    keys.value[GFX_SHADOWS] = 1;
    keys.value[GFX_OBJECT_HIDING] = 1;
    gfx_resolve(&keys, true, GFX_PRESET_LOW, &values);
    assert(values.value[GFX_SHADOWS] == 1 && values.value[GFX_EFFECTS] == 1);
    assert(values.value[GFX_OBJECT_HIDING] == 1);
}

static void presets_leave_granular_options_unset(void)
{
    struct gfx_values values;
    for (int p = 0; p < 4; ++p) {
        gfx_preset_values((enum gfx_preset)p, &values);
        assert(values.value[GFX_OBJECT_HIDING] == -1 && values.value[GFX_LIVE_PIP] == -1);
    }
}

static void no_keys_stay_unset(void)
{
    struct gfx_values keys, values;
    gfx_values_clear(&keys);
    gfx_resolve(&keys, false, GFX_PRESET_HIGH, &values);
    assert(!gfx_values_any(&values));
}

int main(void)
{
    enum gfx_preset preset;
    assert(gfx_preset_find("LOW", &preset) && preset == GFX_PRESET_LOW);
    preset_columns(); valid_option_words(); invalid_option_words(); manager_names(); option_keys();
    explicit_key_wins(); presets_leave_granular_options_unset(); no_keys_stay_unset();
    puts("gfx_presets checks passed");
    return 0;
}
