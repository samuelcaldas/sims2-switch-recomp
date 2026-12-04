/* cheat_commands: catalog parsing, grouping, titles and help of CheatCommands.java. See cheat_commands.h. */
#include "cheat_commands.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define HELP_BUFFER_BYTES 1200

static const char TESTING_HELP[] = "Use true to enable developer mode and show the testingcheats checkbox in Live mode. "
                                   "Use false to turn it off.";

static int fold_compare(const char *a, const char *b)
{
    while (*a != '\0' && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
        ++a;
        ++b;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static size_t name_length(const char *row)
{
    const char *tab = strchr(row, '\t');
    return tab == NULL ? strlen(row) : (size_t)(tab - row);
}

static bool is_testing_cheats(const char *name)
{
    return fold_compare(name, CHEAT_TESTING_CHEATS) == 0;
}

static bool row_names_testing_cheats(const char *row)
{
    char name[CHEAT_NAME_BYTES];
    size_t length = name_length(row);
    if (length >= sizeof name)
        return false;
    memcpy(name, row, length);
    name[length] = '\0';
    return is_testing_cheats(name);
}

static bool already_seen(const char *const *unique, int unique_count, const char *row)
{
    for (int index = 0; index < unique_count; ++index)
        if (strcmp(unique[index], row) == 0)
            return true;
    return false;
}

/* Pass 1 validates and dedupes without touching the catalog, so errors leave it untouched. */
static enum cheat_parse_status collect(const char *const *rows, int count, const char **unique, int *unique_count,
                                       bool *has_testing)
{
    *unique_count = 0;
    *has_testing = false;
    for (int index = 0; index < count; ++index) {
        const char *row = rows[index];
        if (row == NULL || row[0] == '\0' || already_seen(unique, *unique_count, row))
            continue;
        if (name_length(row) >= CHEAT_NAME_BYTES)
            return CHEAT_PARSE_NAME_TOO_LONG;
        if (*unique_count == CHEAT_MAX_COMMANDS)
            return CHEAT_PARSE_TOO_MANY;
        unique[(*unique_count)++] = row;
        *has_testing = *has_testing || row_names_testing_cheats(row);
    }
    return *unique_count + (*has_testing ? 0 : 1) > CHEAT_MAX_COMMANDS ? CHEAT_PARSE_TOO_MANY : CHEAT_PARSE_OK;
}

static size_t help_length(const char *help)
{
    size_t length = strlen(help);
    if (length < CHEAT_HELP_BYTES)
        return length;
    length = CHEAT_HELP_BYTES - 1;
    while (length > 0 && ((unsigned char)help[length] & 0xC0) == 0x80)
        --length;
    return length;
}

static void make_command(struct cheat_command *command, const char *row, const char *input)
{
    size_t length = name_length(row);
    const char *help = row[length] == '\t' ? row + length + 1 : "";
    size_t help_bytes = help_length(help);
    memset(command, 0, sizeof *command);
    memcpy(command->name, row, length);
    memcpy(command->help, help, help_bytes);
    snprintf(command->input, sizeof command->input, "%s", input != NULL ? input : command->name);
}

/* Insert after the last command whose name folds equal or lower: a stable sort. */
static void insert_sorted(struct cheat_catalog *catalog, const struct cheat_command *command)
{
    int slot = catalog->count;
    while (slot > 0 && fold_compare(catalog->commands[slot - 1].name, command->name) > 0)
        --slot;
    memmove(&catalog->commands[slot + 1], &catalog->commands[slot],
            (size_t)(catalog->count - slot) * sizeof catalog->commands[0]);
    catalog->commands[slot] = *command;
    ++catalog->count;
}

enum cheat_parse_status cheat_catalog_parse(struct cheat_catalog *catalog, const char *const *rows, int count)
{
    const char *unique[CHEAT_MAX_COMMANDS];
    struct cheat_command command;
    enum cheat_parse_status status;
    int unique_count;
    bool has_testing;
    if (catalog == NULL || count < 0 || (rows == NULL && count > 0))
        return CHEAT_PARSE_BAD_ARGUMENT;
    status = collect(rows, count, unique, &unique_count, &has_testing);
    if (status != CHEAT_PARSE_OK)
        return status;
    catalog->count = 0;
    for (int index = 0; index < unique_count; ++index) {
        make_command(&command, unique[index], NULL);
        insert_sorted(catalog, &command);
    }
    if (has_testing)
        return CHEAT_PARSE_OK;
    make_command(&command, CHEAT_TESTING_CHEATS, "boolProp " CHEAT_TESTING_CHEATS " true");
    insert_sorted(catalog, &command);
    return CHEAT_PARSE_OK;
}

static size_t copy_out(const char *text, char *out, size_t capacity)
{
    if (capacity > 0)
        snprintf(out, capacity, "%s", text);
    return strlen(text);
}

static void build_title(const struct cheat_command *command, char *out, size_t capacity)
{
    if (is_testing_cheats(command->name))
        snprintf(out, capacity, "Developer mode (%s)", CHEAT_TESTING_CHEATS);
    else
        snprintf(out, capacity, "%s", command->name);
}

size_t cheat_command_title(const struct cheat_command *command, char *out, size_t capacity)
{
    char title[CHEAT_NAME_BYTES + 32];
    build_title(command, title, sizeof title);
    return copy_out(title, out, capacity);
}

size_t cheat_command_help(const struct cheat_command *command, char *out, size_t capacity)
{
    char text[HELP_BUFFER_BYTES];
    int used;
    build_title(command, text, sizeof text);
    used = (int)strlen(text);
    if (is_testing_cheats(command->name))
        used += snprintf(text + used, sizeof text - (size_t)used, "\n\n%s", TESTING_HELP);
    if (command->help[0] != '\0')
        snprintf(text + used, sizeof text - (size_t)used, "\n\nOriginal game syntax and help:\n%s", command->help);
    return copy_out(text, out, capacity);
}
