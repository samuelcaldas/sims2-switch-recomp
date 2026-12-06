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

/* The pure modules spell libnx values as plain numbers; fail the build if the pinned libnx differs. */
_Static_assert(HID_MOUSE_ATTRIBUTE_CONNECTED == HidMouseAttribute_IsConnected, "mouse connected bit");
_Static_assert(DESKTOP_MOUSE_LEFT == HidMouseButton_Left && DESKTOP_MOUSE_RIGHT == HidMouseButton_Right
               && DESKTOP_MOUSE_MIDDLE == HidMouseButton_Middle, "mouse button bits");
_Static_assert(DESKTOP_MODIFIER_CONTROL == HidKeyboardModifier_Control && DESKTOP_MODIFIER_SHIFT == HidKeyboardModifier_Shift
               && DESKTOP_MODIFIER_LEFT_ALT == HidKeyboardModifier_LeftAlt
               && DESKTOP_MODIFIER_RIGHT_ALT == HidKeyboardModifier_RightAlt, "keyboard modifier bits");
_Static_assert(DESKTOP_USAGE_A == HidKeyboardKey_A && DESKTOP_USAGE_Z == HidKeyboardKey_Z
               && DESKTOP_USAGE_D1 == HidKeyboardKey_D1 && DESKTOP_USAGE_D9 == HidKeyboardKey_D9
               && DESKTOP_USAGE_D0 == HidKeyboardKey_D0 && DESKTOP_USAGE_F1 == HidKeyboardKey_F1
               && DESKTOP_USAGE_F12 == HidKeyboardKey_F12, "key ranges");
_Static_assert(DESKTOP_USAGE_LEFT_CONTROL == HidKeyboardKey_LeftControl && DESKTOP_USAGE_LEFT_SHIFT == HidKeyboardKey_LeftShift
               && DESKTOP_USAGE_LEFT_ALT == HidKeyboardKey_LeftAlt && DESKTOP_USAGE_RIGHT_CONTROL == HidKeyboardKey_RightControl
               && DESKTOP_USAGE_RIGHT_SHIFT == HidKeyboardKey_RightShift && DESKTOP_USAGE_RIGHT_ALT == HidKeyboardKey_RightAlt,
               "modifier key usages");
/* The numbers desktop_input.c uses for the other mapped keys. */
_Static_assert(HidKeyboardKey_Return == 40 && HidKeyboardKey_Escape == 41 && HidKeyboardKey_Backspace == 42
               && HidKeyboardKey_Tab == 43 && HidKeyboardKey_Space == 44 && HidKeyboardKey_Minus == 45
               && HidKeyboardKey_Plus == 46 && HidKeyboardKey_OpenBracket == 47 && HidKeyboardKey_CloseBracket == 48
               && HidKeyboardKey_Pipe == 49 && HidKeyboardKey_Semicolon == 51 && HidKeyboardKey_Quote == 52
               && HidKeyboardKey_Backquote == 53 && HidKeyboardKey_Comma == 54 && HidKeyboardKey_Period == 55
               && HidKeyboardKey_Slash == 56, "punctuation key usages");
_Static_assert(HidKeyboardKey_Insert == 73 && HidKeyboardKey_Home == 74 && HidKeyboardKey_PageUp == 75
               && HidKeyboardKey_Delete == 76 && HidKeyboardKey_End == 77 && HidKeyboardKey_PageDown == 78
               && HidKeyboardKey_RightArrow == 79 && HidKeyboardKey_LeftArrow == 80 && HidKeyboardKey_DownArrow == 81
               && HidKeyboardKey_UpArrow == 82 && HidKeyboardKey_NumPadEnter == 88, "navigation key usages");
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
    snapshot->left_x = left.x;
    snapshot->left_y = left.y;
    snapshot->right_x = right.x;
    snapshot->right_y = right.y;
    read_touches(snapshot);
}

/* Mouse and keyboard are initialised on the first desktop read, never in scripted replay. libnx aborts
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
