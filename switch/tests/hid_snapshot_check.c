/* Host check for hid_snapshot_to_frame and view_fit: mapping, scaling, 0/1/many touches, limits. */
#include <math.h>
#include <string.h>

#include "check_support.h"
#include "hid_snapshot.h"
#include "view_fit.h"

/* libnx HidMouseButton and HidKeyboardModifier bit positions, spelled out here because the host test
 * cannot include libnx (hid_libnx.c asserts them against the real header at compile time). */
#define HID_MOUSE_LEFT_BIT 1u
#define HID_MOUSE_RIGHT_BIT 2u
#define HID_MODIFIER_CONTROL_BIT 1ull

static struct hid_snapshot empty_snapshot(void)
{
    struct hid_snapshot snapshot;
    memset(&snapshot, 0, sizeof snapshot);
    return snapshot;
}

static void check_buttons_pass_through_low_bits(void)
{
    struct hid_snapshot snapshot = empty_snapshot();
    struct input_frame frame;
    snapshot.button_bits = INPUT_BUTTON_A | INPUT_BUTTON_ZR | INPUT_BUTTON_DPAD_DOWN | (1ull << 20);
    CHECK_EQ(hid_snapshot_to_frame(&snapshot, 42, INPUT_MODE_HANDHELD, &frame), INPUT_FRAME_OK);
    CHECK_EQ(frame.button_mask, INPUT_BUTTON_A | INPUT_BUTTON_ZR | INPUT_BUTTON_DPAD_DOWN);
    CHECK_EQ(frame.timestamp_ms, 42);
}

static void check_stick_scaling_and_clamp(void)
{
    struct hid_snapshot snapshot = empty_snapshot();
    struct input_frame frame;
    snapshot.left_x = HID_STICK_MAX;
    snapshot.left_y = -HID_STICK_MAX;
    snapshot.right_x = -40000; /* beyond the nominal range: clamped */
    snapshot.right_y = 16384;
    CHECK_EQ(hid_snapshot_to_frame(&snapshot, 0, INPUT_MODE_DOCKED, &frame), INPUT_FRAME_OK);
    CHECK_NEAR(frame.left_stick.x, 1.0, 1e-6);
    CHECK_NEAR(frame.left_stick.y, -1.0, 1e-6);
    CHECK_NEAR(frame.right_stick.x, -1.0, 1e-6);
    CHECK_NEAR(frame.right_stick.y, 0.5, 1e-3);
}

static void check_touch_zero_one_many(void)
{
    struct hid_snapshot snapshot = empty_snapshot();
    struct input_frame frame;
    CHECK_EQ(hid_snapshot_to_frame(&snapshot, 0, INPUT_MODE_HANDHELD, &frame), INPUT_FRAME_OK);
    CHECK_EQ(frame.touch_count, 0);
    snapshot.touch_count = 1;
    snapshot.touches[0] = (struct hid_raw_touch){5, 640, 360};
    CHECK_EQ(hid_snapshot_to_frame(&snapshot, 0, INPUT_MODE_HANDHELD, &frame), INPUT_FRAME_OK);
    CHECK_EQ(frame.touch_count, 1);
    CHECK_NEAR(frame.touches[0].x, 640.0, 0.0);
    snapshot.touch_count = HID_SNAPSHOT_MAX_TOUCHES;
    for (uint32_t index = 0; index < HID_SNAPSHOT_MAX_TOUCHES; ++index)
        snapshot.touches[index] = (struct hid_raw_touch){index + 1, index, index};
    CHECK_EQ(hid_snapshot_to_frame(&snapshot, 0, INPUT_MODE_HANDHELD, &frame), INPUT_FRAME_OK);
    CHECK_EQ(frame.touch_count, INPUT_FRAME_MAX_TOUCH_POINTS);
}

static void check_duplicate_finger_ids_are_skipped(void)
{
    struct hid_snapshot snapshot = empty_snapshot();
    struct input_frame frame;
    snapshot.touch_count = 3;
    snapshot.touches[0] = (struct hid_raw_touch){1, 10, 10};
    snapshot.touches[1] = (struct hid_raw_touch){1, 99, 99};
    snapshot.touches[2] = (struct hid_raw_touch){2, 20, 20};
    CHECK_EQ(hid_snapshot_to_frame(&snapshot, 0, INPUT_MODE_HANDHELD, &frame), INPUT_FRAME_OK);
    CHECK_EQ(frame.touch_count, 2);
    CHECK_NEAR(frame.touches[0].x, 10.0, 0.0);
}

static void check_docked_ignores_touch_and_bad_mode_fails(void)
{
    struct hid_snapshot snapshot = empty_snapshot();
    struct input_frame frame;
    snapshot.touch_count = 1;
    snapshot.touches[0] = (struct hid_raw_touch){1, 10, 10};
    CHECK_EQ(hid_snapshot_to_frame(&snapshot, 0, INPUT_MODE_DOCKED, &frame), INPUT_FRAME_OK);
    CHECK_EQ(frame.touch_count, 0);
    CHECK_EQ(frame.mode, INPUT_MODE_DOCKED);
    CHECK_EQ(hid_snapshot_to_frame(&snapshot, 0, (enum input_mode)7, &frame), INPUT_FRAME_BAD_MODE);
    snapshot.touch_count = 99; /* a count beyond the array must not read past it */
    CHECK_EQ(hid_snapshot_to_frame(&snapshot, 0, INPUT_MODE_HANDHELD, &frame), INPUT_FRAME_OK);
    CHECK(frame.touch_count <= INPUT_FRAME_MAX_TOUCH_POINTS);
}

static void check_view_fit_same_aspect(void)
{
    struct view_fit fit = {1280, 720, 1280.0f, 720.0f};
    int gx, gy;
    CHECK(view_fit_to_game(&fit, 0.5f, 0.5f, &gx, &gy));
    CHECK_EQ(gx, 640);
    CHECK_EQ(gy, 360);
    CHECK(view_fit_to_game(&fit, 1.0f, 1.0f, &gx, &gy) == false);
    CHECK_EQ(gx, 1279);
    CHECK_EQ(gy, 719);
}

static void check_view_fit_letterbox(void)
{
    struct view_fit fit = {640, 480, 1280.0f, 720.0f}; /* scale 1.5, 160 px bars left and right */
    int gx, gy;
    CHECK(view_fit_to_game(&fit, 0.0f, 0.5f, &gx, &gy) == false);
    CHECK_EQ(gx, 0);
    CHECK(view_fit_to_game(&fit, 0.5f, 0.5f, &gx, &gy));
    CHECK_EQ(gx, 320);
    CHECK_EQ(gy, 240);
}

static void check_view_fit_invalid_input(void)
{
    struct view_fit fit = {1280, 720, 1280.0f, 720.0f};
    struct view_fit zero = {0, 0, 1280.0f, 720.0f};
    int gx = 5, gy = 5;
    CHECK(view_fit_to_game(&fit, NAN, 0.5f, &gx, &gy) == false);
    CHECK_EQ(gx, -1);
    CHECK_EQ(gy, -1);
    CHECK(view_fit_to_game(&zero, 0.5f, 0.5f, &gx, &gy) == false);
    CHECK_EQ(gx, -1);
}

/* ---- desktop devices: hid_desktop_to_frame ---- */

static struct hid_raw_mouse mouse_sample(uint64_t sampling, int dx, int dy, int wheel, uint32_t buttons)
{
    return (struct hid_raw_mouse){sampling, dx, dy, wheel, buttons, HID_MOUSE_ATTRIBUTE_CONNECTED};
}

static struct hid_desktop_snapshot mouse_snapshot(uint32_t count, const struct hid_raw_mouse *newest_first)
{
    struct hid_desktop_snapshot snapshot;
    memset(&snapshot, 0, sizeof snapshot);
    snapshot.mouse_count = count;
    for (uint32_t index = 0; index < count && index < HID_MOUSE_MAX_SAMPLES; ++index)
        snapshot.mouse[index] = newest_first[index];
    return snapshot;
}

static void check_nothing_connected_gives_an_empty_frame(void)
{
    struct hid_desktop_snapshot snapshot;
    struct hid_desktop_tracker tracker = {0};
    struct desktop_frame frame;
    memset(&snapshot, 0, sizeof snapshot);
    memset(&frame, 0xAB, sizeof frame);
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK(!frame.mouse_connected);
    CHECK(!frame.keyboard_connected);
    CHECK_EQ(frame.mouse_dx, 0);
    CHECK_EQ(frame.mouse_dy, 0);
    CHECK_NEAR(frame.wheel_detents, 0.0, 0.0);
    CHECK_EQ(frame.mouse_buttons, 0);
    CHECK_EQ(frame.modifiers, 0);
    for (int word = 0; word < DESKTOP_KEY_WORDS; ++word)
        CHECK_EQ(frame.key_bits[word], 0);
}

static void check_keyboard_state_is_copied_and_modifiers_are_reduced(void)
{
    struct hid_desktop_snapshot snapshot;
    struct hid_desktop_tracker tracker = {0};
    struct desktop_frame frame;
    memset(&snapshot, 0, sizeof snapshot);
    snapshot.keyboard_present = true;
    snapshot.keyboard.modifiers = HID_MODIFIER_CONTROL_BIT | (1ull << 8) | (1ull << 40); /* Control, CapsLock, junk */
    snapshot.keyboard.keys[0] = 1ull << 4;
    snapshot.keyboard.keys[1] = 1ull << 63;
    snapshot.keyboard.keys[2] = 0x8000000000000001ull;
    snapshot.keyboard.keys[3] = 1ull << 63;
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK(frame.keyboard_connected);
    CHECK_EQ(frame.modifiers, DESKTOP_MODIFIER_CONTROL);
    CHECK_EQ(frame.key_bits[0], 1ull << 4);
    CHECK(frame.key_bits[1] == 1ull << 63);
    CHECK(frame.key_bits[2] == 0x8000000000000001ull);
    CHECK(frame.key_bits[3] == 1ull << 63); /* usage 255 */
}

static void check_keyboard_bits_without_a_readable_state_are_ignored(void)
{
    struct hid_desktop_snapshot snapshot;
    struct hid_desktop_tracker tracker = {0};
    struct desktop_frame frame;
    memset(&snapshot, 0, sizeof snapshot);
    snapshot.keyboard.keys[0] = 0xFF;
    snapshot.keyboard.modifiers = 0xF;
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK(!frame.keyboard_connected);
    CHECK_EQ(frame.key_bits[0], 0);
    CHECK_EQ(frame.modifiers, 0);
}

static void check_first_mouse_read_is_a_baseline_without_motion(void)
{
    struct hid_raw_mouse samples[] = {mouse_sample(100, 7, 8, 2, HID_MOUSE_LEFT_BIT)};
    struct hid_desktop_snapshot snapshot = mouse_snapshot(1, samples);
    struct hid_desktop_tracker tracker = {0};
    struct desktop_frame frame;
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK(frame.mouse_connected);
    CHECK_EQ(frame.mouse_buttons, DESKTOP_MOUSE_LEFT);
    CHECK_EQ(frame.mouse_dx, 0);
    CHECK_EQ(frame.mouse_dy, 0);
    CHECK_NEAR(frame.wheel_detents, 0.0, 0.0);
    CHECK(tracker.primed);
    CHECK_EQ(tracker.last_sampling_number, 100);
}

static void check_a_newer_sample_counts_once_and_a_repeated_read_counts_not_at_all(void)
{
    struct hid_raw_mouse first[] = {mouse_sample(100, 0, 0, 0, 0)};
    struct hid_raw_mouse next[] = {mouse_sample(101, 5, -6, -1, 0), mouse_sample(100, 0, 0, 0, 0)};
    struct hid_desktop_snapshot snapshot = mouse_snapshot(1, first);
    struct hid_desktop_tracker tracker = {0};
    struct desktop_frame frame;
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    snapshot = mouse_snapshot(2, next);
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK_EQ(frame.mouse_dx, 5);
    CHECK_EQ(frame.mouse_dy, -6);
    CHECK_NEAR(frame.wheel_detents, -1.0, 0.0);
    hid_desktop_to_frame(&tracker, &snapshot, &frame); /* the same samples again */
    CHECK_EQ(frame.mouse_dx, 0);
    CHECK_EQ(frame.mouse_dy, 0);
    CHECK_NEAR(frame.wheel_detents, 0.0, 0.0);
    CHECK(frame.mouse_connected);
}

static void check_every_sample_since_the_last_tick_is_summed(void)
{
    struct hid_raw_mouse samples[] = {mouse_sample(12, 3, 1, 1, 0), mouse_sample(11, 4, 2, 0, 0),
                                      mouse_sample(10, 5, 3, 2, 0), mouse_sample(9, 100, 100, 100, 0)};
    struct hid_desktop_snapshot snapshot = mouse_snapshot(4, samples);
    struct hid_desktop_tracker tracker = {true, 9}; /* sample 9 was used by the previous tick */
    struct desktop_frame frame;
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK_EQ(frame.mouse_dx, 12);
    CHECK_EQ(frame.mouse_dy, 6);
    CHECK_NEAR(frame.wheel_detents, 3.0, 0.0);
    CHECK_EQ(tracker.last_sampling_number, 12);
    tracker = (struct hid_desktop_tracker){true, 10};
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK_EQ(frame.mouse_dx, 7); /* only 11 and 12 are newer than 10 */
}

static void check_buttons_come_from_the_newest_sample_and_extra_buttons_are_dropped(void)
{
    struct hid_raw_mouse samples[] = {mouse_sample(5, 0, 0, 0, HID_MOUSE_RIGHT_BIT | (1u << 3) | (1u << 4)),
                                      mouse_sample(4, 0, 0, 0, HID_MOUSE_LEFT_BIT)};
    struct hid_desktop_snapshot snapshot = mouse_snapshot(2, samples);
    struct hid_desktop_tracker tracker = {true, 4};
    struct desktop_frame frame;
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK_EQ(frame.mouse_buttons, DESKTOP_MOUSE_RIGHT);
}

static void check_a_disconnected_newest_sample_resets_the_baseline(void)
{
    struct hid_raw_mouse gone[] = {{50, 9, 9, 9, HID_MOUSE_LEFT_BIT, 0}};
    struct hid_raw_mouse back[] = {mouse_sample(60, 4, 4, 4, 0), mouse_sample(59, 4, 4, 4, 0)};
    struct hid_desktop_snapshot snapshot = mouse_snapshot(1, gone);
    struct hid_desktop_tracker tracker = {true, 49};
    struct desktop_frame frame;
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK(!frame.mouse_connected);
    CHECK_EQ(frame.mouse_dx, 0);
    CHECK(!tracker.primed);
    snapshot = mouse_snapshot(2, back);
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK(frame.mouse_connected);
    CHECK_EQ(frame.mouse_dx, 0); /* baseline again, not 8 pixels of old motion */
    CHECK(tracker.primed);
}

static void check_no_mouse_samples_means_not_connected(void)
{
    struct hid_desktop_snapshot snapshot = mouse_snapshot(0, NULL);
    struct hid_desktop_tracker tracker = {true, 5};
    struct desktop_frame frame;
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK(!frame.mouse_connected);
    CHECK(!tracker.primed);
}

static void check_a_sampling_number_that_moves_backwards_is_a_new_baseline(void)
{
    struct hid_raw_mouse samples[] = {mouse_sample(3, 20, 20, 5, 0), mouse_sample(2, 20, 20, 5, 0)};
    struct hid_desktop_snapshot snapshot = mouse_snapshot(2, samples);
    struct hid_desktop_tracker tracker = {true, 5000};
    struct desktop_frame frame;
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK_EQ(frame.mouse_dx, 0);
    CHECK_NEAR(frame.wheel_detents, 0.0, 0.0);
    CHECK_EQ(tracker.last_sampling_number, 3);
}

static void check_mouse_count_beyond_the_array_is_clamped_and_sums_saturate(void)
{
    struct hid_desktop_snapshot snapshot;
    struct hid_desktop_tracker tracker = {true, 0};
    struct desktop_frame frame;
    memset(&snapshot, 0, sizeof snapshot);
    snapshot.mouse_count = 99; /* must not read past mouse[] */
    for (uint32_t index = 0; index < HID_MOUSE_MAX_SAMPLES; ++index)
        snapshot.mouse[index] = mouse_sample(100 - index, INT32_MAX, INT32_MIN, 0, 0);
    hid_desktop_to_frame(&tracker, &snapshot, &frame);
    CHECK_EQ(frame.mouse_dx, INT32_MAX);
    CHECK_EQ(frame.mouse_dy, INT32_MIN);
}

int main(void)
{
    check_buttons_pass_through_low_bits();
    check_stick_scaling_and_clamp();
    check_touch_zero_one_many();
    check_duplicate_finger_ids_are_skipped();
    check_docked_ignores_touch_and_bad_mode_fails();
    check_view_fit_same_aspect();
    check_view_fit_letterbox();
    check_view_fit_invalid_input();
    check_nothing_connected_gives_an_empty_frame();
    check_keyboard_state_is_copied_and_modifiers_are_reduced();
    check_keyboard_bits_without_a_readable_state_are_ignored();
    check_first_mouse_read_is_a_baseline_without_motion();
    check_a_newer_sample_counts_once_and_a_repeated_read_counts_not_at_all();
    check_every_sample_since_the_last_tick_is_summed();
    check_buttons_come_from_the_newest_sample_and_extra_buttons_are_dropped();
    check_a_disconnected_newest_sample_resets_the_baseline();
    check_no_mouse_samples_means_not_connected();
    check_a_sampling_number_that_moves_backwards_is_a_new_baseline();
    check_mouse_count_beyond_the_array_is_clamped_and_sums_saturate();
    return check_finish("hid_snapshot");
}
