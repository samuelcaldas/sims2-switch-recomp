/* libnx HID reader: controller buttons, sticks and touch screen into a hid_snapshot.
 * The conversion rules live in hid_snapshot.c; this file only copies libnx state. Switch only.
 * Compile-checked under devkitA64 and exercised by the app-layer probe NRO (EMULATOR-ONLY). */
#include <string.h>
#include <switch.h>

#include "hid_snapshot.h"

static PadState pad_state;
static bool hid_ready;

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
