/* display_settings: see display_settings.h. */
#include "display_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "user_props_xml.h"

#define SAVE_SLACK 4096

static int clamp(int value, int low, int high)
{
    return value < low ? low : (value > high ? high : value);
}

void display_settings_defaults(struct display_settings *settings)
{
    memset(settings, 0, sizeof *settings);
    settings->ui_scale = DISPLAY_UI_SCALE_DEFAULT;
    settings->frame_rate_limit = DISPLAY_FRAME_RATE_DEFAULT;
    settings->render_scale = DISPLAY_RENDER_SCALE_DEFAULT;
}

void display_settings_clamp(struct display_settings *settings)
{
    settings->ui_scale = clamp(settings->ui_scale, DISPLAY_UI_SCALE_MIN, DISPLAY_UI_SCALE_MAX);
    settings->frame_rate_limit = settings->frame_rate_limit == 0
        ? 0 : clamp(settings->frame_rate_limit, DISPLAY_FRAME_RATE_MIN, DISPLAY_FRAME_RATE_MAX);
    settings->render_scale = clamp(settings->render_scale, DISPLAY_RENDER_SCALE_MIN, DISPLAY_RENDER_SCALE_MAX);
    settings->display_mode[DISPLAY_MODE_BYTES - 1] = '\0';
}

static enum display_status read_props(const struct file_system *files, const char *path, char *text, size_t capacity,
                                      size_t *length)
{
    switch (files->read_file(files->user, path, text, capacity, length)) {
    case FILE_OK: return DISPLAY_OK;
    case FILE_NOT_FOUND: return DISPLAY_MISSING;
    case FILE_TOO_LARGE: return DISPLAY_TOO_LARGE;
    default: return DISPLAY_IO_ERROR;
    }
}

enum display_status display_settings_load(struct display_settings *settings, const struct file_system *files,
                                          const char *props_path)
{
    char *text;
    size_t length = 0;
    enum display_status status;
    int value;
    if (settings == NULL)
        return DISPLAY_BAD_ARGUMENT;
    display_settings_defaults(settings);
    if (!file_system_is_complete(files) || props_path == NULL)
        return DISPLAY_BAD_ARGUMENT;
    text = malloc((size_t)DISPLAY_FILE_LIMIT + 1);
    if (text == NULL)
        return DISPLAY_IO_ERROR;
    status = read_props(files, props_path, text, (size_t)DISPLAY_FILE_LIMIT + 1, &length);
    if (status == DISPLAY_OK) {
        if ((value = user_props_int(text, "s2UIScale")) > 0)
            settings->ui_scale = value;
        if ((value = user_props_int(text, "s2FrameRateLimit")) >= 0)
            settings->frame_rate_limit = value;
        if ((value = user_props_int(text, "s2RenderScale")) > 0)
            settings->render_scale = value;
        display_settings_clamp(settings);
    }
    free(text);
    return status;
}

static bool apply_settings(char *text, size_t capacity, const struct display_settings *settings)
{
    char number[16];
    snprintf(number, sizeof number, "%d", settings->ui_scale);
    if (!user_props_set(text, capacity, USER_PROPS_ELEMENT_UINT32, USER_PROPS_TYPE_UINT32, "s2UIScale", number))
        return false;
    snprintf(number, sizeof number, "%d", settings->frame_rate_limit);
    if (!user_props_set(text, capacity, USER_PROPS_ELEMENT_UINT32, USER_PROPS_TYPE_UINT32, "s2FrameRateLimit", number))
        return false;
    snprintf(number, sizeof number, "%d", settings->render_scale);
    if (!user_props_set(text, capacity, USER_PROPS_ELEMENT_UINT32, USER_PROPS_TYPE_UINT32, "s2RenderScale", number))
        return false;
    if (settings->display_mode[0] == '\0')
        return true;
    return user_props_set(text, capacity, USER_PROPS_ELEMENT_STRING, USER_PROPS_TYPE_STRING,
                          "activeDeviceDisplayMode", settings->display_mode);
}

static bool structure_ok(const char *text, size_t length)
{
    return length > 0 && strlen(text) == length && strstr(text, USER_PROPS_OPEN_TAG) != NULL
        && strstr(text, USER_PROPS_CLOSE_TAG) != NULL;
}

enum display_status display_settings_save(const struct display_settings *settings, const struct file_system *files,
                                          const char *props_path)
{
    struct display_settings clamped;
    size_t capacity = (size_t)DISPLAY_FILE_LIMIT + SAVE_SLACK, length = 0;
    enum display_status status;
    char *text;
    if (settings == NULL || !file_system_is_complete(files) || props_path == NULL)
        return DISPLAY_BAD_ARGUMENT;
    clamped = *settings;
    display_settings_clamp(&clamped);
    text = malloc(capacity);
    if (text == NULL)
        return DISPLAY_IO_ERROR;
    status = read_props(files, props_path, text, (size_t)DISPLAY_FILE_LIMIT + 1, &length);
    if (status == DISPLAY_OK && !structure_ok(text, length))
        status = DISPLAY_CORRUPT;
    if (status == DISPLAY_OK && !apply_settings(text, capacity, &clamped))
        status = DISPLAY_CORRUPT;
    if (status == DISPLAY_OK && user_props_int(text, "s2UIScale") != clamped.ui_scale)
        status = DISPLAY_CORRUPT;
    if (status == DISPLAY_OK && files->write_atomic(files->user, props_path, text, strlen(text)) != FILE_OK)
        status = DISPLAY_IO_ERROR;
    free(text);
    return status;
}
