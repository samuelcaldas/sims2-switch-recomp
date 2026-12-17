#include "ini_values.h"
#include "display_settings.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

enum { PROFILE_ID_OFFSET = 13, PROFILE_ID_STRIDE = 24 };
/* The last free ids of the 64-bit seen set: 13 + two profiles of 24 ids ends at 61. */
enum { GAME_ID_AUDIO_CUBIC = 61, GAME_ID_CAS_LAYOUT = 62, GRAPHICS_LIVE_ID = 63, GRAPHICS_FLIP_ID = 64 };
enum { VALUE_BOOLEAN, VALUE_INTEGER, VALUE_FPS, VALUE_ACCEL, VALUE_STICKS, VALUE_MSAA, VALUE_FLAG };
static const struct {
    const char *name;
    size_t offset;
    int low, high, type;
} fields[] = {
#define FIELD(name, low, high, type) {#name, offsetof(struct mode_profile, name), low, high, type}
    FIELD(render_width, 320, 1920, VALUE_INTEGER), FIELD(render_height, 240, 1080, VALUE_INTEGER),
    FIELD(render_scale, DISPLAY_RENDER_SCALE_MIN, DISPLAY_RENDER_SCALE_MAX, VALUE_INTEGER),
    FIELD(ui_scale, DISPLAY_UI_SCALE_MIN, DISPLAY_UI_SCALE_MAX, VALUE_INTEGER),
    FIELD(fps_limit, DISPLAY_FRAME_RATE_MIN, DISPLAY_FRAME_RATE_MAX, VALUE_FPS),
    FIELD(upscaler, 0, 1, VALUE_INTEGER), FIELD(aa, 0, 1, VALUE_INTEGER),
    FIELD(msaa, 0, 4, VALUE_MSAA), FIELD(cpu_clock, 0, 0, VALUE_INTEGER),
    FIELD(gpu_clock, 0, 0, VALUE_INTEGER), FIELD(touch, 0, 1, VALUE_BOOLEAN),
    FIELD(ui_fsr, 0, 1, VALUE_FLAG), FIELD(adaptive_ui, 0, 1, VALUE_FLAG),
    FIELD(minimal_graphics, 0, 1, VALUE_FLAG),
    {"pointer_accel", offsetof(struct mode_profile, pointer_acceleration), 0, 300, VALUE_ACCEL},
    {"pointer", 0, 0, 0, VALUE_STICKS}
#undef FIELD
};
_Static_assert(sizeof fields / sizeof fields[0] < PROFILE_ID_STRIDE, "profile assignment IDs overlap");
_Static_assert(PROFILE_ID_OFFSET + INPUT_MODE_COUNT * PROFILE_ID_STRIDE <= 64, "assignment IDs exceed the 64-bit seen set");
_Static_assert(GAME_ID_AUDIO_CUBIC >= PROFILE_ID_OFFSET + INPUT_MODE_COUNT * PROFILE_ID_STRIDE && GAME_ID_CAS_LAYOUT < 64,
               "the [game] option IDs must sit past every profile ID and inside the seen set");

static enum ini_value_result boolean(const char *value, bool *out)
{
    if (!strcmp(value, "true") || !strcmp(value, "1")) *out = true;
    else if (!strcmp(value, "false") || !strcmp(value, "0")) *out = false;
    else return INI_VALUE_INVALID;
    return INI_VALUE_OK;
}

static bool known_edition(const char *value)
{
    static const char *const packs[] = {
        "Base", "EP1", "EP2", "EP3", "EP4", "EP5", "EP6", "EP7", "EP8", "EP9",
        "SP1", "SP2", "SP4", "SP5", "SP6", "SP7"};
    for (size_t index = 0; index < sizeof packs / sizeof packs[0]; ++index)
        if (!strcmp(packs[index], value)) return true;
    return false;
}

static bool language_tag(const char *value)
{
    size_t length = strlen(value);
    if (!strcmp(value, "system")) return true;
    if (length < 2 || length >= LAUNCHER_LANGUAGE_CAPACITY || !isalpha((unsigned char)value[0]) ||
        !isalpha((unsigned char)value[1]) || (length > 2 && (value[2] != '-' || length == 3)))
        return false;
    for (size_t index = 3; index < length; ++index)
        if (!isalnum((unsigned char)value[index]) && value[index] != '-') return false;
    return true;
}

/* PORT_OPTION_* switches of upstream 0.5.1-dev that the launcher exports (apply_settings_libnx.c). */
static struct ini_assignment game_option_value(struct launcher_config *config, const char *key, const char *value)
{
    if (!strcmp(key, "audio_cubic"))
        return (struct ini_assignment){GAME_ID_AUDIO_CUBIC, boolean(value, &config->audio_cubic)};
    if (!strcmp(key, "cas_layout"))
        return (struct ini_assignment){GAME_ID_CAS_LAYOUT, boolean(value, &config->cas_layout)};
    return (struct ini_assignment){0, INI_VALUE_UNKNOWN};
}

static struct ini_assignment game_value(struct launcher_config *config, const char *key, const char *value)
{
    if (!strcmp(key, "edition")) {
        if (!known_edition(value)) return (struct ini_assignment){0, INI_VALUE_INVALID};
        strcpy(config->edition, value);
        return (struct ini_assignment){0, INI_VALUE_OK};
    }
    if (!strcmp(key, "language")) {
        if (!language_tag(value)) return (struct ini_assignment){1, INI_VALUE_INVALID};
        strcpy(config->language, value);
        return (struct ini_assignment){1, INI_VALUE_OK};
    }
    if (strcmp(key, "data")) return game_option_value(config, key, value);
    if (!strcmp(value, "zip")) config->data = LAUNCHER_ZIP;
    else if (!strcmp(value, "folder")) config->data = LAUNCHER_FOLDER;
    else return (struct ini_assignment){2, INI_VALUE_INVALID};
    return (struct ini_assignment){2, INI_VALUE_OK};
}

static bool scaled_number(const char *value, long *result)
{
    char *end;
    errno = 0;
    long whole = strtol(value, &end, 10);
    if (end == value || (errno && errno != ERANGE)) return false;
    int fraction = 0, place = 10;
    if (*end == '.' && isdigit((unsigned char)end[1])) {
        while (isdigit((unsigned char)*++end)) {
            fraction += (*end - '0') * place;
            place /= 10;
        }
    }
    if (*end) return false;
    *result = whole > 3 ? 301 : whole < 0 || (*value == '-' && fraction) ? -1 : whole * 100 + fraction;
    return true;
}

static enum ini_value_result numeric(const char *value, int type, int low, int high, int *out)
{
    char *end;
    long number;
    if (type == VALUE_ACCEL) {
        if (!scaled_number(value, &number)) return INI_VALUE_INVALID;
    } else {
        number = strtol(value, &end, 10);
        if (end == value || *end) return INI_VALUE_INVALID;
    }
    if (type == VALUE_FPS && !number) low = 0;
    if (type == VALUE_MSAA && number != 0 && number != 2 && number != 4) {
        *out = 0;
        return INI_VALUE_CLAMPED;
    }
    *out = number < low ? low : number > high ? high : (int)number;
    return *out == number ? INI_VALUE_OK : INI_VALUE_CLAMPED;
}

static struct ini_assignment graphics_flip_value(struct launcher_config *config, const char *value)
{
    int seconds;
    enum ini_value_result result = numeric(value, VALUE_INTEGER, 0, 3600, &seconds);
    if (result != INI_VALUE_INVALID) config->graphics_flip = (unsigned)seconds;
    return (struct ini_assignment){GRAPHICS_FLIP_ID, result};
}

static enum ini_value_result profile_value(struct mode_profile *profile, enum input_mode mode,
                                          size_t field, const char *value)
{
    void *destination = (char *)profile + fields[field].offset;
    int type = fields[field].type, high = fields[field].high;
    if (type == VALUE_STICKS)
        return mode == INPUT_MODE_DOCKED && !strcmp(value, "sticks") ? INI_VALUE_OK : INI_VALUE_INVALID;
    if (type == VALUE_FLAG)
        return boolean(value, destination);
    if (type == VALUE_BOOLEAN)
        return mode == INPUT_MODE_HANDHELD ? boolean(value, destination) : INI_VALUE_INVALID;
    if (type == VALUE_ACCEL && mode != INPUT_MODE_DOCKED) return INI_VALUE_INVALID;
    if (mode == INPUT_MODE_HANDHELD && high == 1920) high = 1280;
    if (mode == INPUT_MODE_HANDHELD && high == 1080) high = 720;
    return numeric(value, type, fields[field].low, high, destination);
}

struct ini_assignment ini_apply_value(struct launcher_config *config, enum ini_section section,
                                      const char *key, const char *value)
{
    if (!*key) return (struct ini_assignment){0, INI_VALUE_INVALID};
    if (section == INI_GAME && !strcmp(key, "graphics_live"))
        return (struct ini_assignment){GRAPHICS_LIVE_ID, boolean(value, &config->graphics_live)};
    if (section == INI_GAME) return game_value(config, key, value);
    if (section == INI_DEBUG && !strcmp(key, "graphics_flip")) return graphics_flip_value(config, value);
    if (section == INI_DEBUG && !strcmp(key, "log"))
        return (struct ini_assignment){3, boolean(value, &config->log)};
    if (section == INI_DEBUG && !strcmp(key, "input_script"))
        return (struct ini_assignment){4, boolean(value, &config->input_script)};
    if (section == INI_DEBUG && !strcmp(key, "tone"))
        return (struct ini_assignment){7, boolean(value, &config->tone)};
    if (section == INI_DEBUG && !strcmp(key, "cm_probe"))
        return (struct ini_assignment){5, boolean(value, &config->cm_probe)};
    if (section == INI_DEBUG && !strcmp(key, "audio"))
        return (struct ini_assignment){8, boolean(value, &config->audio)};
    if (section == INI_DEBUG && !strcmp(key, "async_link"))
        return (struct ini_assignment){9, boolean(value, &config->async_link)};
    if (section == INI_DEBUG && !strcmp(key, "frame_profile"))
        return (struct ini_assignment){10, boolean(value, &config->frame_profile)};
    if (section == INI_DEBUG && !strcmp(key, "calib_marks"))
        return (struct ini_assignment){12, boolean(value, &config->calib_marks)};
    if (section == INI_DEBUG && !strcmp(key, "thread_profile"))
        return (struct ini_assignment){11, boolean(value, &config->thread_profile)};
    if (section == INI_DEBUG && !strcmp(key, "frame_stats"))
        return (struct ini_assignment){6, boolean(value, &config->frame_stats)};
    if (section != INI_HANDHELD && section != INI_DOCKED)
        return (struct ini_assignment){0, INI_VALUE_UNKNOWN};
    enum input_mode mode = section == INI_DOCKED ? INPUT_MODE_DOCKED : INPUT_MODE_HANDHELD;
    for (size_t index = 0; index < sizeof fields / sizeof fields[0]; ++index)
        if (!strcmp(key, fields[index].name))
            return (struct ini_assignment){PROFILE_ID_OFFSET + mode * PROFILE_ID_STRIDE + index,
                                          profile_value(&config->profiles[mode], mode, index, value)};
    return (struct ini_assignment){0, INI_VALUE_UNKNOWN};
}
