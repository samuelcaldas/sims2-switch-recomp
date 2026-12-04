/* hid_snapshot: raw controller and touch-screen state, and its conversion to an input_frame.
 *
 * Purpose: hid_libnx.c fills a hid_snapshot from libnx once per frame; hid_snapshot_to_frame is
 * pure and host-tested, so the scaling and mapping rules live here and not in libnx code.
 * Rules: buttons keep libnx HidNpadButton bits 0..15 (identical to enum input_button); stick axes
 * are value / 32767 clamped to [-1, 1] (+y up, as libnx reports); touch points are only used in
 * handheld mode (the touch screen is not available docked), duplicate finger ids are skipped and
 * points beyond INPUT_FRAME_MAX_TOUCH_POINTS are dropped; touch coordinates are panel pixels.
 * Failure: the frame validation status of the result (a bad mode, for example).
 */
#ifndef SWITCH_HOST_HID_SNAPSHOT_H
#define SWITCH_HOST_HID_SNAPSHOT_H

#include <stdint.h>

#include "input_frame.h"

#define HID_SNAPSHOT_MAX_TOUCHES 16
#define HID_STICK_MAX 32767
#define HID_BUTTON_MASK 0xFFFFull

struct hid_raw_touch {
    uint32_t finger_id;
    uint32_t x;
    uint32_t y;
};

struct hid_snapshot {
    uint64_t button_bits;
    int32_t left_x, left_y, right_x, right_y;
    uint32_t touch_count;
    struct hid_raw_touch touches[HID_SNAPSHOT_MAX_TOUCHES];
};

enum input_frame_status hid_snapshot_to_frame(const struct hid_snapshot *snapshot, uint64_t now_ms,
                                              enum input_mode mode, struct input_frame *frame);

/* Fill `snapshot` from libnx (implemented in hid_libnx.c, Switch only). */
void hid_libnx_read(struct hid_snapshot *snapshot);

#endif
