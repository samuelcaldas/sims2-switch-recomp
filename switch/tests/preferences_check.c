/* Host check for preferences (GamePreferences.java, non-Extender part) over the fake file system. */
#include <stdio.h>
#include <string.h>

#include "check_support.h"
#include "fake_file_system.h"
#include "preferences.h"

#define PATH "sdmc:/sims2/controls.txt"

static void check_defaults(void) /* rows G1 G2 */
{
    struct preferences prefs;
    preferences_defaults(&prefs);
    for (int mode = 0; mode < INPUT_MODE_COUNT; ++mode) {
        const struct control_profile *profile = preferences_profile(&prefs, (enum input_mode)mode);
        CHECK(profile->ui_swipe_controls);          /* Java default true */
        CHECK(profile->object_height_buttons);      /* Java default true */
        CHECK_EQ(profile->world_target_radius, 16); /* Java default 16 */
        CHECK_EQ(profile->pointer_speed_percent, 100);
        CHECK_EQ(profile->acceleration_percent, 100);
        CHECK_EQ(profile->stick_deadzone_percent, 16);
    }
    CHECK(!prefs.show_game_tools);                  /* Java default false */
    CHECK(prefs.back_up_neighborhoods);
    for (int hint = 0; hint < PREF_HINT_COUNT; ++hint)
        CHECK(!preferences_hint_shown(&prefs, (enum preference_hint)hint));
    CHECK(preferences_profile(&prefs, (enum input_mode)7) == NULL);
    CHECK(preferences_profile(&prefs, (enum input_mode)-1) == NULL);
    CHECK(preferences_profile(NULL, INPUT_MODE_DOCKED) == NULL);
}

static void check_round_trip_keeps_profiles_independent(void) /* row G3 */
{
    struct fake_fs fake = {0};
    struct file_system files = fake_interface(&fake);
    struct preferences saved, loaded;
    unsigned ignored = 99;
    preferences_defaults(&saved);
    preferences_profile(&saved, INPUT_MODE_HANDHELD)->world_target_radius = 30;
    preferences_profile(&saved, INPUT_MODE_HANDHELD)->ui_swipe_controls = false;
    preferences_profile(&saved, INPUT_MODE_DOCKED)->world_target_radius = 9;
    preferences_profile(&saved, INPUT_MODE_DOCKED)->pointer_speed_percent = 140;
    preferences_profile(&saved, INPUT_MODE_DOCKED)->acceleration_percent = 0;
    preferences_profile(&saved, INPUT_MODE_DOCKED)->stick_deadzone_percent = 40;
    saved.show_game_tools = true;
    saved.back_up_neighborhoods = false;
    preferences_take_hint(&saved, PREF_HINT_TIME_SWIPE);
    CHECK_EQ(preferences_save(&saved, &files, PATH), PREFERENCES_OK);
    CHECK_EQ(preferences_load(&loaded, &files, PATH, &ignored), PREFERENCES_OK);
    CHECK_EQ(ignored, 0);
    CHECK_EQ(memcmp(&saved, &loaded, sizeof saved), 0);
    CHECK_EQ(preferences_profile(&loaded, INPUT_MODE_HANDHELD)->world_target_radius, 30);
    CHECK_EQ(preferences_profile(&loaded, INPUT_MODE_DOCKED)->world_target_radius, 9);
    CHECK(preferences_hint_shown(&loaded, PREF_HINT_TIME_SWIPE));
    CHECK(!preferences_hint_shown(&loaded, PREF_HINT_FLOOR_SWIPE));
    fake_free(&fake);
}

static void check_file_format_is_pinned(void) /* row G4 */
{
    struct fake_fs fake = {0};
    struct file_system files = fake_interface(&fake);
    struct preferences prefs;
    const char *text;
    preferences_defaults(&prefs);
    preferences_save(&prefs, &files, PATH);
    text = fake_find(&fake, PATH)->data;
    CHECK(strncmp(text, "# sims2 switch controls v1\nhandheld.ui_swipe_controls=1\nhandheld.object_height_buttons=1\n"
                        "handheld.world_target_radius=16\n", 99) == 0);
    CHECK(strstr(text, "docked.stick_deadzone_percent=16\n") != NULL);
    CHECK(strstr(text, "show_game_tools=0\nneighborhood_backups=1\nfloor_swipe_hint_shown=0\n") != NULL);
    CHECK(strstr(text, "world_target_radius_hint_shown=0\n") != NULL);
    fake_free(&fake);
}

static void load_text(struct preferences *prefs, const char *text, enum preferences_status *status, unsigned *ignored)
{
    struct fake_fs fake = {0};
    struct file_system files = fake_interface(&fake);
    fake_put_text(&fake, PATH, text);
    *status = preferences_load(prefs, &files, PATH, ignored);
    fake_free(&fake);
}

static void check_clamping(void) /* rows G5 G6 */
{
    struct preferences prefs;
    enum preferences_status status;
    unsigned ignored;
    load_text(&prefs, "handheld.world_target_radius=3\ndocked.world_target_radius=49\n"
                      "docked.pointer_speed_percent=24\nhandheld.pointer_speed_percent=301\n"
                      "docked.acceleration_percent=-5\nhandheld.acceleration_percent=301\n"
                      "docked.stick_deadzone_percent=15\nhandheld.stick_deadzone_percent=96\n", &status, &ignored);
    CHECK_EQ(status, PREFERENCES_OK);
    CHECK_EQ(ignored, 0);
    CHECK_EQ(prefs.profiles[INPUT_MODE_HANDHELD].world_target_radius, 4);
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].world_target_radius, 48);
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].pointer_speed_percent, 25);
    CHECK_EQ(prefs.profiles[INPUT_MODE_HANDHELD].pointer_speed_percent, 300);
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].acceleration_percent, 0);
    CHECK_EQ(prefs.profiles[INPUT_MODE_HANDHELD].acceleration_percent, 300);
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].stick_deadzone_percent, 16);
    CHECK_EQ(prefs.profiles[INPUT_MODE_HANDHELD].stick_deadzone_percent, 95);
    load_text(&prefs, "handheld.world_target_radius=4\ndocked.world_target_radius=48\n"
                      "docked.pointer_speed_percent=25\n", &status, &ignored);
    CHECK_EQ(prefs.profiles[INPUT_MODE_HANDHELD].world_target_radius, 4); /* boundaries are kept */
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].world_target_radius, 48);
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].pointer_speed_percent, 25);
    load_text(&prefs, "docked.world_target_radius=-2147483647\n", &status, &ignored);
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].world_target_radius, 4);
    load_text(&prefs, "docked.world_target_radius=2147483647\n", &status, &ignored);
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].world_target_radius, 48);
    load_text(&prefs, "docked.world_target_radius=2147483648\n", &status, &ignored);
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].world_target_radius, 16); /* beyond int: invalid, default kept */
    CHECK_EQ(ignored, 1);
}

static void check_malformed_lines(void) /* rows G7..G12 */
{
    struct preferences prefs;
    enum preferences_status status;
    unsigned ignored;
    char overlong[300] = "show_game_tools=";
    load_text(&prefs, "# comment\r\n\r\nshow_game_tools=true\r\nno equals sign\n=1\ndocked.world_target_radius=12x\n"
                      "docked.world_target_radius=99999999999999999999\nhandheld.ui_swipe_controls=maybe\n"
                      "future_option=7\nshow_game_tools = 0\n", &status, &ignored);
    CHECK_EQ(status, PREFERENCES_OK);
    CHECK(prefs.show_game_tools);                                       /* CRLF accepted */
    CHECK_EQ(ignored, 5);                                               /* no equals, =1, 12x, huge, maybe */
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].world_target_radius, 16); /* bad values keep the default */
    CHECK(prefs.profiles[INPUT_MODE_HANDHELD].ui_swipe_controls);
    load_text(&prefs, "docked.world_target_radius=5\ndocked.world_target_radius=6\n", &status, &ignored);
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].world_target_radius, 6); /* later lines win */
    load_text(&prefs, "show_game_tools=1", &status, &ignored);          /* no final newline */
    CHECK(prefs.show_game_tools);
    memset(overlong + 16, '1', 200);
    overlong[216] = '\0';
    load_text(&prefs, overlong, &status, &ignored);
    CHECK(!prefs.show_game_tools);
    CHECK_EQ(ignored, 1);
}

static void check_unreadable_files(void) /* rows G13..G18 */
{
    struct fake_fs fake = {0};
    struct file_system files = fake_interface(&fake);
    struct preferences prefs;
    static char big[16384 + 64];
    unsigned ignored = 5;
    CHECK_EQ(preferences_load(&prefs, &files, PATH, &ignored), PREFERENCES_MISSING);
    CHECK_EQ(ignored, 0);
    CHECK_EQ(prefs.profiles[0].world_target_radius, 16);
    fake_put_text(&fake, PATH, "");
    CHECK_EQ(preferences_load(&prefs, &files, PATH, &ignored), PREFERENCES_OK);
    fake_put(&fake, PATH, "show_game_tools=1\n\0show_game_tools=0\n", 36);
    prefs.show_game_tools = true;
    CHECK_EQ(preferences_load(&prefs, &files, PATH, &ignored), PREFERENCES_CORRUPT);
    CHECK(!prefs.show_game_tools);                  /* defaults, not the valid first line */
    memset(big, '#', sizeof big);
    fake_put(&fake, PATH, big, 16384);
    CHECK_EQ(preferences_load(&prefs, &files, PATH, &ignored), PREFERENCES_OK);   /* exactly the limit */
    fake_put(&fake, PATH, big, 16384 + 1);
    CHECK_EQ(preferences_load(&prefs, &files, PATH, &ignored), PREFERENCES_CORRUPT);
    fake.fail_read = true;
    CHECK_EQ(preferences_load(&prefs, &files, PATH, &ignored), PREFERENCES_IO_ERROR);
    CHECK_EQ(preferences_load(NULL, &files, PATH, &ignored), PREFERENCES_BAD_ARGUMENT);
    CHECK_EQ(preferences_load(&prefs, NULL, PATH, &ignored), PREFERENCES_BAD_ARGUMENT);
    CHECK_EQ(preferences_load(&prefs, &files, NULL, NULL), PREFERENCES_BAD_ARGUMENT);
    fake_free(&fake);
}

static void check_save_failure_keeps_old_file(void) /* rows G19 G20 */
{
    struct fake_fs fake = {0};
    struct file_system files = fake_interface(&fake);
    struct preferences prefs;
    char before[4096];
    preferences_defaults(&prefs);
    CHECK_EQ(preferences_save(&prefs, &files, PATH), PREFERENCES_OK);
    snprintf(before, sizeof before, "%s", fake_find(&fake, PATH)->data);
    fake.fail_write = true;
    prefs.show_game_tools = true;
    CHECK_EQ(preferences_save(&prefs, &files, PATH), PREFERENCES_IO_ERROR);
    CHECK_EQ(strcmp(fake_find(&fake, PATH)->data, before), 0);
    CHECK_EQ(preferences_save(NULL, &files, PATH), PREFERENCES_BAD_ARGUMENT);
    CHECK_EQ(preferences_save(&prefs, NULL, PATH), PREFERENCES_BAD_ARGUMENT);
    CHECK_EQ(preferences_save(&prefs, &files, NULL), PREFERENCES_BAD_ARGUMENT);
    fake_free(&fake);
}

static void check_save_clamps(void) /* row G21 */
{
    struct fake_fs fake = {0};
    struct file_system files = fake_interface(&fake);
    struct preferences prefs, loaded;
    preferences_defaults(&prefs);
    preferences_profile(&prefs, INPUT_MODE_DOCKED)->world_target_radius = 1000;
    preferences_profile(&prefs, INPUT_MODE_HANDHELD)->world_target_radius = -1;
    preferences_save(&prefs, &files, PATH);
    CHECK(strstr(fake_find(&fake, PATH)->data, "docked.world_target_radius=48\n") != NULL);
    CHECK(strstr(fake_find(&fake, PATH)->data, "handheld.world_target_radius=4\n") != NULL);
    preferences_load(&loaded, &files, PATH, NULL);
    CHECK_EQ(loaded.profiles[INPUT_MODE_DOCKED].world_target_radius, 48);
    CHECK_EQ(prefs.profiles[INPUT_MODE_DOCKED].world_target_radius, 1000); /* caller's copy untouched */
    fake_free(&fake);
}

static void check_hints(void) /* rows G22 G23 */
{
    struct preferences prefs;
    preferences_defaults(&prefs);
    CHECK(preferences_take_hint(&prefs, PREF_HINT_CHEAT_MENU));
    CHECK(!preferences_take_hint(&prefs, PREF_HINT_CHEAT_MENU));
    CHECK(preferences_take_hint(&prefs, PREF_HINT_CHEAT_MENU_HOLD)); /* the qa and hold keys are separate */
    CHECK(!preferences_take_hint(&prefs, PREF_HINT_COUNT));
    CHECK(!preferences_take_hint(&prefs, (enum preference_hint)-1));
    CHECK(!preferences_take_hint(NULL, PREF_HINT_FLOOR_SWIPE));
    CHECK(preferences_hint_shown(NULL, PREF_HINT_FLOOR_SWIPE)); /* no store: do not show, like Java */
}

static void check_backup_option(void) /* row G24 */
{
    CHECK(preferences_parse_backup_option(NULL));
    CHECK(preferences_parse_backup_option(""));
    CHECK(!preferences_parse_backup_option("0"));
    CHECK(!preferences_parse_backup_option("false"));
    CHECK(preferences_parse_backup_option("1"));
    CHECK(preferences_parse_backup_option("true"));
    CHECK(preferences_parse_backup_option("False"));
    CHECK(preferences_parse_backup_option("00"));
}

int main(void)
{
    check_defaults();
    check_round_trip_keeps_profiles_independent();
    check_file_format_is_pinned();
    check_clamping();
    check_malformed_lines();
    check_unreadable_files();
    check_save_failure_keeps_old_file();
    check_save_clamps();
    check_hints();
    check_backup_option();
    return check_finish("preferences");
}
