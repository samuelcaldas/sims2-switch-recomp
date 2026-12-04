/* input_frame helpers: pure C, no libnx, no globals. See input_frame.h for the contract. */
#include "input_frame.h"

#include <math.h>
#include <string.h>

static bool is_finite_pair(float x, float y)
{
    return isfinite(x) && isfinite(y);
}

static bool stick_in_range(struct stick_vector stick)
{
    return is_finite_pair(stick.x, stick.y) && fabsf(stick.x) <= 1.0f && fabsf(stick.y) <= 1.0f;
}

static bool has_touch_id(const struct input_frame *frame, uint32_t id)
{
    for (uint32_t index = 0; index < frame->touch_count; ++index)
        if (frame->touches[index].id == id)
            return true;
    return false;
}

void input_frame_clear(struct input_frame *frame, uint64_t timestamp_ms)
{
    if (frame == NULL)
        return;
    memset(frame, 0, sizeof *frame);
    frame->timestamp_ms = timestamp_ms;
    frame->mode = INPUT_MODE_HANDHELD;
}

enum input_frame_status input_frame_add_touch(struct input_frame *frame, uint32_t id, float x,
                                              float y)
{
    if (frame == NULL || !is_finite_pair(x, y))
        return INPUT_FRAME_BAD_VALUE;
    if (frame->touch_count >= INPUT_FRAME_MAX_TOUCH_POINTS)
        return INPUT_FRAME_FULL;
    if (has_touch_id(frame, id))
        return INPUT_FRAME_DUPLICATE_ID;
    frame->touches[frame->touch_count++] = (struct touch_point){id, x, y};
    return INPUT_FRAME_OK;
}

static enum input_frame_status validate_touches(const struct input_frame *frame)
{
    for (uint32_t index = 0; index < frame->touch_count; ++index) {
        struct touch_point point = frame->touches[index];
        if (!is_finite_pair(point.x, point.y))
            return INPUT_FRAME_BAD_VALUE;
        for (uint32_t other = 0; other < index; ++other)
            if (frame->touches[other].id == point.id)
                return INPUT_FRAME_DUPLICATE_ID;
    }
    return INPUT_FRAME_OK;
}

enum input_frame_status input_frame_validate(const struct input_frame *frame)
{
    if (frame == NULL)
        return INPUT_FRAME_BAD_VALUE;
    if ((unsigned)frame->mode >= INPUT_MODE_COUNT)
        return INPUT_FRAME_BAD_MODE;
    if (frame->touch_count > INPUT_FRAME_MAX_TOUCH_POINTS)
        return INPUT_FRAME_FULL;
    if (!stick_in_range(frame->left_stick) || !stick_in_range(frame->right_stick))
        return INPUT_FRAME_BAD_VALUE;
    return validate_touches(frame);
}

bool input_frame_button_down(const struct input_frame *frame, enum input_button button)
{
    return frame != NULL && (frame->button_mask & (uint32_t)button) != 0;
}
