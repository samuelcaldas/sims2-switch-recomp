/* HID snapshot to input_frame. See hid_snapshot.h. */
#include "hid_snapshot.h"

static float scale_axis(int32_t value)
{
    float scaled = (float)value / (float)HID_STICK_MAX;
    if (scaled > 1.0f)
        return 1.0f;
    return scaled < -1.0f ? -1.0f : scaled;
}

static void copy_touches(const struct hid_snapshot *snapshot, struct input_frame *frame)
{
    uint32_t count = snapshot->touch_count;
    if (count > HID_SNAPSHOT_MAX_TOUCHES)
        count = HID_SNAPSHOT_MAX_TOUCHES;
    for (uint32_t index = 0; index < count; ++index) {
        const struct hid_raw_touch *raw = &snapshot->touches[index];
        /* A duplicate id or a full frame is dropped on purpose: the extra point is not a gesture. */
        (void)input_frame_add_touch(frame, raw->finger_id, (float)raw->x, (float)raw->y);
    }
}

enum input_frame_status hid_snapshot_to_frame(const struct hid_snapshot *snapshot, uint64_t now_ms,
                                              enum input_mode mode, struct input_frame *frame)
{
    input_frame_clear(frame, now_ms);
    frame->mode = mode;
    frame->button_mask = (uint32_t)(snapshot->button_bits & HID_BUTTON_MASK);
    frame->left_stick.x = scale_axis(snapshot->left_x);
    frame->left_stick.y = scale_axis(snapshot->left_y);
    frame->right_stick.x = scale_axis(snapshot->right_x);
    frame->right_stick.y = scale_axis(snapshot->right_y);
    if (mode == INPUT_MODE_HANDHELD)
        copy_touches(snapshot, frame);
    return input_frame_validate(frame);
}
