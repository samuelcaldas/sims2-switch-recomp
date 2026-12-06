/* desktop_input: pure C port of android/app/src/org/sims2/port/DesktopInput.java (USB mouse and keyboard).
 *
 * Purpose: turn one desktop_frame per input tick (what a USB mouse and a USB keyboard did) into the
 * calls the Java made into GameActivity: nativeMouseMove (relative), nativeMouseButton,
 * nativeMouseWheel and nativeKey. The module diffs every frame against what it already sent, so a
 * button or key goes down once, goes up once, and is never left held: a disconnected device and
 * desktop_input_release send every up that is still owed. No libnx, no globals, no clock; events
 * leave through the injected desktop_sink.
 *
 * Mouse: movement is relative (the libnx mouse reports deltas). Each axis is multiplied by the
 * sensitivity and the fractional part is carried to the next frame, so slow movement is not lost.
 * Buttons are the runtime indices 0 left, 1 right, 2 middle; any other bit is ignored (Android
 * reads only the low three). The wheel is in detents; one detent is DESKTOP_WHEEL_UNITS_PER_DETENT
 * units (Java: AXIS_VSCROLL * 120). Units are accumulated in whole numbers exactly as the Java does:
 * the sum is clamped to +-DESKTOP_WHEEL_LIMIT, the whole part is sent and the rest is kept.
 *
 * Keyboard: the key set is indexed by USB HID usage id (the libnx HidKeyboardKey values). Each
 * usage maps to the Windows virtual key the Java DesktopInput.virtualKey() produced for the matching
 * Android key code; a usage with no Java mapping is ignored, so are usages 0 and 255. The module
 * keeps the set of virtual keys it holds, so two usages that map to the same key (Return and numpad
 * Enter) go down once and up only when both are up. Within one frame modifiers go down before other
 * keys and up after them. libnx reports modifiers twice (the key set has the side-specific usages
 * 224..230, the modifier mask has Control, Shift and the two Alt keys); both sources are merged, and
 * a modifier that is in the mask but has no side-specific key in the set is sent as its left key.
 *
 * Contract: every sink function must be set; the sink is called synchronously from the update call,
 * on the caller's thread. INFERRED (no document or device in this repository states them): the
 * positive direction of the mouse deltas (+x right, +y down, as screen coordinates), one libnx wheel
 * unit being one detent with positive meaning "away from the user" (as AXIS_VSCROLL), and the
 * sensitivity of 1.0. Behaviour is host-tested only; no USB device was available.
 */
#ifndef SWITCH_APP_DESKTOP_INPUT_H
#define SWITCH_APP_DESKTOP_INPUT_H

#include <stdbool.h>
#include <stdint.h>

#define DESKTOP_MOUSE_SENSITIVITY 1.0f /* INFERRED; tune on a console once a mouse is available */
#define DESKTOP_WHEEL_UNITS_PER_DETENT 120.0f
#define DESKTOP_WHEEL_LIMIT 32767.0f
#define DESKTOP_MOVE_LIMIT 16777216.0f /* per-frame sanity bound, far above any real mouse delta */
#define DESKTOP_KEY_COUNT 256
#define DESKTOP_KEY_WORDS (DESKTOP_KEY_COUNT / 64)

enum desktop_mouse_button {
    DESKTOP_MOUSE_LEFT = 1u << 0,
    DESKTOP_MOUSE_RIGHT = 1u << 1,
    DESKTOP_MOUSE_MIDDLE = 1u << 2,
    DESKTOP_MOUSE_BUTTON_MASK = 7u,
    DESKTOP_MOUSE_BUTTON_COUNT = 3
};

/* The bit positions of libnx HidKeyboardModifier (Control, Shift, LeftAlt, RightAlt); others are ignored. */
enum desktop_modifier {
    DESKTOP_MODIFIER_CONTROL = 1u << 0,
    DESKTOP_MODIFIER_SHIFT = 1u << 1,
    DESKTOP_MODIFIER_LEFT_ALT = 1u << 2,
    DESKTOP_MODIFIER_RIGHT_ALT = 1u << 3,
    DESKTOP_MODIFIER_MASK = 0xFu
};

/* Which device an update spoke for (bit mask returned by desktop_input_update/release). */
enum desktop_source {
    DESKTOP_SOURCE_MOUSE = 1u << 0,
    DESKTOP_SOURCE_KEYBOARD = 1u << 1
};

/* USB HID keyboard usage ids that this module treats specially (the libnx HidKeyboardKey values). */
enum desktop_usage {
    DESKTOP_USAGE_A = 4,
    DESKTOP_USAGE_Z = 29,
    DESKTOP_USAGE_D1 = 30,
    DESKTOP_USAGE_D9 = 38,
    DESKTOP_USAGE_D0 = 39,
    DESKTOP_USAGE_F1 = 58,
    DESKTOP_USAGE_F12 = 69,
    DESKTOP_USAGE_LEFT_CONTROL = 224,
    DESKTOP_USAGE_LEFT_SHIFT = 225,
    DESKTOP_USAGE_LEFT_ALT = 226,
    DESKTOP_USAGE_RIGHT_CONTROL = 228,
    DESKTOP_USAGE_RIGHT_SHIFT = 229,
    DESKTOP_USAGE_RIGHT_ALT = 230
};

/* Windows virtual keys named by the tests and by the modifier rules. */
enum desktop_virtual_key {
    DESKTOP_VK_BACK = 0x08,
    DESKTOP_VK_RETURN = 0x0D,
    DESKTOP_VK_ESCAPE = 0x1B,
    DESKTOP_VK_LEFT_SHIFT = 0xA0,
    DESKTOP_VK_RIGHT_SHIFT = 0xA1,
    DESKTOP_VK_LEFT_CONTROL = 0xA2,
    DESKTOP_VK_RIGHT_CONTROL = 0xA3,
    DESKTOP_VK_LEFT_ALT = 0xA4,
    DESKTOP_VK_RIGHT_ALT = 0xA5
};

struct desktop_frame {
    bool mouse_connected;
    bool keyboard_connected;
    int32_t mouse_dx;       /* movement since the previous frame, +x right, +y down (INFERRED) */
    int32_t mouse_dy;
    float wheel_detents;    /* wheel since the previous frame, positive away from the user (INFERRED) */
    uint32_t mouse_buttons; /* held buttons, desktop_mouse_button bits */
    uint32_t modifiers;     /* held modifiers, desktop_modifier bits */
    uint64_t key_bits[DESKTOP_KEY_WORDS]; /* held keys, bit n = USB HID usage id n */
};

struct desktop_sink {
    void *user;
    void (*mouse_move)(void *user, int dx, int dy);
    void (*mouse_button)(void *user, int button, bool down);
    void (*mouse_wheel)(void *user, int units);
    void (*key)(void *user, uint32_t vk, bool down);
};

struct desktop_input {
    struct desktop_sink sink;
    float mouse_sensitivity;
    float rest_x, rest_y, rest_wheel;
    uint32_t held_buttons;
    uint64_t held_keys[DESKTOP_KEY_WORDS]; /* bit n = virtual key n is down */
};

/* Reset `input` to "nothing held". A sensitivity that is not finite and positive becomes the default. */
void desktop_input_init(struct desktop_input *input, struct desktop_sink sink, float mouse_sensitivity);

/* Send what changed since the previous call. Returns the desktop_source bits that emitted an event. */
unsigned desktop_input_update(struct desktop_input *input, const struct desktop_frame *frame);

/* Send an up for every button and key still held and forget carried movement (DesktopInput.release). */
unsigned desktop_input_release(struct desktop_input *input);

/* The Windows virtual key for a USB HID usage id, or 0 when the Java mapping has none (desktop_keys.c). */
unsigned desktop_virtual_key(unsigned usage);

#endif
