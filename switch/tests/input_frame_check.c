/* Host check for switch/app/input_frame: 0, 1 and many touch points, limits, validation. */
#include <math.h>

#include "check_support.h"
#include "input_frame.h"

static void check_clear_is_empty(void)
{
    struct input_frame frame;
    frame.touch_count = 99;
    frame.button_mask = 0xFFFFu;
    input_frame_clear(&frame, 1234);
    CHECK_EQ(frame.timestamp_ms, 1234);
    CHECK_EQ(frame.touch_count, 0);
    CHECK_EQ(frame.button_mask, 0);
    CHECK_EQ(frame.mode, INPUT_MODE_HANDHELD);
    CHECK_NEAR(frame.left_stick.x, 0.0, 0.0);
    CHECK_NEAR(frame.right_stick.y, 0.0, 0.0);
    CHECK_EQ(input_frame_validate(&frame), INPUT_FRAME_OK);
}

static void check_zero_one_many_touches(void)
{
    struct input_frame frame;
    input_frame_clear(&frame, 0);
    CHECK_EQ(input_frame_add_touch(&frame, 7, 10.5f, 20.5f), INPUT_FRAME_OK);
    CHECK_EQ(frame.touch_count, 1);
    CHECK_EQ(frame.touches[0].id, 7);
    CHECK_NEAR(frame.touches[0].x, 10.5, 0.0);
    for (uint32_t id = 8; id < 8 + INPUT_FRAME_MAX_TOUCH_POINTS - 1; ++id)
        CHECK_EQ(input_frame_add_touch(&frame, id, 1.0f, 2.0f), INPUT_FRAME_OK);
    CHECK_EQ(frame.touch_count, INPUT_FRAME_MAX_TOUCH_POINTS);
    CHECK_EQ(input_frame_validate(&frame), INPUT_FRAME_OK);
}

static void check_eleventh_touch_is_rejected(void)
{
    struct input_frame frame;
    input_frame_clear(&frame, 0);
    for (uint32_t id = 0; id < INPUT_FRAME_MAX_TOUCH_POINTS; ++id)
        input_frame_add_touch(&frame, id, 0.0f, 0.0f);
    CHECK_EQ(input_frame_add_touch(&frame, 50, 5.0f, 5.0f), INPUT_FRAME_FULL);
    CHECK_EQ(frame.touch_count, INPUT_FRAME_MAX_TOUCH_POINTS);
}

static void check_duplicate_and_bad_values(void)
{
    struct input_frame frame;
    input_frame_clear(&frame, 0);
    input_frame_add_touch(&frame, 3, 1.0f, 1.0f);
    CHECK_EQ(input_frame_add_touch(&frame, 3, 2.0f, 2.0f), INPUT_FRAME_DUPLICATE_ID);
    CHECK_EQ(input_frame_add_touch(&frame, 4, NAN, 2.0f), INPUT_FRAME_BAD_VALUE);
    CHECK_EQ(input_frame_add_touch(&frame, 4, 1.0f, INFINITY), INPUT_FRAME_BAD_VALUE);
    CHECK_EQ(frame.touch_count, 1);
    CHECK_EQ(input_frame_add_touch(NULL, 4, 1.0f, 1.0f), INPUT_FRAME_BAD_VALUE);
}

static void check_validate_rejects_corrupt_frames(void)
{
    struct input_frame frame;
    input_frame_clear(&frame, 0);
    frame.left_stick.x = 1.0f;
    CHECK_EQ(input_frame_validate(&frame), INPUT_FRAME_OK);
    frame.left_stick.x = 1.0001f;
    CHECK_EQ(input_frame_validate(&frame), INPUT_FRAME_BAD_VALUE);
    frame.left_stick.x = 0.0f;
    frame.right_stick.y = -1.0001f;
    CHECK_EQ(input_frame_validate(&frame), INPUT_FRAME_BAD_VALUE);
    frame.right_stick.y = 0.0f;
    frame.mode = (enum input_mode)7;
    CHECK_EQ(input_frame_validate(&frame), INPUT_FRAME_BAD_MODE);
    frame.mode = INPUT_MODE_DOCKED;
    frame.touch_count = INPUT_FRAME_MAX_TOUCH_POINTS + 1;
    CHECK_EQ(input_frame_validate(&frame), INPUT_FRAME_FULL);
    CHECK_EQ(input_frame_validate(NULL), INPUT_FRAME_BAD_VALUE);
}

static void check_button_mask(void)
{
    struct input_frame frame;
    input_frame_clear(&frame, 0);
    frame.button_mask = INPUT_BUTTON_A | INPUT_BUTTON_ZR;
    CHECK(input_frame_button_down(&frame, INPUT_BUTTON_A));
    CHECK(input_frame_button_down(&frame, INPUT_BUTTON_ZR));
    CHECK(!input_frame_button_down(&frame, INPUT_BUTTON_B));
    CHECK_EQ(INPUT_BUTTON_STICK_LEFT, 16);
    CHECK_EQ(INPUT_BUTTON_ZL, 256);
    CHECK_EQ(INPUT_BUTTON_PLUS, 1024);
}

int main(void)
{
    check_clear_is_empty();
    check_zero_one_many_touches();
    check_eleventh_touch_is_rejected();
    check_duplicate_and_bad_values();
    check_validate_rejects_corrupt_frames();
    check_button_mask();
    return check_finish("input_frame");
}
