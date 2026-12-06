/* libnx HID reader: controller buttons, sticks and touch screen into a hid_snapshot, and the USB
 * mouse and keyboard into a hid_desktop_snapshot. The conversion rules live in hid_snapshot.c; this
 * file only copies libnx state. Switch only. Compile-checked under devkitA64 and exercised by the
 * app-layer probe NRO (EMULATOR-ONLY); the mouse and keyboard reads were never run against a device. */
#include <string.h>
#include <switch.h>

#include "hid_snapshot.h"

static PadState pad_state;
static bool hid_ready;
static bool desktop_ready;

/* The pure modules spell libnx values as plain numbers; fail the build if the pinned libnx differs.
 * The cast keeps -Wenum-compare quiet: the two sides are different enums on purpose. */
#define SAME_AS_LIBNX(pure, libnx) _Static_assert((long)(pure) == (long)(libnx), #pure " must equal " #libnx)
SAME_AS_LIBNX(HID_MOUSE_ATTRIBUTE_CONNECTED, HidMouseAttribute_IsConnected);
SAME_AS_LIBNX(DESKTOP_MOUSE_LEFT, HidMouseButton_Left);
SAME_AS_LIBNX(DESKTOP_MOUSE_RIGHT, HidMouseButton_Right);
SAME_AS_LIBNX(DESKTOP_MOUSE_MIDDLE, HidMouseButton_Middle);
SAME_AS_LIBNX(DESKTOP_MODIFIER_CONTROL, HidKeyboardModifier_Control);
SAME_AS_LIBNX(DESKTOP_MODIFIER_SHIFT, HidKeyboardModifier_Shift);
SAME_AS_LIBNX(DESKTOP_MODIFIER_LEFT_ALT, HidKeyboardModifier_LeftAlt);
SAME_AS_LIBNX(DESKTOP_MODIFIER_RIGHT_ALT, HidKeyboardModifier_RightAlt);
SAME_AS_LIBNX(DESKTOP_USAGE_A, HidKeyboardKey_A);
SAME_AS_LIBNX(DESKTOP_USAGE_Z, HidKeyboardKey_Z);
SAME_AS_LIBNX(DESKTOP_USAGE_D1, HidKeyboardKey_D1);
SAME_AS_LIBNX(DESKTOP_USAGE_D9, HidKeyboardKey_D9);
SAME_AS_LIBNX(DESKTOP_USAGE_D0, HidKeyboardKey_D0);
SAME_AS_LIBNX(DESKTOP_USAGE_F1, HidKeyboardKey_F1);
SAME_AS_LIBNX(DESKTOP_USAGE_F12, HidKeyboardKey_F12);
SAME_AS_LIBNX(DESKTOP_USAGE_LEFT_CONTROL, HidKeyboardKey_LeftControl);
SAME_AS_LIBNX(DESKTOP_USAGE_LEFT_SHIFT, HidKeyboardKey_LeftShift);
SAME_AS_LIBNX(DESKTOP_USAGE_LEFT_ALT, HidKeyboardKey_LeftAlt);
SAME_AS_LIBNX(DESKTOP_USAGE_RIGHT_CONTROL, HidKeyboardKey_RightControl);
SAME_AS_LIBNX(DESKTOP_USAGE_RIGHT_SHIFT, HidKeyboardKey_RightShift);
SAME_AS_LIBNX(DESKTOP_USAGE_RIGHT_ALT, HidKeyboardKey_RightAlt);
/* The literal usage numbers in desktop_keys.c's key table. */
SAME_AS_LIBNX(40, HidKeyboardKey_Return);
SAME_AS_LIBNX(41, HidKeyboardKey_Escape);
SAME_AS_LIBNX(42, HidKeyboardKey_Backspace);
SAME_AS_LIBNX(43, HidKeyboardKey_Tab);
SAME_AS_LIBNX(44, HidKeyboardKey_Space);
SAME_AS_LIBNX(45, HidKeyboardKey_Minus);
SAME_AS_LIBNX(46, HidKeyboardKey_Plus);
SAME_AS_LIBNX(47, HidKeyboardKey_OpenBracket);
SAME_AS_LIBNX(48, HidKeyboardKey_CloseBracket);
SAME_AS_LIBNX(49, HidKeyboardKey_Pipe);
SAME_AS_LIBNX(51, HidKeyboardKey_Semicolon);
SAME_AS_LIBNX(52, HidKeyboardKey_Quote);
SAME_AS_LIBNX(53, HidKeyboardKey_Backquote);
SAME_AS_LIBNX(54, HidKeyboardKey_Comma);
SAME_AS_LIBNX(55, HidKeyboardKey_Period);
SAME_AS_LIBNX(56, HidKeyboardKey_Slash);
SAME_AS_LIBNX(73, HidKeyboardKey_Insert);
SAME_AS_LIBNX(74, HidKeyboardKey_Home);
SAME_AS_LIBNX(75, HidKeyboardKey_PageUp);
SAME_AS_LIBNX(76, HidKeyboardKey_Delete);
SAME_AS_LIBNX(77, HidKeyboardKey_End);
SAME_AS_LIBNX(78, HidKeyboardKey_PageDown);
SAME_AS_LIBNX(79, HidKeyboardKey_RightArrow);
SAME_AS_LIBNX(80, HidKeyboardKey_LeftArrow);
SAME_AS_LIBNX(81, HidKeyboardKey_DownArrow);
SAME_AS_LIBNX(82, HidKeyboardKey_UpArrow);
SAME_AS_LIBNX(88, HidKeyboardKey_NumPadEnter);
_Static_assert(sizeof(((HidKeyboardState *)0)->keys) == sizeof(((struct hid_raw_keyboard *)0)->keys), "key set size");

static void ensure_hid(void)
{
    if (hid_ready)
        return;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad_state);
    hidInitializeTouchScreen();
    hid_ready = true;
}

static void read_touches(struct hid_snapshot *snapshot)
{
    HidTouchScreenState screen;
    uint32_t count;
    memset(&screen, 0, sizeof screen);
    if (hidGetTouchScreenStates(&screen, 1) == 0)
        return;
    count = screen.count < 0 ? 0 : (uint32_t)screen.count;
    if (count > HID_SNAPSHOT_MAX_TOUCHES)
        count = HID_SNAPSHOT_MAX_TOUCHES;
    for (uint32_t index = 0; index < count; ++index)
        snapshot->touches[index] = (struct hid_raw_touch){screen.touches[index].finger_id,
                                                          screen.touches[index].x, screen.touches[index].y};
    snapshot->touch_count = count;
}

void hid_libnx_read(struct hid_snapshot *snapshot)
{
    HidAnalogStickState left, right;
    memset(snapshot, 0, sizeof *snapshot);
    ensure_hid();
    padUpdate(&pad_state);
    left = padGetStickPos(&pad_state, 0);
    right = padGetStickPos(&pad_state, 1);
    snapshot->button_bits = padGetButtons(&pad_state);
    snapshot->pad_style_set = padGetStyleSet(&pad_state);
    snapshot->pad_attributes = padGetAttributes(&pad_state);
    snapshot->left_x = left.x;
    snapshot->left_y = left.y;
    snapshot->right_x = right.x;
    snapshot->right_y = right.y;
    read_touches(snapshot);
}

/* Mouse and keyboard are initialised on the first desktop read: not while a script is still playing, but
 * live input (and so this initialisation) starts once the script ends or when there is none. libnx aborts
 * the program if either service cannot be activated (UNVERIFIED on a console). */
static void ensure_desktop(void)
{
    if (desktop_ready)
        return;
    hidInitializeMouse();
    hidInitializeKeyboard();
    desktop_ready = true;
}

static void read_mouse(struct hid_desktop_snapshot *snapshot)
{
    HidMouseState states[HID_MOUSE_MAX_SAMPLES];
    size_t count = hidGetMouseStates(states, HID_MOUSE_MAX_SAMPLES);
    if (count > HID_MOUSE_MAX_SAMPLES)
        count = HID_MOUSE_MAX_SAMPLES;
    for (size_t index = 0; index < count; ++index)
        snapshot->mouse[index] = (struct hid_raw_mouse){states[index].sampling_number, states[index].delta_x,
                                                        states[index].delta_y, states[index].wheel_delta_y,
                                                        states[index].buttons, states[index].attributes};
    snapshot->mouse_count = (uint32_t)count;
}

static void read_keyboard(struct hid_desktop_snapshot *snapshot)
{
    HidKeyboardState state;
    memset(&state, 0, sizeof state);
    if (hidGetKeyboardStates(&state, 1) == 0)
        return;
    snapshot->keyboard_present = true;
    snapshot->keyboard.modifiers = state.modifiers;
    memcpy(snapshot->keyboard.keys, state.keys, sizeof snapshot->keyboard.keys);
}

void hid_libnx_read_desktop(struct hid_desktop_snapshot *snapshot)
{
    memset(snapshot, 0, sizeof *snapshot);
    ensure_desktop();
    read_mouse(snapshot);
    read_keyboard(snapshot);
}
