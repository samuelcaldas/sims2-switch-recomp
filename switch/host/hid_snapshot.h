/* hid_snapshot: raw controller and touch-screen state, and its conversion to an input_frame.
 *
 * Purpose: hid_libnx.c fills a hid_snapshot from libnx once per frame; hid_snapshot_to_frame is
 * pure and host-tested, so the scaling and mapping rules live here and not in libnx code.
 * Rules: buttons keep libnx HidNpadButton bits 0..15 (identical to enum input_button); stick axes
 * are value / 32767 clamped to [-1, 1] (+y up, as libnx reports); touch points are only used in
 * handheld mode (the touch screen is not available docked), duplicate finger ids are skipped and
 * points beyond INPUT_FRAME_MAX_TOUCH_POINTS are dropped; touch coordinates are panel pixels.
 * Failure: the frame validation status of the result (a bad mode, for example).
 *
 * Desktop devices (USB mouse and keyboard) travel in a separate hid_desktop_snapshot, never in the
 * input_frame, so scripted replay and every existing frame test are untouched.
 * hid_desktop_to_frame is pure and host-tested. Mouse: libnx lists the newest samples first, each
 * with its own sampling number and the delta since the sample before it. The pump ticks on its own
 * clock, so the same sample can be read twice (its delta must count once) and several samples can
 * arrive between two ticks (all of their deltas must count). The tracker remembers the newest
 * sampling number already used; deltas and wheel of newer samples are summed (INFERRED: the sampling
 * number increases by one per sample and a state older than the tracker's was already used). The
 * first read after a start, a disconnect or a sampling number that moved backwards is only a
 * baseline: no motion is invented from old samples. Connected is the IsConnected attribute bit of
 * the newest sample; buttons are the low three bits (left, right, middle). The wheel is the summed
 * wheel_delta_y in detents (INFERRED: the vertical wheel is wheel_delta_y, wheel_delta_x is ignored as the Java
 * ignores horizontal scroll, and one libnx unit is one detent; the pinned header documents neither). Keyboard: no connected bit
 * exists in HidKeyboardState, so a state that could be read counts as connected (INFERRED); the key
 * set is copied as is and the modifier mask is reduced to the bits desktop_input understands.
 */
#ifndef SWITCH_HOST_HID_SNAPSHOT_H
#define SWITCH_HOST_HID_SNAPSHOT_H

#include <stdbool.h>
#include <stdint.h>

#include "desktop_input.h"
#include "input_frame.h"

#define HID_SNAPSHOT_MAX_TOUCHES 16
#define HID_STICK_MAX 32767
#define HID_BUTTON_MASK 0xFFFFull
#define HID_MOUSE_MAX_SAMPLES 8
#define HID_MOUSE_ATTRIBUTE_CONNECTED (1u << 1) /* libnx HidMouseAttribute_IsConnected */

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
    /* What libnx knows about the pad itself (padGetStyleSet, padGetAttributes); only pad_trace reads them. */
    uint32_t pad_style_set, pad_attributes;
};

enum input_frame_status hid_snapshot_to_frame(const struct hid_snapshot *snapshot, uint64_t now_ms,
                                              enum input_mode mode, struct input_frame *frame);

struct hid_raw_mouse {
    uint64_t sampling_number;
    int32_t delta_x, delta_y, wheel_delta_y;
    uint32_t buttons;    /* libnx HidMouseButton bits */
    uint32_t attributes; /* libnx HidMouseAttribute bits */
};

struct hid_raw_keyboard {
    uint64_t modifiers;                   /* libnx HidKeyboardModifier bits */
    uint64_t keys[DESKTOP_KEY_WORDS];     /* bit n = USB HID usage id n */
};

struct hid_desktop_snapshot {
    uint32_t mouse_count; /* valid entries of mouse[], newest first; 0 when none could be read */
    struct hid_raw_mouse mouse[HID_MOUSE_MAX_SAMPLES];
    bool keyboard_present; /* a keyboard state could be read */
    struct hid_raw_keyboard keyboard;
};

/* Owned by the caller, one per input session; zero-initialise it. */
struct hid_desktop_tracker {
    bool primed;
    uint64_t last_sampling_number;
};

/* Convert one raw desktop read to a desktop_frame, advancing `tracker` past the samples it used. */
void hid_desktop_to_frame(struct hid_desktop_tracker *tracker, const struct hid_desktop_snapshot *snapshot,
                          struct desktop_frame *frame);

/* Fill `snapshot` from libnx (implemented in hid_libnx.c, Switch only). */
void hid_libnx_read(struct hid_snapshot *snapshot);

/* Fill `snapshot` with the newest USB mouse samples and the keyboard state (hid_libnx.c, Switch only). */
void hid_libnx_read_desktop(struct hid_desktop_snapshot *snapshot);

#endif
