/* Host check for desktop_input (USB mouse and keyboard, port of DesktopInput.java): mapping table,
 * key/button edges, held-key refcount, disconnect and release, wheel accumulation, 0/1/many cases and
 * the 256-bit boundaries. No device was used: every frame here is synthetic. */
#include <math.h>
#include <string.h>

#include "check_support.h"
#include "desktop_input.h"

enum event_kind { EVENT_MOVE, EVENT_BUTTON, EVENT_WHEEL, EVENT_KEY };

struct logged_event {
    enum event_kind kind;
    int first;
    int second;
};

#define EVENT_CAPACITY 1024

struct recorder {
    struct logged_event events[EVENT_CAPACITY];
    int count;
};

static void record(struct recorder *recorder, enum event_kind kind, int first, int second)
{
    if (recorder->count < EVENT_CAPACITY)
        recorder->events[recorder->count] = (struct logged_event){kind, first, second};
    ++recorder->count;
}

static void sink_move(void *user, int dx, int dy) { record(user, EVENT_MOVE, dx, dy); }
static void sink_button(void *user, int button, bool down) { record(user, EVENT_BUTTON, button, down); }
static void sink_wheel(void *user, int units) { record(user, EVENT_WHEEL, units, 0); }
static void sink_key(void *user, uint32_t vk, bool down) { record(user, EVENT_KEY, (int)vk, down); }

struct rig {
    struct recorder recorder;
    struct desktop_input input;
};

static void rig_init_with(struct rig *rig, float sensitivity)
{
    struct desktop_sink sink = {&rig->recorder, sink_move, sink_button, sink_wheel, sink_key};
    memset(rig, 0, sizeof *rig);
    desktop_input_init(&rig->input, sink, sensitivity);
}

static void rig_init(struct rig *rig) { rig_init_with(rig, DESKTOP_MOUSE_SENSITIVITY); }

static struct desktop_frame quiet_frame(void)
{
    struct desktop_frame frame;
    memset(&frame, 0, sizeof frame);
    frame.mouse_connected = true;
    frame.keyboard_connected = true;
    return frame;
}

static void press(struct desktop_frame *frame, unsigned usage) { frame->key_bits[usage / 64] |= 1ull << (usage % 64); }
static void lift(struct desktop_frame *frame, unsigned usage) { frame->key_bits[usage / 64] &= ~(1ull << (usage % 64)); }

static unsigned send(struct rig *rig, const struct desktop_frame *frame)
{
    rig->recorder.count = 0;
    return desktop_input_update(&rig->input, frame);
}

static void expect_event(const struct rig *rig, int index, enum event_kind kind, int first, int second)
{
    CHECK(index < rig->recorder.count && index < EVENT_CAPACITY);
    if (index >= rig->recorder.count || index >= EVENT_CAPACITY)
        return;
    CHECK_EQ(rig->recorder.events[index].kind, kind);
    CHECK_EQ(rig->recorder.events[index].first, first);
    CHECK_EQ(rig->recorder.events[index].second, second);
}

static void expect_key(const struct rig *rig, int index, int vk, bool down) { expect_event(rig, index, EVENT_KEY, vk, down); }

/* ---- 0: nothing ---- */

static void nothing_pressed_sends_nothing(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    CHECK_EQ(send(&rig, &frame), 0);
    CHECK_EQ(rig.recorder.count, 0);
    frame.mouse_connected = frame.keyboard_connected = false;
    CHECK_EQ(send(&rig, &frame), 0);
    CHECK_EQ(rig.recorder.count, 0);
}

/* ---- keyboard mapping ---- */

static void letters_digits_and_function_keys_map_to_windows_keys(void)
{
    for (unsigned usage = DESKTOP_USAGE_A; usage <= DESKTOP_USAGE_Z; ++usage)
        CHECK_EQ(desktop_virtual_key(usage), 'A' + usage - DESKTOP_USAGE_A);
    for (unsigned usage = DESKTOP_USAGE_D1; usage <= DESKTOP_USAGE_D9; ++usage)
        CHECK_EQ(desktop_virtual_key(usage), '1' + usage - DESKTOP_USAGE_D1);
    CHECK_EQ(desktop_virtual_key(DESKTOP_USAGE_D0), '0');
    for (unsigned usage = DESKTOP_USAGE_F1; usage <= DESKTOP_USAGE_F12; ++usage)
        CHECK_EQ(desktop_virtual_key(usage), 0x70 + usage - DESKTOP_USAGE_F1);
}

struct mapping { unsigned usage, vk; };

static void editing_and_punctuation_keys_follow_the_java_table(void)
{
    static const struct mapping table[] = {
        {40, 13}, {88, 13}, {41, 27}, {42, 8}, {43, 9}, {44, 32},       /* Return, NumPadEnter, Esc, Bksp, Tab, Space */
        {45, 0xBD}, {46, 0xBB}, {47, 0xDB}, {48, 0xDD}, {49, 0xDC},     /* - = [ ] \ */
        {51, 0xBA}, {52, 0xDE}, {53, 0xC0}, {54, 0xBC}, {55, 0xBE}, {56, 0xBF}, /* ; ' ` , . / */
        {73, 0x2D}, {74, 0x24}, {75, 0x21}, {76, 0x2E}, {77, 0x23}, {78, 0x22}, /* Ins Home PgUp Del End PgDn */
        {79, 0x27}, {80, 0x25}, {81, 0x28}, {82, 0x26},                 /* Right Left Down Up */
        {224, 0xA2}, {225, 0xA0}, {226, 0xA4}, {228, 0xA3}, {229, 0xA1}, {230, 0xA5}};
    for (size_t index = 0; index < sizeof table / sizeof table[0]; ++index)
        CHECK_EQ(desktop_virtual_key(table[index].usage), table[index].vk);
}

static void keys_without_a_java_mapping_are_ignored(void)
{
    static const unsigned unmapped[] = {0, 1, 2, 3, 50, 57, 70, 72, 83, 84, 89, 98, 99, 100, 101, 103, 104, 115,
                                        116, 133, 148, 200, 223, 227, 231, 232, 254, 255};
    for (size_t index = 0; index < sizeof unmapped / sizeof unmapped[0]; ++index)
        CHECK_EQ(desktop_virtual_key(unmapped[index]), 0);
    CHECK_EQ(desktop_virtual_key(256), 0);
    CHECK_EQ(desktop_virtual_key(0xFFFFFFFFu), 0);
}

/* ---- keyboard edges ---- */

static void one_key_goes_down_once_stays_silent_and_goes_up_once(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    press(&frame, DESKTOP_USAGE_A);
    CHECK_EQ(send(&rig, &frame), DESKTOP_SOURCE_KEYBOARD);
    CHECK_EQ(rig.recorder.count, 1);
    expect_key(&rig, 0, 'A', true);
    for (int held = 0; held < 3; ++held) {
        CHECK_EQ(send(&rig, &frame), 0);
        CHECK_EQ(rig.recorder.count, 0);
    }
    lift(&frame, DESKTOP_USAGE_A);
    CHECK_EQ(send(&rig, &frame), DESKTOP_SOURCE_KEYBOARD);
    CHECK_EQ(rig.recorder.count, 1);
    expect_key(&rig, 0, 'A', false);
    CHECK_EQ(send(&rig, &frame), 0);
}

static void many_keys_are_independent(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    press(&frame, DESKTOP_USAGE_A);
    press(&frame, DESKTOP_USAGE_D1);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 2);
    press(&frame, DESKTOP_USAGE_F1);
    lift(&frame, DESKTOP_USAGE_A);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 2);
    expect_key(&rig, 0, 0x70, true); /* downs come before ups */
    expect_key(&rig, 1, 'A', false);
}

static void two_usages_for_the_same_key_release_it_only_when_both_are_up(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    press(&frame, 40);
    send(&rig, &frame);
    expect_key(&rig, 0, DESKTOP_VK_RETURN, true);
    press(&frame, 88);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 0);
    lift(&frame, 40);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 0);
    lift(&frame, 88);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 1);
    expect_key(&rig, 0, DESKTOP_VK_RETURN, false);
}

static void both_usages_down_in_one_frame_send_a_single_down(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    press(&frame, 40);
    press(&frame, 88);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 1);
    memset(frame.key_bits, 0, sizeof frame.key_bits);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 1);
    expect_key(&rig, 0, DESKTOP_VK_RETURN, false);
}

/* ---- modifiers ---- */

static void a_modifier_mask_without_side_keys_sends_the_left_keys(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    frame.modifiers = DESKTOP_MODIFIER_CONTROL | DESKTOP_MODIFIER_SHIFT | DESKTOP_MODIFIER_LEFT_ALT
        | DESKTOP_MODIFIER_RIGHT_ALT;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 4);
    expect_key(&rig, 0, DESKTOP_VK_LEFT_SHIFT, true);
    expect_key(&rig, 1, DESKTOP_VK_LEFT_CONTROL, true);
    expect_key(&rig, 2, DESKTOP_VK_LEFT_ALT, true);
    expect_key(&rig, 3, DESKTOP_VK_RIGHT_ALT, true);
    frame.modifiers = 0;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 4);
}

static void side_specific_keys_and_the_mask_for_one_modifier_send_it_once(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    press(&frame, DESKTOP_USAGE_RIGHT_CONTROL);
    frame.modifiers = DESKTOP_MODIFIER_CONTROL;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 1);
    expect_key(&rig, 0, DESKTOP_VK_RIGHT_CONTROL, true);
    press(&frame, DESKTOP_USAGE_RIGHT_SHIFT);
    frame.modifiers |= DESKTOP_MODIFIER_SHIFT;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 1);
    expect_key(&rig, 0, DESKTOP_VK_RIGHT_SHIFT, true);
}

static void all_seven_side_specific_modifier_usages_are_sent_and_the_windows_key_is_not(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    for (unsigned usage = DESKTOP_USAGE_LEFT_CONTROL; usage <= DESKTOP_USAGE_RIGHT_ALT + 1; ++usage)
        press(&frame, usage);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 6);
    for (int index = 0; index < 6; ++index)
        expect_key(&rig, index, DESKTOP_VK_LEFT_SHIFT + index, true);
}

static void modifiers_go_down_before_keys_and_up_after_them(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    press(&frame, DESKTOP_USAGE_A);
    press(&frame, DESKTOP_USAGE_LEFT_SHIFT);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 2);
    expect_key(&rig, 0, DESKTOP_VK_LEFT_SHIFT, true);
    expect_key(&rig, 1, 'A', true);
    memset(frame.key_bits, 0, sizeof frame.key_bits);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 2);
    expect_key(&rig, 0, 'A', false);
    expect_key(&rig, 1, DESKTOP_VK_LEFT_SHIFT, false);
}

/* ---- 256-bit boundaries ---- */

static void usage_zero_and_255_are_ignored_and_word_edges_work(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    press(&frame, 0);
    press(&frame, 255);
    CHECK_EQ(send(&rig, &frame), 0);
    CHECK_EQ(rig.recorder.count, 0);
    press(&frame, 63); /* last bit of word 0: F6 */
    press(&frame, 64); /* first bit of word 1: F7 */
    press(&frame, 127);
    press(&frame, 128);
    press(&frame, 191);
    press(&frame, 192);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 2);
    expect_key(&rig, 0, 0x75, true);
    expect_key(&rig, 1, 0x76, true);
}

static unsigned distinct_mapped_keys(void)
{
    unsigned seen[DESKTOP_KEY_COUNT] = {0}, distinct = 0;
    for (unsigned usage = 0; usage < DESKTOP_KEY_COUNT; ++usage) {
        unsigned vk = desktop_virtual_key(usage);
        distinct += vk != 0 && !seen[vk];
        seen[vk] = 1;
    }
    return distinct;
}

static void every_usage_down_sends_each_key_once_and_release_lifts_them_all(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    memset(frame.key_bits, 0xFF, sizeof frame.key_bits);
    frame.modifiers = DESKTOP_MODIFIER_MASK;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, (int)distinct_mapped_keys());
    for (int index = 0; index < rig.recorder.count; ++index)
        CHECK_EQ(rig.recorder.events[index].second, 1);
    rig.recorder.count = 0;
    CHECK_EQ(desktop_input_release(&rig.input), DESKTOP_SOURCE_KEYBOARD);
    CHECK_EQ(rig.recorder.count, (int)distinct_mapped_keys());
    for (int index = 0; index < rig.recorder.count; ++index)
        CHECK_EQ(rig.recorder.events[index].second, 0);
}

/* ---- disconnect and release ---- */

static void keyboard_disconnect_lifts_every_held_key_and_a_reconnect_presses_again(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    press(&frame, DESKTOP_USAGE_A);
    press(&frame, DESKTOP_USAGE_LEFT_SHIFT);
    send(&rig, &frame);
    frame.keyboard_connected = false; /* the stale key set is still in the frame */
    CHECK_EQ(send(&rig, &frame), DESKTOP_SOURCE_KEYBOARD);
    CHECK_EQ(rig.recorder.count, 2);
    expect_key(&rig, 0, 'A', false);
    expect_key(&rig, 1, DESKTOP_VK_LEFT_SHIFT, false);
    CHECK_EQ(send(&rig, &frame), 0);
    frame.keyboard_connected = true;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 2);
}

static void release_sends_every_pending_up_once_and_forgets_carried_movement(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init_with(&rig, 0.5f);
    press(&frame, DESKTOP_USAGE_A);
    frame.mouse_buttons = DESKTOP_MOUSE_LEFT | DESKTOP_MOUSE_MIDDLE;
    frame.mouse_dx = 1; /* half a pixel is carried */
    frame.wheel_detents = 1.0f / 256.0f;
    send(&rig, &frame);
    rig.recorder.count = 0;
    CHECK_EQ(desktop_input_release(&rig.input), DESKTOP_SOURCE_MOUSE | DESKTOP_SOURCE_KEYBOARD);
    CHECK_EQ(rig.recorder.count, 3);
    CHECK_EQ(desktop_input_release(&rig.input), 0);
    CHECK_EQ(rig.recorder.count, 3);
    memset(&frame, 0, sizeof frame);
    frame.mouse_connected = true;
    frame.mouse_dx = 1;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 0); /* 0.5 again, not 1.0 */
}

static void release_on_a_fresh_input_does_nothing(void)
{
    struct rig rig;
    rig_init(&rig);
    CHECK_EQ(desktop_input_release(&rig.input), 0);
    CHECK_EQ(rig.recorder.count, 0);
}

/* ---- mouse movement ---- */

static void relative_movement_is_sent_whole_and_zero_is_not_sent(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    CHECK_EQ(send(&rig, &frame), 0);
    frame.mouse_dx = 5;
    frame.mouse_dy = -3;
    CHECK_EQ(send(&rig, &frame), DESKTOP_SOURCE_MOUSE);
    CHECK_EQ(rig.recorder.count, 1);
    expect_event(&rig, 0, EVENT_MOVE, 5, -3);
    frame.mouse_dx = 0;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 1);
    expect_event(&rig, 0, EVENT_MOVE, 0, -3);
}

static void fractional_movement_is_carried_for_each_axis_and_sign(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init_with(&rig, 0.5f);
    frame.mouse_dx = 1;
    frame.mouse_dy = -1;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 0);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 1);
    expect_event(&rig, 0, EVENT_MOVE, 1, -1);
    rig_init_with(&rig, 2.5f);
    frame.mouse_dx = 3;
    frame.mouse_dy = 0;
    send(&rig, &frame);
    expect_event(&rig, 0, EVENT_MOVE, 7, 0);
    send(&rig, &frame);
    expect_event(&rig, 0, EVENT_MOVE, 8, 0); /* 0.5 carried + 7.5 */
}

static void an_unusable_sensitivity_falls_back_to_the_default(void)
{
    const float bad[] = {0.0f, -1.0f, NAN, INFINITY};
    for (size_t index = 0; index < sizeof bad / sizeof bad[0]; ++index) {
        struct rig rig;
        struct desktop_frame frame = quiet_frame();
        rig_init_with(&rig, bad[index]);
        frame.mouse_dx = 3;
        send(&rig, &frame);
        CHECK_EQ(rig.recorder.count, 1);
        expect_event(&rig, 0, EVENT_MOVE, 3, 0);
    }
}

static void an_absurd_delta_is_bounded_not_undefined(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    frame.mouse_dx = INT32_MAX;
    frame.mouse_dy = INT32_MIN;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 1);
    CHECK_EQ(rig.recorder.events[0].first, (int)DESKTOP_MOVE_LIMIT);
    CHECK_EQ(rig.recorder.events[0].second, -(int)DESKTOP_MOVE_LIMIT);
}

/* ---- mouse buttons ---- */

static void each_button_has_a_down_edge_a_silent_hold_and_an_up_edge(void)
{
    const uint32_t bits[] = {DESKTOP_MOUSE_LEFT, DESKTOP_MOUSE_RIGHT, DESKTOP_MOUSE_MIDDLE};
    for (int button = 0; button < DESKTOP_MOUSE_BUTTON_COUNT; ++button) {
        struct rig rig;
        struct desktop_frame frame = quiet_frame();
        rig_init(&rig);
        frame.mouse_buttons = bits[button];
        CHECK_EQ(send(&rig, &frame), DESKTOP_SOURCE_MOUSE);
        CHECK_EQ(rig.recorder.count, 1);
        expect_event(&rig, 0, EVENT_BUTTON, button, true);
        send(&rig, &frame);
        CHECK_EQ(rig.recorder.count, 0);
        frame.mouse_buttons = 0;
        send(&rig, &frame);
        CHECK_EQ(rig.recorder.count, 1);
        expect_event(&rig, 0, EVENT_BUTTON, button, false);
    }
}

static void several_buttons_and_extra_buttons_follow_the_java_mask(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    frame.mouse_buttons = 0x18; /* Forward and Back only */
    CHECK_EQ(send(&rig, &frame), 0);
    CHECK_EQ(rig.recorder.count, 0);
    frame.mouse_buttons = 0xFFFFFFFFu;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 3);
    expect_event(&rig, 0, EVENT_BUTTON, 0, true);
    expect_event(&rig, 1, EVENT_BUTTON, 1, true);
    expect_event(&rig, 2, EVENT_BUTTON, 2, true);
    frame.mouse_buttons = DESKTOP_MOUSE_RIGHT;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 2);
    expect_event(&rig, 0, EVENT_BUTTON, 0, false);
    expect_event(&rig, 1, EVENT_BUTTON, 2, false);
}

static void a_frame_sends_movement_then_buttons_then_the_wheel(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    frame.mouse_dx = 1;
    frame.mouse_buttons = DESKTOP_MOUSE_LEFT;
    frame.wheel_detents = 1.0f;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 3);
    CHECK_EQ(rig.recorder.events[0].kind, EVENT_MOVE);
    CHECK_EQ(rig.recorder.events[1].kind, EVENT_BUTTON);
    CHECK_EQ(rig.recorder.events[2].kind, EVENT_WHEEL);
}

static void mouse_disconnect_releases_held_buttons_and_ignores_stale_motion(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    frame.mouse_buttons = DESKTOP_MOUSE_LEFT | DESKTOP_MOUSE_RIGHT;
    send(&rig, &frame);
    frame.mouse_connected = false;
    frame.mouse_dx = 40;
    frame.wheel_detents = 3.0f;
    CHECK_EQ(send(&rig, &frame), DESKTOP_SOURCE_MOUSE);
    CHECK_EQ(rig.recorder.count, 2);
    expect_event(&rig, 0, EVENT_BUTTON, 0, false);
    expect_event(&rig, 1, EVENT_BUTTON, 1, false);
    CHECK_EQ(send(&rig, &frame), 0);
    frame.mouse_connected = true;
    frame.mouse_dx = 0;
    frame.wheel_detents = 0;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 2);
    expect_event(&rig, 0, EVENT_BUTTON, 0, true);
}

/* ---- wheel ---- */

static void whole_detents_are_multiplied_by_120_in_both_directions(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    frame.wheel_detents = 1.0f;
    CHECK_EQ(send(&rig, &frame), DESKTOP_SOURCE_MOUSE);
    expect_event(&rig, 0, EVENT_WHEEL, 120, 0);
    frame.wheel_detents = -1.0f;
    send(&rig, &frame);
    expect_event(&rig, 0, EVENT_WHEEL, -120, 0);
    frame.wheel_detents = 3.0f;
    send(&rig, &frame);
    expect_event(&rig, 0, EVENT_WHEEL, 360, 0);
    frame.wheel_detents = 0.0f;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 0);
}

static void a_fractional_wheel_accumulates_until_a_whole_unit_exists(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    frame.wheel_detents = 0.5f;
    send(&rig, &frame);
    expect_event(&rig, 0, EVENT_WHEEL, 60, 0);
    frame.wheel_detents = 1.0f / 256.0f; /* 0.46875 of a unit, exact in binary */
    send(&rig, &frame);
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 0);
    send(&rig, &frame); /* 1.40625 */
    CHECK_EQ(rig.recorder.count, 1);
    expect_event(&rig, 0, EVENT_WHEEL, 1, 0);
    frame.wheel_detents = -1.0f / 256.0f;
    send(&rig, &frame); /* 0.40625 - 0.46875 = -0.0625 */
    send(&rig, &frame); /* -0.53125 */
    CHECK_EQ(rig.recorder.count, 0);
    send(&rig, &frame); /* -1.0 */
    CHECK_EQ(rig.recorder.count, 1);
    expect_event(&rig, 0, EVENT_WHEEL, -1, 0);
}

static void a_huge_wheel_is_clamped_and_the_rest_is_sent_next_frame(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    frame.wheel_detents = 1000.0f; /* 120000 units */
    send(&rig, &frame);
    expect_event(&rig, 0, EVENT_WHEEL, 32767, 0);
    frame.wheel_detents = 0.0f;
    send(&rig, &frame);
    expect_event(&rig, 0, EVENT_WHEEL, 32767, 0);
    send(&rig, &frame);
    expect_event(&rig, 0, EVENT_WHEEL, 32767, 0);
    send(&rig, &frame);
    expect_event(&rig, 0, EVENT_WHEEL, 21699, 0); /* 120000 - 3 * 32767 */
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 0);
}

static void a_negative_huge_wheel_is_clamped_symmetrically(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    frame.wheel_detents = -1000.0f;
    send(&rig, &frame);
    expect_event(&rig, 0, EVENT_WHEEL, -32767, 0);
}

static void a_non_finite_wheel_is_dropped(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    frame.wheel_detents = NAN;
    send(&rig, &frame);
    frame.wheel_detents = INFINITY;
    send(&rig, &frame);
    CHECK_EQ(rig.recorder.count, 0);
    frame.wheel_detents = 1.0f;
    send(&rig, &frame);
    expect_event(&rig, 0, EVENT_WHEEL, 120, 0);
}

static void the_returned_sources_name_the_device_that_spoke(void)
{
    struct rig rig;
    struct desktop_frame frame = quiet_frame();
    rig_init(&rig);
    press(&frame, DESKTOP_USAGE_A);
    CHECK_EQ(send(&rig, &frame), DESKTOP_SOURCE_KEYBOARD);
    frame.mouse_dy = 1;
    CHECK_EQ(send(&rig, &frame), DESKTOP_SOURCE_MOUSE);
    lift(&frame, DESKTOP_USAGE_A);
    CHECK_EQ(send(&rig, &frame), DESKTOP_SOURCE_MOUSE | DESKTOP_SOURCE_KEYBOARD);
}

int main(void)
{
    nothing_pressed_sends_nothing();
    letters_digits_and_function_keys_map_to_windows_keys();
    editing_and_punctuation_keys_follow_the_java_table();
    keys_without_a_java_mapping_are_ignored();
    one_key_goes_down_once_stays_silent_and_goes_up_once();
    many_keys_are_independent();
    two_usages_for_the_same_key_release_it_only_when_both_are_up();
    both_usages_down_in_one_frame_send_a_single_down();
    a_modifier_mask_without_side_keys_sends_the_left_keys();
    side_specific_keys_and_the_mask_for_one_modifier_send_it_once();
    all_seven_side_specific_modifier_usages_are_sent_and_the_windows_key_is_not();
    modifiers_go_down_before_keys_and_up_after_them();
    usage_zero_and_255_are_ignored_and_word_edges_work();
    every_usage_down_sends_each_key_once_and_release_lifts_them_all();
    keyboard_disconnect_lifts_every_held_key_and_a_reconnect_presses_again();
    release_sends_every_pending_up_once_and_forgets_carried_movement();
    release_on_a_fresh_input_does_nothing();
    relative_movement_is_sent_whole_and_zero_is_not_sent();
    fractional_movement_is_carried_for_each_axis_and_sign();
    an_unusable_sensitivity_falls_back_to_the_default();
    an_absurd_delta_is_bounded_not_undefined();
    each_button_has_a_down_edge_a_silent_hold_and_an_up_edge();
    several_buttons_and_extra_buttons_follow_the_java_mask();
    a_frame_sends_movement_then_buttons_then_the_wheel();
    mouse_disconnect_releases_held_buttons_and_ignores_stale_motion();
    whole_detents_are_multiplied_by_120_in_both_directions();
    a_fractional_wheel_accumulates_until_a_whole_unit_exists();
    a_huge_wheel_is_clamped_and_the_rest_is_sent_next_frame();
    a_negative_huge_wheel_is_clamped_symmetrically();
    a_non_finite_wheel_is_dropped();
    the_returned_sources_name_the_device_that_spoke();
    return check_finish("desktop_input");
}
