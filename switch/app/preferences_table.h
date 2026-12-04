/* preferences_table: the field table shared by preferences.c and preferences_file.c (internal). */
#ifndef SWITCH_APP_PREFERENCES_TABLE_H
#define SWITCH_APP_PREFERENCES_TABLE_H

#include <stdbool.h>
#include <stddef.h>

#include "preferences.h"

struct pref_field {
    const char *name;
    size_t offset;
    bool is_bool;
    int default_value, minimum, maximum;
};

#define PREF_BOOL(file_name, member, fallback) {file_name, offsetof(struct preferences, member), true, fallback, 0, 1}
#define PREF_INT(file_name, member, fallback, low, high) \
    {file_name, offsetof(struct preferences, member), false, fallback, low, high}
#define PREF_MODE_FIELDS(prefix, mode)                                                                           \
    PREF_BOOL(prefix ".ui_swipe_controls", profiles[mode].ui_swipe_controls, 1),                                  \
    PREF_BOOL(prefix ".object_height_buttons", profiles[mode].object_height_buttons, 1),                          \
    PREF_INT(prefix ".world_target_radius", profiles[mode].world_target_radius, PREF_TARGET_RADIUS_DEFAULT,      \
             PREF_TARGET_RADIUS_MIN, PREF_TARGET_RADIUS_MAX),                                                    \
    PREF_INT(prefix ".pointer_speed_percent", profiles[mode].pointer_speed_percent, 100, PREF_POINTER_SPEED_MIN, \
             PREF_POINTER_SPEED_MAX),                                                                            \
    PREF_INT(prefix ".acceleration_percent", profiles[mode].acceleration_percent, 100, PREF_ACCELERATION_MIN,    \
             PREF_ACCELERATION_MAX),                                                                             \
    PREF_INT(prefix ".stick_deadzone_percent", profiles[mode].stick_deadzone_percent, PREF_DEADZONE_MIN,         \
             PREF_DEADZONE_MIN, PREF_DEADZONE_MAX)

/* Hint names are the SharedPreferences keys of GamePreferences.java. */
static const struct pref_field PREF_FIELDS[] = {
    PREF_MODE_FIELDS("handheld", INPUT_MODE_HANDHELD),
    PREF_MODE_FIELDS("docked", INPUT_MODE_DOCKED),
    PREF_BOOL("show_game_tools", show_game_tools, 0),
    PREF_BOOL("neighborhood_backups", back_up_neighborhoods, 1),
    PREF_BOOL("floor_swipe_hint_shown", hints_shown[PREF_HINT_FLOOR_SWIPE], 0),
    PREF_BOOL("cheat_menu_hint_shown", hints_shown[PREF_HINT_CHEAT_MENU], 0),
    PREF_BOOL("cheat_menu_hold_hint_shown", hints_shown[PREF_HINT_CHEAT_MENU_HOLD], 0),
    PREF_BOOL("testing_cheats_hint_shown", hints_shown[PREF_HINT_TESTING_CHEATS], 0),
    PREF_BOOL("qa_testing_cheats_hint_shown", hints_shown[PREF_HINT_QA_TESTING_CHEATS], 0),
    PREF_BOOL("time_swipe_hint_shown", hints_shown[PREF_HINT_TIME_SWIPE], 0),
    PREF_BOOL("mods_layout_hint_shown", hints_shown[PREF_HINT_MODS_LAYOUT], 0),
    PREF_BOOL("world_target_radius_hint_shown", hints_shown[PREF_HINT_TARGET_RADIUS], 0),
};

#define PREF_FIELD_COUNT (sizeof PREF_FIELDS / sizeof PREF_FIELDS[0])

#endif
