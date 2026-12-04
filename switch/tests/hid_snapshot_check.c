/* Host check for hid_snapshot_to_frame and view_fit: mapping, scaling, 0/1/many touches, limits. */
#include <math.h>
#include <string.h>

#include "check_support.h"
#include "hid_snapshot.h"
#include "view_fit.h"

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
    return check_finish("hid_snapshot");
}
