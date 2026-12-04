/* preferences: defaults, clamping and the table-driven file format. See preferences.h. */
#include "preferences.h"

#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "preferences_table.h"

#define LINE_LIMIT 127

void preferences_defaults(struct preferences *prefs)
{
    memset(prefs, 0, sizeof *prefs);
    for (size_t index = 0; index < PREF_FIELD_COUNT; ++index) {
        const struct pref_field *field = &PREF_FIELDS[index];
        if (field->is_bool)
            *(bool *)((char *)prefs + field->offset) = field->default_value != 0;
        else
            *(int *)((char *)prefs + field->offset) = field->default_value;
    }
}

void preferences_clamp(struct preferences *prefs)
{
    for (size_t index = 0; index < PREF_FIELD_COUNT; ++index) {
        const struct pref_field *field = &PREF_FIELDS[index];
        int *value = (int *)((char *)prefs + field->offset);
        if (field->is_bool)
            continue;
        *value = *value < field->minimum ? field->minimum : (*value > field->maximum ? field->maximum : *value);
    }
}

struct control_profile *preferences_profile(struct preferences *prefs, enum input_mode mode)
{
    if (prefs == NULL || (int)mode < 0 || mode >= INPUT_MODE_COUNT)
        return NULL;
    return &prefs->profiles[mode];
}

static bool parse_bool(const char *text, bool *out)
{
    if (strcmp(text, "1") == 0 || strcmp(text, "true") == 0) {
        *out = true;
        return true;
    }
    if (strcmp(text, "0") != 0 && strcmp(text, "false") != 0)
        return false;
    *out = false;
    return true;
}

static bool parse_int(const char *text, int *out)
{
    char *end = NULL;
    long value;
    if (text[0] == '\0')
        return false;
    errno = 0;
    value = strtol(text, &end, 10);
    if (errno != 0 || *end != '\0' || value > INT_MAX || value < INT_MIN)
        return false;
    *out = (int)value;
    return true;
}

/* 1 applied, 0 unknown name (ignored silently), -1 known name with a bad value. */
static int apply_line(struct preferences *prefs, const char *name, const char *value)
{
    for (size_t index = 0; index < PREF_FIELD_COUNT; ++index) {
        const struct pref_field *field = &PREF_FIELDS[index];
        char *slot = (char *)prefs + field->offset;
        int parsed;
        bool flag;
        if (strcmp(field->name, name) != 0)
            continue;
        if (field->is_bool)
            return parse_bool(value, &flag) ? (*(bool *)slot = flag, 1) : -1;
        if (!parse_int(value, &parsed))
            return -1;
        *(int *)slot = parsed;
        return 1;
    }
    return 0;
}

static bool handle_line(struct preferences *prefs, char *line, size_t length)
{
    char *equals;
    if (length > 0 && line[length - 1] == '\r')
        line[--length] = '\0';
    if (length == 0 || line[0] == '#')
        return true;
    equals = strchr(line, '=');
    if (length > LINE_LIMIT || equals == NULL || equals == line)
        return false;
    *equals = '\0';
    return apply_line(prefs, line, equals + 1) >= 0;
}

static unsigned parse_text(struct preferences *prefs, char *text)
{
    unsigned ignored = 0;
    char *line = text;
    while (*line != '\0') {
        char *end = strchr(line, '\n');
        size_t length = end != NULL ? (size_t)(end - line) : strlen(line);
        if (end != NULL)
            *end = '\0';
        if (!handle_line(prefs, line, length))
            ++ignored;
        line += length + (end != NULL ? 1 : 0);
    }
    return ignored;
}

enum preferences_status preferences_load(struct preferences *prefs, const struct file_system *files, const char *path,
                                         unsigned *ignored_lines)
{
    char text[PREF_FILE_LIMIT + 1];
    struct preferences parsed;
    size_t length = 0;
    enum file_status read;
    unsigned ignored;
    if (prefs == NULL)
        return PREFERENCES_BAD_ARGUMENT;
    preferences_defaults(prefs);
    if (ignored_lines != NULL)
        *ignored_lines = 0;
    if (!file_system_is_complete(files) || path == NULL)
        return PREFERENCES_BAD_ARGUMENT;
    read = files->read_file(files->user, path, text, sizeof text, &length);
    if (read == FILE_NOT_FOUND)
        return PREFERENCES_MISSING;
    if (read == FILE_TOO_LARGE || (read == FILE_OK && strlen(text) != length))
        return PREFERENCES_CORRUPT;
    if (read != FILE_OK)
        return PREFERENCES_IO_ERROR;
    preferences_defaults(&parsed);
    ignored = parse_text(&parsed, text);
    preferences_clamp(&parsed);
    *prefs = parsed;
    if (ignored_lines != NULL)
        *ignored_lines = ignored;
    return PREFERENCES_OK;
}
