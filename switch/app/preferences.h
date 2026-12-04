/* preferences: pure C port of the non-Extender part of GamePreferences.java, with one control
 * profile per input mode (handheld, docked) as decided by the owner.
 *
 * Purpose: the player's control choices, tutorial-hint flags and the neighbourhood-backup option,
 * kept in a small key=value file read and written through file_system. Display options (UI scale,
 * frame rate, render scale) live in the game's own userProps.xml: see display_settings.h.
 * Per mode (profiles[input_mode]): ui_swipe_controls, object_height_buttons, world_target_radius
 * (Java: clamp 4..48, default 16), plus pointer_speed_percent, acceleration_percent and
 * stick_deadzone_percent (new for Switch, INFERRED ranges, not yet consumed by pad_mapper).
 * Shared: show_game_tools, back_up_neighborhoods and the hint flags.
 * File format: one `name=value` per line, `#` comments, LF or CRLF, no spaces around `=`, booleans
 * 1/0/true/false, integers decimal. Unknown names are ignored (forward compatible); a malformed
 * line or value is skipped and counted; out-of-range integers are clamped; later lines win.
 * Limits: file at most 16 KiB, lines up to 127 bytes. A NUL byte or an oversize file is rejected whole.
 * Failure: preferences_status; on every non-OK load the preferences are the defaults, never partial.
 * Not ported: the SharedPreferences store itself, language selection tables, the first-start
 * minimal-graphics offer texts (21 languages) and its flag files, launcher migration hooks.
 */
#ifndef SWITCH_APP_PREFERENCES_H
#define SWITCH_APP_PREFERENCES_H

#include <stdbool.h>

#include "file_system.h"
#include "input_frame.h"

#define PREF_TARGET_RADIUS_MIN 4
#define PREF_TARGET_RADIUS_MAX 48
#define PREF_TARGET_RADIUS_DEFAULT 16
#define PREF_POINTER_SPEED_MIN 25
#define PREF_POINTER_SPEED_MAX 300
#define PREF_ACCELERATION_MIN 0
#define PREF_ACCELERATION_MAX 300
#define PREF_DEADZONE_MIN 16
#define PREF_DEADZONE_MAX 95
#define PREF_FILE_LIMIT (16 * 1024)

enum preference_hint {
    PREF_HINT_FLOOR_SWIPE, PREF_HINT_CHEAT_MENU, PREF_HINT_CHEAT_MENU_HOLD, PREF_HINT_TESTING_CHEATS,
    PREF_HINT_QA_TESTING_CHEATS, PREF_HINT_TIME_SWIPE, PREF_HINT_MODS_LAYOUT, PREF_HINT_TARGET_RADIUS,
    PREF_HINT_COUNT
};

struct control_profile {
    bool ui_swipe_controls, object_height_buttons;
    int world_target_radius, pointer_speed_percent, acceleration_percent, stick_deadzone_percent;
};

struct preferences {
    struct control_profile profiles[INPUT_MODE_COUNT];
    bool show_game_tools, back_up_neighborhoods;
    bool hints_shown[PREF_HINT_COUNT];
};

enum preferences_status {
    PREFERENCES_OK = 0,
    PREFERENCES_MISSING,  /* no file: defaults */
    PREFERENCES_CORRUPT,  /* NUL byte or over 16 KiB: defaults */
    PREFERENCES_IO_ERROR,
    PREFERENCES_BAD_ARGUMENT
};

void preferences_defaults(struct preferences *prefs);

/* Clamp every integer of every profile into its range. */
void preferences_clamp(struct preferences *prefs);

/* Profile for a mode, NULL for an invalid mode. */
struct control_profile *preferences_profile(struct preferences *prefs, enum input_mode mode);

/* Load into `prefs`. `ignored_lines` (optional) receives the count of skipped malformed lines. */
enum preferences_status preferences_load(struct preferences *prefs, const struct file_system *files, const char *path,
                                         unsigned *ignored_lines);

/* Clamp a copy and write it atomically. The old file is untouched on failure. */
enum preferences_status preferences_save(const struct preferences *prefs, const struct file_system *files,
                                         const char *path);

/* Java takeHint: true exactly once per hint (the first call marks it shown). */
bool preferences_take_hint(struct preferences *prefs, enum preference_hint hint);

bool preferences_hint_shown(const struct preferences *prefs, enum preference_hint hint);

/* Java backUpNeighborhoods(String): false only for exactly "0" or "false"; NULL and anything else is true. */
bool preferences_parse_backup_option(const char *value);

#endif
