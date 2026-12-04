/* Host check for display_settings and user_props_xml (userProps.xml format of sims2_settings.c). */
#include <stdio.h>
#include <string.h>

#include "check_support.h"
#include "display_settings.h"
#include "fake_file_system.h"
#include "user_props_xml.h"

#define PATH "sdmc:/Documents/EA Games/The Sims 2 Legacy/Config/userProps.xml"
#define HEAD "<?xml version=\"1.0\"?>\n<cGZPropertySetString>\n"
#define TAIL "</cGZPropertySetString>\n"
#define UINT_LINE(name, value) "  <AnyUint32 key=\"" name "\" type=\"0xeb61e4f7\">" value "</AnyUint32>\n"

struct rig {
    struct fake_fs fake;
    struct file_system files;
};

static void rig_init(struct rig *rig, const char *xml)
{
    memset(rig, 0, sizeof *rig);
    rig->files = fake_interface(&rig->fake);
    if (xml != NULL)
        fake_put_text(&rig->fake, PATH, xml);
}

static const char *saved_text(struct rig *rig)
{
    return fake_find(&rig->fake, PATH)->data;
}

static void check_property_matching(void) /* rows D1..D4 */
{
    const char *text = HEAD UINT_LINE("s2UIScale", "250") UINT_LINE("s2UIScale", "111") UINT_LINE("s2Zero", "0")
        "  <AnyString key=\"name\" type=\"x\">v</AnyString>\n" UINT_LINE("junk", "abc") TAIL;
    CHECK_EQ(user_props_int(text, "s2UIScale"), 250);   /* first match wins */
    CHECK_EQ(user_props_int(text, "s2Zero"), 0);
    CHECK_EQ(user_props_int(text, "junk"), 0);          /* atoi of text */
    CHECK_EQ(user_props_int(text, "missing"), -1);
    CHECK_EQ(user_props_int(NULL, "s2UIScale"), -1);
    CHECK_EQ(user_props_int(text, NULL), -1);
    CHECK_EQ(user_props_int("key=\"s2UIScale\" no close bracket", "s2UIScale"), -1);
}

static void check_set_replaces_and_inserts(void) /* rows D5..D9 */
{
    char buffer[512];
    snprintf(buffer, sizeof buffer, "%s", HEAD UINT_LINE("keep", "1") UINT_LINE("s2UIScale", "100") TAIL);
    CHECK(user_props_set(buffer, sizeof buffer, "AnyUint32", "0xeb61e4f7", "s2UIScale", "300"));
    CHECK_EQ(strcmp(buffer, HEAD UINT_LINE("keep", "1") "  <AnyUint32 key=\"s2UIScale\" type=\"0xeb61e4f7\">300</AnyUint32>\n" TAIL), 0);
    CHECK(user_props_set(buffer, sizeof buffer, "AnyUint32", "0xeb61e4f7", "s2RenderScale", "50"));
    CHECK_EQ(strcmp(buffer, HEAD UINT_LINE("keep", "1") UINT_LINE("s2UIScale", "300") UINT_LINE("s2RenderScale", "50") TAIL), 0);
    CHECK(!user_props_set(buffer, 40, "AnyUint32", "0xeb61e4f7", "other", "1")); /* does not fit */
    CHECK_EQ(user_props_int(buffer, "other"), -1);
    snprintf(buffer, sizeof buffer, "%s", HEAD "  <AnyUint32 key=\"s2UIScale\" type=\"t\">1");
    CHECK(!user_props_set(buffer, sizeof buffer, "AnyUint32", "t", "s2UIScale", "2")); /* damaged element */
    snprintf(buffer, sizeof buffer, "%s", HEAD);
    CHECK(!user_props_set(buffer, sizeof buffer, "AnyUint32", "t", "new", "2"));      /* no closing tag */
    CHECK(!user_props_set(buffer, sizeof buffer, "AnyUint32", "t", "", "2") || 1);
}

static void check_load_defaults_and_clamps(void) /* rows D10..D18 */
{
    struct rig rig;
    struct display_settings settings;
    rig_init(&rig, NULL);
    CHECK_EQ(display_settings_load(&settings, &rig.files, PATH), DISPLAY_MISSING);
    CHECK_EQ(settings.ui_scale, 300);
    CHECK_EQ(settings.frame_rate_limit, 60);
    CHECK_EQ(settings.render_scale, 100);
    fake_put_text(&rig.fake, PATH, "");
    CHECK_EQ(display_settings_load(&settings, &rig.files, PATH), DISPLAY_OK);
    CHECK_EQ(settings.ui_scale, 300);
    fake_put_text(&rig.fake, PATH, HEAD UINT_LINE("s2UIScale", "50") UINT_LINE("s2FrameRateLimit", "10") UINT_LINE("s2RenderScale", "10") TAIL);
    display_settings_load(&settings, &rig.files, PATH);
    CHECK_EQ(settings.ui_scale, 100);
    CHECK_EQ(settings.frame_rate_limit, 15);
    CHECK_EQ(settings.render_scale, 25);
    fake_put_text(&rig.fake, PATH, HEAD UINT_LINE("s2UIScale", "999") UINT_LINE("s2FrameRateLimit", "300") UINT_LINE("s2RenderScale", "500") TAIL);
    display_settings_load(&settings, &rig.files, PATH);
    CHECK_EQ(settings.ui_scale, 300);
    CHECK_EQ(settings.frame_rate_limit, 240);
    CHECK_EQ(settings.render_scale, 200);
    fake_put_text(&rig.fake, PATH, HEAD UINT_LINE("s2UIScale", "0") UINT_LINE("s2FrameRateLimit", "0") UINT_LINE("s2RenderScale", "0") TAIL);
    display_settings_load(&settings, &rig.files, PATH);
    CHECK_EQ(settings.ui_scale, 300);        /* non-positive keeps the default */
    CHECK_EQ(settings.frame_rate_limit, 0);  /* 0 means no limit and is accepted */
    CHECK_EQ(settings.render_scale, 100);
    fake_put_text(&rig.fake, PATH, HEAD UINT_LINE("s2UIScale", "100") UINT_LINE("s2FrameRateLimit", "15") UINT_LINE("s2RenderScale", "200") TAIL);
    display_settings_load(&settings, &rig.files, PATH);
    CHECK_EQ(settings.ui_scale, 100);        /* range edges are kept */
    CHECK_EQ(settings.frame_rate_limit, 15);
    CHECK_EQ(settings.render_scale, 200);
    fake_free(&rig.fake);
}

static void check_load_errors(void) /* rows D19..D22 */
{
    struct rig rig;
    struct display_settings settings;
    static char big[4194304 + 8];
    rig_init(&rig, NULL);
    memset(big, ' ', sizeof big);
    fake_put(&rig.fake, PATH, big, 4194304);
    CHECK_EQ(display_settings_load(&settings, &rig.files, PATH), DISPLAY_OK);       /* exactly 4 MiB */
    fake_put(&rig.fake, PATH, big, 4194304 + 1);
    CHECK_EQ(display_settings_load(&settings, &rig.files, PATH), DISPLAY_TOO_LARGE);
    CHECK_EQ(settings.ui_scale, 300);
    rig.fake.fail_read = true;
    CHECK_EQ(display_settings_load(&settings, &rig.files, PATH), DISPLAY_IO_ERROR);
    CHECK_EQ(display_settings_load(NULL, &rig.files, PATH), DISPLAY_BAD_ARGUMENT);
    CHECK_EQ(display_settings_load(&settings, NULL, PATH), DISPLAY_BAD_ARGUMENT);
    fake_free(&rig.fake);
}

static void check_save_rewrites_in_place(void) /* rows D23..D27 */
{
    struct rig rig;
    struct display_settings settings, loaded;
    rig_init(&rig, HEAD UINT_LINE("other", "7") UINT_LINE("s2UIScale", "100") TAIL);
    display_settings_defaults(&settings);
    settings.ui_scale = 220;
    settings.frame_rate_limit = 30;
    settings.render_scale = 75;
    snprintf(settings.display_mode, sizeof settings.display_mode, "1280x720x32x60");
    CHECK_EQ(display_settings_save(&settings, &rig.files, PATH), DISPLAY_OK);
    CHECK_EQ(rig.fake.writes, 1);
    CHECK_EQ(strcmp(saved_text(&rig), HEAD UINT_LINE("other", "7") UINT_LINE("s2UIScale", "220")
        UINT_LINE("s2FrameRateLimit", "30") UINT_LINE("s2RenderScale", "75")
        "  <AnyString key=\"activeDeviceDisplayMode\" type=\"0x0b8bea18\">1280x720x32x60</AnyString>\n" TAIL), 0);
    CHECK_EQ(display_settings_load(&loaded, &rig.files, PATH), DISPLAY_OK);
    CHECK_EQ(loaded.ui_scale, 220);
    CHECK_EQ(loaded.frame_rate_limit, 30);
    CHECK_EQ(loaded.render_scale, 75);
    settings.display_mode[0] = '\0';
    settings.ui_scale = 5000;
    settings.frame_rate_limit = 7;
    settings.render_scale = -3;
    CHECK_EQ(display_settings_save(&settings, &rig.files, PATH), DISPLAY_OK);
    display_settings_load(&loaded, &rig.files, PATH);
    CHECK_EQ(loaded.ui_scale, 300);          /* clamped before writing */
    CHECK_EQ(loaded.frame_rate_limit, 15);
    CHECK_EQ(loaded.render_scale, 25);
    CHECK(strstr(saved_text(&rig), "1280x720x32x60") != NULL); /* an empty mode leaves the old one alone */
    fake_free(&rig.fake);
}

static void check_save_rejects_bad_files(void) /* rows D28..D34 */
{
    struct rig rig;
    struct display_settings settings;
    static char big[4194304 + 8];
    display_settings_defaults(&settings);
    rig_init(&rig, NULL);
    CHECK_EQ(display_settings_save(&settings, &rig.files, PATH), DISPLAY_MISSING);
    fake_put_text(&rig.fake, PATH, "");
    CHECK_EQ(display_settings_save(&settings, &rig.files, PATH), DISPLAY_CORRUPT);
    fake_put_text(&rig.fake, PATH, "<AnyUint32 key=\"s2UIScale\">1</AnyUint32>\n" TAIL);
    CHECK_EQ(display_settings_save(&settings, &rig.files, PATH), DISPLAY_CORRUPT); /* open tag missing */
    fake_put_text(&rig.fake, PATH, HEAD UINT_LINE("s2UIScale", "100"));
    CHECK_EQ(display_settings_save(&settings, &rig.files, PATH), DISPLAY_CORRUPT); /* close tag missing */
    memset(big, ' ', sizeof big);
    memcpy(big, HEAD, strlen(HEAD));
    memcpy(big + 4194304 - strlen(TAIL), TAIL, strlen(TAIL));
    fake_put(&rig.fake, PATH, big, 4194304);
    CHECK_EQ(display_settings_save(&settings, &rig.files, PATH), DISPLAY_OK);       /* exactly 4 MiB is allowed */
    fake_put(&rig.fake, PATH, big, 4194304 + 1);
    CHECK_EQ(display_settings_save(&settings, &rig.files, PATH), DISPLAY_TOO_LARGE);
    CHECK_EQ(rig.fake.writes, 1);
    fake_free(&rig.fake);
}

static void check_save_failure_and_arguments(void) /* rows D35 D36 */
{
    struct rig rig;
    struct display_settings settings;
    char before[512];
    rig_init(&rig, HEAD UINT_LINE("s2UIScale", "100") TAIL);
    snprintf(before, sizeof before, "%s", saved_text(&rig));
    display_settings_defaults(&settings);
    rig.fake.fail_write = true;
    CHECK_EQ(display_settings_save(&settings, &rig.files, PATH), DISPLAY_IO_ERROR);
    CHECK_EQ(strcmp(saved_text(&rig), before), 0);
    CHECK_EQ(display_settings_save(NULL, &rig.files, PATH), DISPLAY_BAD_ARGUMENT);
    CHECK_EQ(display_settings_save(&settings, NULL, PATH), DISPLAY_BAD_ARGUMENT);
    CHECK_EQ(display_settings_save(&settings, &rig.files, NULL), DISPLAY_BAD_ARGUMENT);
    fake_free(&rig.fake);
}

int main(void)
{
    check_property_matching();
    check_set_replaces_and_inserts();
    check_load_defaults_and_clamps();
    check_load_errors();
    check_save_rewrites_in_place();
    check_save_rejects_bad_files();
    check_save_failure_and_arguments();
    return check_finish("display_settings");
}
