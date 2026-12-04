/* neighborhood_names: hand-written equivalents of the Java regexes. See neighborhood_recovery.h. */
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "neighborhood_internal.h"

static bool is_name_character(char value)
{
    return isalnum((unsigned char)value) || value == '_' || value == '-';
}

bool recovery_equal_fold(const char *a, const char *b)
{
    return strlen(a) == strlen(b) && recovery_starts_with_fold(a, b);
}

bool recovery_starts_with_fold(const char *text, const char *prefix)
{
    for (; *prefix != '\0'; ++text, ++prefix)
        if (*text == '\0' || tolower((unsigned char)*text) != tolower((unsigned char)*prefix))
            return false;
    return true;
}

/* userdata, optionally followed by -qa- and 1..64 name characters. */
bool recovery_is_profile_name(const char *text)
{
    size_t length;
    if (text == NULL || strncmp(text, "userdata", 8) != 0)
        return false;
    if (text[8] == '\0')
        return true;
    if (strncmp(text + 8, "-qa-", 4) != 0)
        return false;
    length = strlen(text + 12);
    if (length < 1 || length > 64)
        return false;
    for (size_t index = 12; text[index] != '\0'; ++index)
        if (!is_name_character(text[index]))
            return false;
    return true;
}

/* One letter then 3..6 digits. */
bool recovery_is_id(const char *text)
{
    size_t length = text == NULL ? 0 : strlen(text);
    if (length < 4 || length > 7 || !isalpha((unsigned char)text[0]))
        return false;
    for (size_t index = 1; index < length; ++index)
        if (!isdigit((unsigned char)text[index]))
            return false;
    return true;
}

static bool digits_then(const char *text, const char *tail)
{
    size_t digits = 0;
    while (isdigit((unsigned char)text[digits]))
        ++digits;
    return digits > 0 && recovery_equal_fold(text + digits, tail);
}

static bool is_kind_then_package(const char *rest)
{
    static const char *const numbered[] = {"Suburb", "University", "Downtown", "Vacation"};
    if (recovery_equal_fold(rest, "Neighborhood.package"))
        return true;
    for (size_t index = 0; index < sizeof numbered / sizeof numbered[0]; ++index)
        if (recovery_starts_with_fold(rest, numbered[index]) && digits_then(rest + strlen(numbered[index]), ".package"))
            return true;
    return false;
}

bool recovery_is_package(const char *text)
{
    char id[RECOVERY_NAME_BYTES];
    const char *underscore = text == NULL ? NULL : strchr(text, '_');
    size_t length = underscore == NULL ? 0 : (size_t)(underscore - text);
    if (length == 0 || length >= sizeof id)
        return false;
    memcpy(id, text, length);
    id[length] = '\0';
    return recovery_is_id(id) && is_kind_then_package(underscore + 1);
}

static bool is_lower_hex(char value)
{
    return (value >= '0' && value <= '9') || (value >= 'a' && value <= 'f');
}

/* [0-9a-f-]{36} like the Java check (it does not demand the 8-4-4-4-12 layout). */
bool recovery_is_uuid(const char *text)
{
    if (text == NULL || strlen(text) != 36)
        return false;
    for (size_t index = 0; index < 36; ++index)
        if (!is_lower_hex(text[index]) && text[index] != '-')
            return false;
    return true;
}

bool recovery_is_hash(const char *text)
{
    if (text == NULL)
        return false;
    if (strcmp(text, RECOVERY_HASH_MISSING) == 0)
        return true;
    if (strlen(text) != 64)
        return false;
    for (size_t index = 0; index < 64; ++index)
        if (!is_lower_hex(text[index]))
            return false;
    return true;
}

bool recovery_format_path(char out[RECOVERY_PATH_BYTES], const char *format, ...)
{
    va_list arguments;
    int written;
    va_start(arguments, format);
    written = vsnprintf(out, RECOVERY_PATH_BYTES, format, arguments);
    va_end(arguments);
    return written >= 0 && written < RECOVERY_PATH_BYTES;
}

bool recovery_neighborhoods_path(char out[RECOVERY_PATH_BYTES], const char *profile_path)
{
    return recovery_format_path(out, "%s/Documents/EA Games/The Sims 2 Legacy/Neighborhoods", profile_path);
}
