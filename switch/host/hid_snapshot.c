/* HID snapshot to input_frame. See hid_snapshot.h. */
#include "hid_snapshot.h"

#include <string.h>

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

static int32_t saturate(int64_t value)
{
    if (value > INT32_MAX)
        return INT32_MAX;
    return value < INT32_MIN ? INT32_MIN : (int32_t)value;
}

static void copy_keyboard(const struct hid_desktop_snapshot *snapshot, struct desktop_frame *frame)
{
    frame->keyboard_connected = snapshot->keyboard_present;
    if (!snapshot->keyboard_present)
        return;
    frame->modifiers = (uint32_t)(snapshot->keyboard.modifiers & DESKTOP_MODIFIER_MASK);
    memcpy(frame->key_bits, snapshot->keyboard.keys, sizeof frame->key_bits);
}

static uint32_t usable_mouse_samples(const struct hid_desktop_snapshot *snapshot)
{
    return snapshot->mouse_count > HID_MOUSE_MAX_SAMPLES ? HID_MOUSE_MAX_SAMPLES : snapshot->mouse_count;
}

static bool mouse_is_connected(const struct hid_desktop_snapshot *snapshot)
{
    return usable_mouse_samples(snapshot) > 0
        && (snapshot->mouse[0].attributes & HID_MOUSE_ATTRIBUTE_CONNECTED) != 0;
}

/* Samples are newest first: stop at the first one the tracker has already used. */
static void sum_new_samples(const struct hid_desktop_snapshot *snapshot, uint64_t last_used,
                            struct desktop_frame *frame)
{
    int64_t dx = 0, dy = 0, wheel = 0;
    uint32_t count = usable_mouse_samples(snapshot);
    for (uint32_t index = 0; index < count && snapshot->mouse[index].sampling_number > last_used; ++index) {
        dx += snapshot->mouse[index].delta_x;
        dy += snapshot->mouse[index].delta_y;
        wheel += snapshot->mouse[index].wheel_delta_y;
    }
    frame->mouse_dx = saturate(dx);
    frame->mouse_dy = saturate(dy);
    frame->wheel_detents = (float)wheel;
}

static void convert_mouse(struct hid_desktop_tracker *tracker, const struct hid_desktop_snapshot *snapshot,
                          struct desktop_frame *frame)
{
    const struct hid_raw_mouse *newest = &snapshot->mouse[0];
    frame->mouse_connected = mouse_is_connected(snapshot);
    if (!frame->mouse_connected) {
        tracker->primed = false;
        return;
    }
    frame->mouse_buttons = newest->buttons & DESKTOP_MOUSE_BUTTON_MASK;
    if (tracker->primed && newest->sampling_number >= tracker->last_sampling_number)
        sum_new_samples(snapshot, tracker->last_sampling_number, frame);
    tracker->primed = true;
    tracker->last_sampling_number = newest->sampling_number;
}

void hid_desktop_to_frame(struct hid_desktop_tracker *tracker, const struct hid_desktop_snapshot *snapshot,
                          struct desktop_frame *frame)
{
    memset(frame, 0, sizeof *frame);
    copy_keyboard(snapshot, frame);
    convert_mouse(tracker, snapshot, frame);
}
