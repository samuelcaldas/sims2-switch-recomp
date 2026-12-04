/* input_frame: the one input record every Switch-port input module consumes.
 *
 * Purpose: the recogniser, pad mapper and menus never read libnx; an adapter (or a scripted
 * input.txt replay) fills one input_frame per rendered frame. Host tests feed the same frames.
 *
 * Coordinates: touch points are in panel pixels (handheld 1280x720, origin top-left, +y down).
 * Sticks are normalised to [-1, 1] with +x right and +y UP (libnx HidAnalogStickState: +-0x7FFF,
 * INFERRED +y up from the libnx convention; the Android Java used +y down, pad_mapper flips it).
 * Time: timestamp_ms is a monotonic clock supplied by the caller; it never goes backwards.
 * Button bits equal the libnx HidNpadButton bit positions (VERIFIED for A..ZR, Plus, Minus, Up;
 * Left/Right/Down INFERRED as bits 12, 14, 15) so an adapter can pass the mask through.
 * Failure: input_frame_status values; functions never abort and never write out of bounds.
 * Limits: INPUT_FRAME_MAX_TOUCH_POINTS is 10 (libnx reports up to 16; extras are rejected).
 */
#ifndef SWITCH_APP_INPUT_FRAME_H
#define SWITCH_APP_INPUT_FRAME_H

#include <stdbool.h>
#include <stdint.h>

#define INPUT_FRAME_MAX_TOUCH_POINTS 10

enum input_mode {
    INPUT_MODE_HANDHELD = 0, /* touch screen is the pointer */
    INPUT_MODE_DOCKED = 1,   /* no touch; sticks drive a software pointer */
    INPUT_MODE_COUNT
};

enum input_button {
    INPUT_BUTTON_A = 1u << 0,
    INPUT_BUTTON_B = 1u << 1,
    INPUT_BUTTON_X = 1u << 2,
    INPUT_BUTTON_Y = 1u << 3,
    INPUT_BUTTON_STICK_LEFT = 1u << 4,
    INPUT_BUTTON_STICK_RIGHT = 1u << 5,
    INPUT_BUTTON_L = 1u << 6,
    INPUT_BUTTON_R = 1u << 7,
    INPUT_BUTTON_ZL = 1u << 8,
    INPUT_BUTTON_ZR = 1u << 9,
    INPUT_BUTTON_PLUS = 1u << 10,
    INPUT_BUTTON_MINUS = 1u << 11,
    INPUT_BUTTON_DPAD_LEFT = 1u << 12,
    INPUT_BUTTON_DPAD_UP = 1u << 13,
    INPUT_BUTTON_DPAD_RIGHT = 1u << 14,
    INPUT_BUTTON_DPAD_DOWN = 1u << 15
};

enum input_frame_status {
    INPUT_FRAME_OK = 0,
    INPUT_FRAME_FULL,         /* already INPUT_FRAME_MAX_TOUCH_POINTS touch points */
    INPUT_FRAME_DUPLICATE_ID, /* a touch point with this id is already present */
    INPUT_FRAME_BAD_VALUE,    /* NaN or infinite coordinate, or stick outside [-1, 1] */
    INPUT_FRAME_BAD_MODE      /* mode is not a valid input_mode */
};

struct touch_point {
    uint32_t id; /* finger id, stable while the finger is down */
    float x;
    float y;
};

struct stick_vector {
    float x;
    float y;
};

struct input_frame {
    uint64_t timestamp_ms;
    enum input_mode mode;
    uint32_t button_mask; /* held buttons, input_button bits */
    struct stick_vector left_stick;
    struct stick_vector right_stick;
    uint32_t touch_count; /* 0..INPUT_FRAME_MAX_TOUCH_POINTS */
    struct touch_point touches[INPUT_FRAME_MAX_TOUCH_POINTS];
};

/* Reset `frame` to: no buttons, centred sticks, no touches, handheld mode, the given time. */
void input_frame_clear(struct input_frame *frame, uint64_t timestamp_ms);

/* Append one touch point. Returns INPUT_FRAME_OK, or the reason it was rejected (frame unchanged). */
enum input_frame_status input_frame_add_touch(struct input_frame *frame, uint32_t id, float x,
                                              float y);

/* Check a whole frame (mode, counts, finite values, unique ids, sticks in range). */
enum input_frame_status input_frame_validate(const struct input_frame *frame);

/* True when `button` (one input_button bit) is held. */
bool input_frame_button_down(const struct input_frame *frame, enum input_button button);

#endif
