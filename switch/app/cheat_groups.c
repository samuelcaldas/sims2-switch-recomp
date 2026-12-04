/* cheat_groups: the group rules and labels of CheatCommands.java. See cheat_commands.h. */
#include "cheat_commands.h"

#include <ctype.h>
#include <string.h>

static const char *const GROUP_LABELS[CHEAT_GROUP_COUNT] = {
    "Money, needs and rewards", "Sims and family", "Building and objects", "Neighborhood and lots",
    "Time and animation", "Graphics, effects and audio", "Properties and console", "Diagnostics and other commands"};

static bool has_any(const char *name, const char *const *needles)
{
    for (; *needles != NULL; ++needles)
        if (strstr(name, *needles) != NULL)
            return true;
    return false;
}

static bool equals_any(const char *name, const char *const *words)
{
    for (; *words != NULL; ++words)
        if (strcmp(name, *words) == 0)
            return true;
    return false;
}

static bool ends_with(const char *text, const char *suffix)
{
    size_t length = strlen(text), tail = strlen(suffix);
    return length >= tail && strcmp(text + length - tail, suffix) == 0;
}

static bool rule_money(const char *n)
{
    static const char *const has[] = {"money", "fund", "aspiration", "motive", "careerreward", NULL};
    static const char *const is[] = {"kaching", "motherlode", NULL};
    return has_any(n, has) || equals_any(n, is);
}

static bool rule_sims(const char *n)
{
    static const char *const has[] = {"aging", "agesim", "simdna", "simoutfit", "skeleton", "headline", "plumbbob",
                                      "neighbortofamily", NULL};
    static const char *const is[] = {"forcetwins", "faceblendlimits", NULL};
    return has_any(n, has) || equals_any(n, is);
}

static bool rule_building(const char *n)
{
    static const char *const has[] = {"object", "wall", "fence", "awning", "roof", "floor", "level", "placement", NULL};
    return has_any(n, has);
}

static bool rule_city(const char *n)
{
    static const char *const has[] = {"neighborhood", "lot", "terrain", "vacation", NULL};
    return has_any(n, has);
}

static bool rule_time(const char *n)
{
    static const char *const has[] = {"slowmotion", "speed", "time", NULL};
    return strcmp(n, "sethour") == 0 || has_any(n, has) || strncmp(n, "displayanim", 11) == 0;
}

static bool rule_graphics(const char *n)
{
    static const char *const has[] = {"bloom", "vignette", "filmgrain", "letterbox", "render", "vsync", "effect",
                                      "audio", NULL};
    static const char *const is[] = {"eh", "aev", "ams", "listener", "fog", "overlay", "lightmap", "unlitroomcolor", NULL};
    return has_any(n, has) || equals_any(n, is);
}

static bool rule_console(const char *n)
{
    static const char *const is[] = {CHEAT_TESTING_CHEATS, "help", "clear", "exit", "expand", "history", "gameversion", NULL};
    return equals_any(n, is) || ends_with(n, "prop");
}

int cheat_command_group(const struct cheat_command *command)
{
    static bool (*const rules[CHEAT_GROUP_COUNT - 1])(const char *) = {
        rule_money, rule_sims, rule_building, rule_city, rule_time, rule_graphics, rule_console};
    char lower[CHEAT_NAME_BYTES];
    size_t index;
    for (index = 0; command->name[index] != '\0' && index < sizeof lower - 1; ++index)
        lower[index] = (char)tolower((unsigned char)command->name[index]);
    lower[index] = '\0';
    for (int group = 0; group < CHEAT_GROUP_COUNT - 1; ++group)
        if (rules[group](lower))
            return group;
    return CHEAT_GROUP_COUNT - 1;
}

const char *cheat_group_label(int group)
{
    return group < 0 || group >= CHEAT_GROUP_COUNT ? NULL : GROUP_LABELS[group];
}
