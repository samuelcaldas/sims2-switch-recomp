#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include "startup_libnx.h"

static void set_integer(const char *key, int value)
{
    char text[24];
    snprintf(text, sizeof text, "%d", value);
    setenv(key, text, 1);
}

static SetLanguage system_language(void)
{
    u64 code;
    SetLanguage language = SetLanguage_ENUS;
    if (R_FAILED(setInitialize()))
        return language;
    if (R_SUCCEEDED(setGetSystemLanguage(&code)))
        setMakeLanguage(code, &language);
    setExit();
    return language;
}

/* The guest contract is a Steam name or registry ID. These IDs come from
 * s2_language_init, independent of the two status-report languages. */
static unsigned system_language_id(SetLanguage language)
{
    switch (language) {
    case SetLanguage_FR: case SetLanguage_FRCA: return 2;
    case SetLanguage_DE: return 3;
    case SetLanguage_IT: return 4;
    case SetLanguage_ES: case SetLanguage_ES419: return 5;
    case SetLanguage_NL: return 8;
    case SetLanguage_PTBR: return 10;
    case SetLanguage_JA: return 14;
    case SetLanguage_KO: return 15;
    case SetLanguage_RU: return 16;
    case SetLanguage_ZHCN: case SetLanguage_ZHHANS: return 17;
    case SetLanguage_ZHTW: case SetLanguage_ZHHANT: return 18;
    case SetLanguage_PT: return 23;
    default: return 1;
    }
}

static unsigned language_id(const char *tag)
{
    if (!strcmp(tag, "system")) return system_language_id(system_language());
    if (!strcasecmp(tag, "pt-BR")) return 10;
    if (!strncasecmp(tag, "pt", 2)) return 23;
    if (!strncasecmp(tag, "fr", 2)) return 2;
    if (!strncasecmp(tag, "de", 2)) return 3;
    if (!strncasecmp(tag, "it", 2)) return 4;
    if (!strncasecmp(tag, "es", 2)) return 5;
    if (!strncasecmp(tag, "sv", 2)) return 6;
    if (!strncasecmp(tag, "fi", 2)) return 7;
    if (!strncasecmp(tag, "nl", 2)) return 8;
    if (!strncasecmp(tag, "da", 2)) return 9;
    if (!strncasecmp(tag, "cs", 2)) return 11;
    if (!strncasecmp(tag, "ja", 2)) return 14;
    if (!strncasecmp(tag, "ko", 2)) return 15;
    if (!strncasecmp(tag, "ru", 2)) return 16;
    if (!strcasecmp(tag, "zh-Hant") || !strcasecmp(tag, "zh-TW")) return 18;
    if (!strncasecmp(tag, "zh", 2)) return 17;
    if (!strncasecmp(tag, "pl", 2)) return 20;
    if (!strncasecmp(tag, "th", 2)) return 21;
    if (!strncasecmp(tag, "nb", 2)) return 22;
    if (!strncasecmp(tag, "hu", 2)) return 25;
    return 1;
}

static void graphics_note(const struct launcher_config *config)
{
    bool handheld = gfx_values_any(&config->profiles[INPUT_MODE_HANDHELD].gfx);
    bool docked = gfx_values_any(&config->profiles[INPUT_MODE_DOCKED].gfx);
    if (handheld == docked) return;
    char line[192];
    snprintf(line, sizeof line, "SIMS2_SWITCH_GFX note=only [%s] names graphics options; the other mode leaves them unchanged",
             handheld ? "handheld" : "docked");
    svcOutputDebugString(line, strlen(line)); launcher_log_line(line);
}

void launcher_apply_initial_settings(const struct launcher_config *config)
{
    bool docked = appletGetOperationMode() == AppletOperationMode_Console;
    const struct mode_profile *profile = &config->profiles[docked ? INPUT_MODE_DOCKED : INPUT_MODE_HANDHELD];
    set_integer("S2_UI_SCALE", profile->ui_scale);
    set_integer("S2_FPS_LIMIT", profile->fps_limit);
    set_integer("S2_RENDER_SCALE", profile->render_scale);
    set_integer("PORT_OPTION_RENDER_AA", profile->aa);
    set_integer("PORT_OPTION_RENDER_MSAA", profile->msaa);
    set_integer("PORT_OPTION_RENDER_UPSCALER", profile->upscaler);
    set_integer("S2_SCREEN_WIDTH", profile->render_width);
    set_integer("S2_SCREEN_HEIGHT", profile->render_height);
    set_integer("PORT_OPTION_UI_FSR", profile->ui_fsr);
    set_integer("PORT_OPTION_ADAPTIVE_UI", profile->adaptive_ui);
    set_integer("PORT_OPTION_MINIMAL_GRAPHICS", gfx_values_any(&profile->gfx) ? 0 : profile->minimal_graphics);
    set_integer("PORT_OPTION_AUDIO_CUBIC", config->audio_cubic);
    set_integer("PORT_OPTION_CAS_LAYOUT", config->cas_layout);
    set_integer("S2_GRAPHICS_LIVE", config->graphics_live);
    set_integer("S2_GRAPHICS_FLIP", (int)config->graphics_flip);
    graphics_note(config);
    set_integer("S2_AUDIO_OUTPUT", config->audio);
    set_integer("S2_ASYNC_LINK", config->async_link);
    set_integer("S2_FRAME_PROFILE", config->frame_profile);
    set_integer("S2_THREAD_PROFILE", config->thread_profile);
    set_integer("S2_CALIB_MARKS", config->calib_marks);
    set_integer("S2_LANGUAGE", (int)language_id(config->language));
}
