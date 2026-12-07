/* Host check for cursor_visibility: when the original cursor should be drawn. A finger hides it; the left stick
 * outside the dead zone, a new A or X press or the USB mouse shows it; the keyboard changes nothing. */
#include <string.h>

#include "check_support.h"
#include "cursor_visibility.h"
#include "desktop_input.h"

#define DEADZONE 0.15f

static struct input_frame idle_frame(void)
{
    struct input_frame frame;
    memset(&frame, 0, sizeof frame);
    frame.mode = INPUT_MODE_HANDHELD;
    return frame;
}

static void it_starts_hidden_until_something_points(void)
{
    struct cursor_visibility visibility;
    struct input_frame frame = idle_frame();
    cursor_visibility_init(&visibility);
    CHECK(!cursor_visibility_shown(&visibility));
    cursor_visibility_observe(&visibility, &frame, 0, DEADZONE);
    CHECK(!cursor_visibility_shown(&visibility));
}

static void the_left_stick_outside_the_dead_zone_shows_it(void)
{
    struct cursor_visibility visibility;
    struct input_frame frame = idle_frame();
    cursor_visibility_init(&visibility);
    frame.left_stick.x = 0.1f; /* inside the dead zone */
    cursor_visibility_observe(&visibility, &frame, 0, DEADZONE);
    CHECK(!cursor_visibility_shown(&visibility));
    frame.left_stick.x = 0.5f;
    cursor_visibility_observe(&visibility, &frame, 0, DEADZONE);
    CHECK(cursor_visibility_shown(&visibility));
    frame.left_stick.x = 0.0f; /* letting go keeps it shown */
    cursor_visibility_observe(&visibility, &frame, 0, DEADZONE);
    CHECK(cursor_visibility_shown(&visibility));
}

static void the_right_stick_and_the_triggers_do_not_show_it(void)
{
    struct cursor_visibility visibility;
    struct input_frame frame = idle_frame();
    cursor_visibility_init(&visibility);
    frame.right_stick.x = 1.0f;
    frame.button_mask = INPUT_BUTTON_L | INPUT_BUTTON_R | INPUT_BUTTON_ZL | INPUT_BUTTON_ZR | INPUT_BUTTON_STICK_LEFT;
    cursor_visibility_observe(&visibility, &frame, 0, DEADZONE);
    CHECK(!cursor_visibility_shown(&visibility));
}

static void a_new_a_or_x_press_shows_it_but_a_held_one_does_not_keep_forcing_it(void)
{
    struct cursor_visibility visibility;
    struct input_frame frame = idle_frame();
    struct input_frame touching = idle_frame();
    cursor_visibility_init(&visibility);
    frame.button_mask = INPUT_BUTTON_A;
    cursor_visibility_observe(&visibility, &frame, 0, DEADZONE);
    CHECK(cursor_visibility_shown(&visibility));
    touching.touch_count = 1;
    cursor_visibility_observe(&visibility, &touching, 0, DEADZONE);
    CHECK(!cursor_visibility_shown(&visibility));
    cursor_visibility_observe(&visibility, &frame, 0, DEADZONE); /* A pressed again after releasing in between */
    CHECK(cursor_visibility_shown(&visibility));
    cursor_visibility_observe(&visibility, &touching, 0, DEADZONE);
    touching.button_mask = INPUT_BUTTON_X;
    cursor_visibility_observe(&visibility, &touching, 0, DEADZONE); /* a finger is down: the finger wins */
    CHECK(!cursor_visibility_shown(&visibility));
}

static void a_finger_hides_it_and_it_stays_hidden_after_the_finger_lifts(void)
{
    struct cursor_visibility visibility;
    struct input_frame frame = idle_frame();
    cursor_visibility_init(&visibility);
    frame.left_stick.y = -1.0f;
    cursor_visibility_observe(&visibility, &frame, 0, DEADZONE);
    CHECK(cursor_visibility_shown(&visibility));
    frame.touch_count = 1;
    cursor_visibility_observe(&visibility, &frame, 0, DEADZONE);
    CHECK(!cursor_visibility_shown(&visibility));
    frame.touch_count = 0;
    frame.left_stick.y = 0.0f;
    cursor_visibility_observe(&visibility, &frame, 0, DEADZONE);
    CHECK(!cursor_visibility_shown(&visibility));
}

static void the_mouse_shows_it_and_the_keyboard_does_not(void)
{
    struct cursor_visibility visibility;
    struct input_frame frame = idle_frame();
    cursor_visibility_init(&visibility);
    cursor_visibility_observe(&visibility, &frame, DESKTOP_SOURCE_KEYBOARD, DEADZONE);
    CHECK(!cursor_visibility_shown(&visibility));
    cursor_visibility_observe(&visibility, &frame, DESKTOP_SOURCE_MOUSE, DEADZONE);
    CHECK(cursor_visibility_shown(&visibility));
}

static void the_mouse_beats_a_finger_in_the_same_tick(void)
{
    struct cursor_visibility visibility;
    struct input_frame frame = idle_frame();
    cursor_visibility_init(&visibility);
    frame.touch_count = 1;
    cursor_visibility_observe(&visibility, &frame, DESKTOP_SOURCE_MOUSE, DEADZONE);
    CHECK(cursor_visibility_shown(&visibility)); /* someone moved a real mouse: show it */
}

static void garbage_values_do_not_show_it(void)
{
    struct cursor_visibility visibility;
    struct input_frame frame = idle_frame();
    cursor_visibility_init(&visibility);
    frame.left_stick.x = 1.0f / 0.0f;
    cursor_visibility_observe(&visibility, &frame, 0, DEADZONE);
    CHECK(!cursor_visibility_shown(&visibility));
    cursor_visibility_observe(&visibility, NULL, 0, DEADZONE);
    CHECK(!cursor_visibility_shown(&visibility));
}

int main(void)
{
    it_starts_hidden_until_something_points();
    the_left_stick_outside_the_dead_zone_shows_it();
    the_right_stick_and_the_triggers_do_not_show_it();
    a_new_a_or_x_press_shows_it_but_a_held_one_does_not_keep_forcing_it();
    a_finger_hides_it_and_it_stays_hidden_after_the_finger_lifts();
    the_mouse_shows_it_and_the_keyboard_does_not();
    the_mouse_beats_a_finger_in_the_same_tick();
    garbage_values_do_not_show_it();
    return check_finish("cursor_visibility");
}
