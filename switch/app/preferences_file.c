/* preferences_file: saving and the small helpers of preferences.h. See preferences.h. */
#include <stdio.h>
#include <string.h>

#include "preferences_table.h"

#define HEADER_LINE "# sims2 switch controls v1\n"

static int append_field(char *out, size_t capacity, const struct preferences *prefs, const struct pref_field *field)
{
    const char *slot = (const char *)prefs + field->offset;
    if (field->is_bool)
        return snprintf(out, capacity, "%s=%d\n", field->name, *(const bool *)slot ? 1 : 0);
    return snprintf(out, capacity, "%s=%d\n", field->name, *(const int *)slot);
}

static bool serialise(char *out, size_t capacity, const struct preferences *prefs)
{
    size_t used = (size_t)snprintf(out, capacity, "%s", HEADER_LINE);
    for (size_t index = 0; index < PREF_FIELD_COUNT; ++index) {
        int written = append_field(out + used, capacity - used, prefs, &PREF_FIELDS[index]);
        if (written < 0 || (size_t)written >= capacity - used)
            return false;
        used += (size_t)written;
    }
    return true;
}

enum preferences_status preferences_save(const struct preferences *prefs, const struct file_system *files,
                                         const char *path)
{
    char text[2048];
    struct preferences clamped;
    if (prefs == NULL || !file_system_is_complete(files) || path == NULL)
        return PREFERENCES_BAD_ARGUMENT;
    clamped = *prefs;
    preferences_clamp(&clamped);
    if (!serialise(text, sizeof text, &clamped))
        return PREFERENCES_IO_ERROR;
    if (files->write_atomic(files->user, path, text, strlen(text)) != FILE_OK)
        return PREFERENCES_IO_ERROR;
    return PREFERENCES_OK;
}

bool preferences_take_hint(struct preferences *prefs, enum preference_hint hint)
{
    if (prefs == NULL || (int)hint < 0 || hint >= PREF_HINT_COUNT || prefs->hints_shown[hint])
        return false;
    prefs->hints_shown[hint] = true;
    return true;
}

bool preferences_hint_shown(const struct preferences *prefs, enum preference_hint hint)
{
    if (prefs == NULL || (int)hint < 0 || hint >= PREF_HINT_COUNT)
        return true;
    return prefs->hints_shown[hint];
}

bool preferences_parse_backup_option(const char *value)
{
    if (value == NULL)
        return true;
    return strcmp(value, "0") != 0 && strcmp(value, "false") != 0;
}
