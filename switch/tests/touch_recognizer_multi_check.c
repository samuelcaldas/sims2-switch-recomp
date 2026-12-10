/* Host check for touch_recognizer, multi finger, scrolling, fling, back and controller rows
 * (tables T-M, T-L, T-B in the port map). Expected values come from TouchLayer.java. */
#include <math.h>

#include "touch_test_rig.h"

#define WORLD TOUCH_KIND_WORLD
#define UI TOUCH_KIND_UI

static void world_rig(struct rig *rig, uint32_t context, uint64_t tool)
{
    rig_init(rig);
    rig->context = context;
    rig->tool = tool;
    rig->default_kind = WORLD;
}

static void two_fingers(struct rig *rig, float x1, float x2, uint64_t second_at)
{
    rig_set(rig, 1, x1, 250);
    rig_step(rig, 0);
    rig_set(rig, 2, x2, 250);
    rig_step(rig, second_at);
}

static void check_pinch_zoom_event(void) /* rows M1 M2 */
{
    struct rig rig;
    world_rig(&rig, TOUCH_CONTEXT_TOWN, 0);
    two_fingers(&rig, 400, 600, 100);
    rig_clear_log(&rig);
    rig_set(&rig, 2, 700, 250);
    rig_step(&rig, 120);
    const struct touch_event *camera = rig_nth(&rig, TOUCH_EVENT_CAMERA, 0);
    CHECK(camera != &rig_missing);
    if (camera == &rig_missing)
        return;
    CHECK_NEAR(camera->zoom, log(300.0 / 200.0), 1e-5);
    CHECK_NEAR(camera->radians, 0.0, 1e-6);
    CHECK_NEAR(camera->pitch, 0.0, 1e-6);
    rig_set(&rig, 2, 1500, 250); /* huge spread clamps zoom to 1 */
    rig_step(&rig, 140);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_CAMERA, 1)->zoom, 1.0, 1e-6);
}

static void check_pinch_ignored_below_two_thresholds(void) /* row M3 */
{
    struct rig rig;
    world_rig(&rig, TOUCH_CONTEXT_TOWN, 0);
    two_fingers(&rig, 500, 515, 100); /* span 15 < 2 * 8 */
    rig_clear_log(&rig);
    rig_set(&rig, 2, 560, 250);
    rig_step(&rig, 120);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_CAMERA, 0)->zoom, 0.0, 1e-9);
    world_rig(&rig, TOUCH_CONTEXT_TOWN, 0);
    two_fingers(&rig, 500, 516, 100); /* span exactly 16 is allowed */
    rig_clear_log(&rig);
    rig_set(&rig, 2, 532, 250);
    rig_step(&rig, 120);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_CAMERA, 0)->zoom, log(2.0), 1e-5);
}

static void check_twist_and_pitch(void) /* rows M4 M5 */
{
    struct rig rig;
    world_rig(&rig, TOUCH_CONTEXT_TOWN, 0);
    two_fingers(&rig, 450, 550, 100);
    rig_clear_log(&rig);
    rig_set(&rig, 1, 500, 200);
    rig_set(&rig, 2, 500, 300);
    rig_step(&rig, 120);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_CAMERA, 0)->radians, M_PI / 2, 1e-5);
    world_rig(&rig, TOUCH_CONTEXT_TOWN, 0);
    two_fingers(&rig, 450, 550, 100);
    rig_clear_log(&rig);
    rig_set(&rig, 1, 450, 290);
    rig_set(&rig, 2, 550, 290);
    rig_step(&rig, 120);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_CAMERA, 0)->pitch, 40.0 / 500.0 * M_PI, 1e-5);
}

static void check_lifting_one_pinch_finger_keeps_panning(void) /* row M6 */
{
    struct rig rig;
    world_rig(&rig, TOUCH_CONTEXT_TOWN, 0);
    two_fingers(&rig, 400, 600, 100);
    rig_lift(&rig, 2);
    rig_step(&rig, 120);
    rig_clear_log(&rig);
    rig_set(&rig, 1, 430, 250);
    rig_step(&rig, 140);
    const struct touch_event *pan = rig_nth(&rig, TOUCH_EVENT_PAN, 0);
    CHECK(pan != &rig_missing);
    if (pan != &rig_missing) {
        CHECK_NEAR(pan->x, 0.4, 1e-6);
        CHECK_NEAR(pan->to_x, 0.43, 1e-6);
    }
}

static void three_fingers(struct rig *rig, uint64_t third_at)
{
    rig_set(rig, 1, 200, 250);
    rig_step(rig, 0);
    rig_set(rig, 2, 400, 250);
    rig_step(rig, 50);
    rig_set(rig, 3, 600, 250);
    rig_step(rig, third_at);
    rig_clear_log(rig);
}

static void move_three(struct rig *rig, float dx, float dy, uint64_t at)
{
    for (uint32_t id = 1; id <= 3; ++id)
        rig_set(rig, id, 200.0f * id + dx, 250 + dy);
    rig_step(rig, at);
}

static void check_floor_swipe_thresholds(void) /* rows M7 M8 M9 M10 */
{
    struct rig rig;
    world_rig(&rig, TOUCH_CONTEXT_LIVE, 0);
    three_fingers(&rig, 250);
    move_three(&rig, 0, -47.9f, 300);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_PAGE_UP, true), 0);
    move_three(&rig, 0, -48.0f, 320);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_PAGE_UP, true), 1);
    move_three(&rig, 0, -90.0f, 340); /* one floor per gesture */
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_PAGE_UP, true), 1);
    rig_step(&rig, 409);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_PAGE_UP, false), 0);
    rig_step(&rig, 410); /* released 90 ms after the press at 320 */
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_PAGE_UP, false), 1);
}

static void check_floor_swipe_direction_and_slant(void) /* rows M11 M12 M13 */
{
    struct rig rig;
    world_rig(&rig, TOUCH_CONTEXT_LIVE, 0);
    three_fingers(&rig, 100);
    move_three(&rig, 0, 60, 200);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_PAGE_DOWN, true), 1);
    world_rig(&rig, TOUCH_CONTEXT_LIVE, 0);
    three_fingers(&rig, 100);
    move_three(&rig, 24.5f, 48, 200); /* |dx| 24.5 > 48 * 0.5 */
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_KEY), 0);
    move_three(&rig, 24.0f, 48, 220); /* |dx| exactly half is allowed */
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_PAGE_DOWN, true), 1);
    world_rig(&rig, TOUCH_CONTEXT_LIVE, 0);
    three_fingers(&rig, 100);
    rig_set(&rig, 1, 200, 250 - 60);
    rig_set(&rig, 2, 400, 250 + 60);
    rig_set(&rig, 3, 600, 250 - 60);
    rig_step(&rig, 200);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_KEY), 0); /* mixed directions */
}

static void check_floor_swipe_window_is_250_ms(void) /* row M14 */
{
    struct rig rig;
    world_rig(&rig, TOUCH_CONTEXT_LIVE, 0);
    three_fingers(&rig, 251);
    move_three(&rig, 0, -60, 300);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_KEY), 0);
}

static void check_two_finger_chord_goes_back(void) /* rows M15 M16 M17 */
{
    struct rig rig;
    world_rig(&rig, TOUCH_CONTEXT_BUY, 3);
    two_fingers(&rig, 400, 600, 220);
    rig_clear_log(&rig);
    rig_lift(&rig, 2);
    rig_step(&rig, 300);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_H_HAND, true), 1);
    rig_step(&rig, 389);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_H_HAND, false), 0);
    rig_step(&rig, 390);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_H_HAND, false), 1);
    world_rig(&rig, TOUCH_CONTEXT_BUY, 3);
    two_fingers(&rig, 400, 600, 221); /* second finger one ms too late */
    rig_clear_log(&rig);
    rig_lift(&rig, 2);
    rig_step(&rig, 300);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_H_HAND, true), 0);
}

static void check_chord_expires_after_450_ms(void) /* row M18 */
{
    struct rig rig;
    world_rig(&rig, TOUCH_CONTEXT_BUY, 3);
    two_fingers(&rig, 400, 600, 220);
    rig_clear_log(&rig);
    rig_lift(&rig, 2);
    rig_step(&rig, 450);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_H_HAND, true), 1);
    world_rig(&rig, TOUCH_CONTEXT_BUY, 3);
    two_fingers(&rig, 400, 600, 220);
    rig_clear_log(&rig);
    rig_lift(&rig, 2);
    rig_step(&rig, 451);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_H_HAND, true), 0);
}

static void list_rig(struct rig *rig, uint32_t kind)
{
    rig_init(rig);
    rig->context = TOUCH_CONTEXT_TOWN;
    rig->default_kind = kind;
    rig->owner = 7;
    rig_set(rig, 1, 500, 100);
    rig_step(rig, 0);
}

static void drag_to(struct rig *rig, float y, uint64_t at)
{
    rig_set(rig, 1, 500, y);
    rig_step(rig, at);
}

static void check_list_scroll_wheel_steps(void) /* rows L1 L2 L3 */
{
    struct rig rig;
    list_rig(&rig, UI | TOUCH_KIND_SCROLL_LIST);
    drag_to(&rig, 129, 10);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_MOUSE_WHEEL), 0); /* 29 * 4 = 116 < 120 */
    drag_to(&rig, 130, 20);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_MOUSE_WHEEL), 1);
    CHECK_EQ(rig_nth(&rig, TOUCH_EVENT_MOUSE_WHEEL, 0)->amount, 120);
    drag_to(&rig, 100, 30); /* upward */
    CHECK_EQ(rig_nth(&rig, TOUCH_EVENT_MOUSE_WHEEL, 1)->amount, -120);
}

static void check_list_scroll_native_and_clamp(void) /* rows L4 L5 L6 */
{
    struct rig rig;
    list_rig(&rig, UI | TOUCH_KIND_SCROLL_LIST | TOUCH_KIND_NATIVE_SCROLL);
    drag_to(&rig, 163.9f, 10);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_SCROLL), 0); /* needs 64 px for a 256 step */
    drag_to(&rig, 164.5f, 20);
    const struct touch_event *scroll = rig_nth(&rig, TOUCH_EVENT_SCROLL, 0);
    CHECK(scroll != &rig_missing);
    if (scroll != &rig_missing) {
        CHECK_EQ(scroll->amount, 1);
        CHECK_EQ(scroll->context, TOUCH_CONTEXT_TOWN);
        CHECK_EQ(scroll->epoch, 1);
        CHECK_NEAR(scroll->x, 0.5, 1e-6);
    }
    list_rig(&rig, UI | TOUCH_KIND_SCROLL_LIST);
    drag_to(&rig, 1100, 10); /* 1000 px: clamps to 8 lines */
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_MOUSE_WHEEL), 8);
}

static void check_rejected_scroll_keeps_the_distance(void) /* row L7 */
{
    struct rig rig;
    list_rig(&rig, UI | TOUCH_KIND_SCROLL_LIST | TOUCH_KIND_NATIVE_SCROLL);
    rig.scroll_accepted = false;
    drag_to(&rig, 170, 10);
    drag_to(&rig, 171, 20);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_SCROLL), 2); /* kept: retried on the next move */
    rig.scroll_accepted = true;
    drag_to(&rig, 172, 30);
    CHECK(rig_count(&rig, TOUCH_EVENT_SCROLL) >= 3);
}

static void check_widget_swipe_steps(void) /* rows L8 L9 L10 */
{
    struct rig rig;
    list_rig(&rig, UI | TOUCH_KIND_SWIPE_HORIZONTAL);
    rig_set(&rig, 1, 531, 100);
    rig_step(&rig, 10);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_SCROLL), 0); /* 31 / 64 + 0.5 < 1 */
    rig_set(&rig, 1, 532, 100);
    rig_step(&rig, 20);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_SCROLL), 1);
    CHECK_EQ(rig_nth(&rig, TOUCH_EVENT_SCROLL, 0)->amount, 1);
    list_rig(&rig, UI | TOUCH_KIND_SWIPE_VERTICAL);
    drag_to(&rig, 80, 10); /* 20 px up / 40 + 0.5 = 1 step, negative */
    CHECK_EQ(rig_nth(&rig, TOUCH_EVENT_SCROLL, 0)->amount, -1);
}

static void check_swipe_disabled_by_preference(void) /* row L11 */
{
    struct rig rig;
    rig_init(&rig);
    rig.recognizer.config.ui_swipe_controls = false;
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI | TOUCH_KIND_SWIPE_HORIZONTAL;
    rig_set(&rig, 1, 500, 100);
    rig_step(&rig, 0);
    rig_set(&rig, 1, 600, 100);
    rig_step(&rig, 20);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_SCROLL), 0);
}

static void flick(struct rig *rig, float distance_per_step)
{
    list_rig(rig, UI | TOUCH_KIND_SCROLL_LIST);
    drag_to(rig, 100 + distance_per_step, 50);
    drag_to(rig, 100 + 2 * distance_per_step, 100);
    rig_lift(rig, 1);
    rig_step(rig, 110);
    rig_clear_log(rig);
}

static void check_fling_runs_and_ends(void) /* rows L12 L13 L14 */
{
    struct rig rig;
    flick(&rig, 100);
    for (uint64_t at = 142; at < 4000; at += 32)
        rig_step(&rig, at);
    int flings = rig_count(&rig, TOUCH_EVENT_FLING);
    CHECK(flings > 3);
    CHECK_EQ(rig_nth(&rig, TOUCH_EVENT_FLING, 0)->amount, 2); /* inertia lines are limited to 2 */
    CHECK_EQ(rig_nth(&rig, TOUCH_EVENT_FLING, 0)->owner, 7);
    for (uint64_t at = 4000; at < 8000; at += 32)
        rig_step(&rig, at);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_FLING), flings); /* ended by itself */
}

static void check_slow_release_does_not_fling(void) /* row L15 */
{
    struct rig rig;
    list_rig(&rig, UI | TOUCH_KIND_SCROLL_LIST);
    drag_to(&rig, 130, 50);
    rig_lift(&rig, 1);
    rig_step(&rig, 400); /* the last movement is older than the 100 ms velocity window */
    for (uint64_t at = 432; at < 1000; at += 32)
        rig_step(&rig, at);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_FLING), 0);
}

static void check_touch_stops_a_fling(void) /* row L16 */
{
    struct rig rig;
    flick(&rig, 100);
    rig_step(&rig, 142);
    rig_clear_log(&rig);
    rig_set(&rig, 1, 500, 300);
    rig_step(&rig, 150);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_STOP_FLING), 1);
    rig_lift(&rig, 1);
    rig_step(&rig, 180);
    rig_step(&rig, 400);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0); /* the stopping touch never clicks */
}

static void back_rig(struct rig *rig, uint32_t context, uint64_t tool, bool rewards)
{
    rig_init(rig);
    rig->context = context;
    rig->tool = tool;
    rig->rewards = rewards;
    rig_step(rig, 0);
    touch_recognizer_back(&rig->recognizer);
}

static void check_back_key_selection(void) /* rows B1..B8 */
{
    struct rig rig;
    back_rig(&rig, TOUCH_CONTEXT_TOWN, 0, false);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_ESCAPE, true), 1);
    back_rig(&rig, TOUCH_CONTEXT_BUY, 4, false);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_H_HAND, true), 1);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CLEAR_CATALOG), 0);
    back_rig(&rig, TOUCH_CONTEXT_BUY, 2, false);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_H_HAND, true), 1);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CLEAR_CATALOG), 1);
    back_rig(&rig, TOUCH_CONTEXT_BUY, 4, true);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_ESCAPE, true), 1);
    back_rig(&rig, TOUCH_CONTEXT_BUILD, 7, false);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_ESCAPE, true), 1);
    back_rig(&rig, TOUCH_CONTEXT_BUILD, 1, false);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_ESCAPE, true), 1);
}

static void check_back_from_options(void) /* rows B9 B10 B11 B12 */
{
    struct rig rig;
    back_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_LIVE, 0, false);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F1, true), 1);
    back_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_BUY, 0, false);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F2_BUY, true), 1);
    back_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_BUILD, 0, false);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F3_BUILD, true), 1);
    back_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_TOWN, 0, false);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_ESCAPE, true), 1);
    rig_init(&rig); /* the return context is remembered when Options opens over a world mode */
    rig.context = TOUCH_CONTEXT_BUY;
    rig_step(&rig, 0);
    rig.context = TOUCH_CONTEXT_OPTIONS;
    rig_step(&rig, 10);
    touch_recognizer_back(&rig.recognizer);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F2_BUY, true), 1);
}

static void check_back_key_release_after_90_ms(void) /* row B13 */
{
    struct rig rig;
    back_rig(&rig, TOUCH_CONTEXT_TOWN, 0, false);
    rig_step(&rig, 89);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_ESCAPE, false), 0);
    rig_step(&rig, 90);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_ESCAPE, false), 1);
}

static void check_blocked_releases_and_drops_touches(void) /* rows B14 B15 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI | TOUCH_KIND_HOLD_BUTTON;
    rig_set(&rig, 1, 100, 100);
    rig_step(&rig, 0);
    rig_step(&rig, 450);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
    touch_recognizer_set_blocked(&rig.recognizer, true);
    CHECK_EQ(rig_button_events(&rig, 0, false), 1);
    rig_clear_log(&rig);
    rig_lift(&rig, 1);
    rig_step(&rig, 500);
    rig_set(&rig, 1, 100, 100);
    rig_step(&rig, 600);
    CHECK_EQ(rig.log_count, 0);
    touch_recognizer_set_blocked(&rig.recognizer, false);
    rig_lift(&rig, 1);
    rig_step(&rig, 700);
    rig_set(&rig, 1, 100, 100);
    rig_step(&rig, 800);
    CHECK(rig.log_count > 0);
}

static void check_context_change_releases_a_held_button(void) /* row B16 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI | TOUCH_KIND_DRAGGABLE;
    rig_set(&rig, 1, 100, 100);
    rig_step(&rig, 0);
    rig_set(&rig, 1, 130, 100);
    rig_step(&rig, 20);
    CHECK_EQ(rig_button_events(&rig, 0, false), 0);
    rig.context = TOUCH_CONTEXT_LIVE;
    rig_step(&rig, 40);
    CHECK_EQ(rig_button_events(&rig, 0, false), 1);
}

static void check_controller_click(void) /* rows B17 B18 B19 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI;
    rig_step(&rig, 1000);
    touch_recognizer_controller_click(&rig.recognizer, 0.5f, 0.5f, false);
    rig_step(&rig, 1100);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
    rig_step(&rig, 1200); /* the left click is still pending until its 90 ms release */
    rig_clear_log(&rig);
    touch_recognizer_controller_click(&rig.recognizer, 0.5f, 0.5f, true);
    rig_step(&rig, 1300);
    CHECK_EQ(rig_button_events(&rig, 1, true), 1);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0);
    rig_clear_log(&rig);
    rig_set(&rig, 1, 100, 100); /* ignored while a finger is down */
    rig_step(&rig, 1400);
    rig_clear_log(&rig);
    touch_recognizer_controller_click(&rig.recognizer, 0.5f, 0.5f, false);
    rig_step(&rig, 1500);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_MOUSE_BUTTON), 0);
}

static void check_controller_key_and_scroll(void) /* rows B20 B21 B22 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI | TOUCH_KIND_NATIVE_SCROLL;
    touch_recognizer_controller_key(&rig.recognizer, 0x50);
    CHECK_EQ(rig_key_events(&rig, 0x50, true), 1);
    rig_step(&rig, 90);
    CHECK_EQ(rig_key_events(&rig, 0x50, false), 1);
    touch_recognizer_controller_scroll(&rig.recognizer, 0.3f, 0.4f, -1);
    CHECK_EQ(rig_nth(&rig, TOUCH_EVENT_SCROLL, 0)->amount, -1);
    rig.default_kind = UI;
    touch_recognizer_controller_scroll(&rig.recognizer, 0.3f, 0.4f, 2);
    CHECK_EQ(rig_nth(&rig, TOUCH_EVENT_MOUSE_WHEEL, 0)->amount, 240);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_MOUSE_WARP), 1);
}

/* Plus opens the game's Options with F5 and closes it like Back; L and R change floors; the pause key waits for a text field
 * (spec 2026-12-09 buttons, criteria 4 to 6). */
static struct rig *button_rig(struct rig *rig, uint32_t context)
{
    rig_init(rig);
    rig->context = context;
    rig->default_kind = TOUCH_KIND_WORLD;
    rig_step(rig, 1000);
    return rig;
}

static const uint32_t WORLD_MODES[] = {TOUCH_CONTEXT_TOWN, TOUCH_CONTEXT_LIVE, TOUCH_CONTEXT_BUY, TOUCH_CONTEXT_BUILD};
static const uint32_t LOT_MODES[] = {TOUCH_CONTEXT_LIVE, TOUCH_CONTEXT_BUY, TOUCH_CONTEXT_BUILD};
static const uint32_t OTHER_FLAGS[] = {TOUCH_CONTEXT_MODAL, TOUCH_CONTEXT_TEXT_FOCUS, TOUCH_CONTEXT_CAS, TOUCH_CONTEXT_CHOOSER,
                                       TOUCH_CONTEXT_LOADING, TOUCH_CONTEXT_LOT_INFO};

static int all_key_events(const struct rig *rig)
{
    int total = 0;
    for (int index = 0; index < rig->log_count; ++index)
        total += rig->log[index].kind == TOUCH_EVENT_KEY;
    return total;
}

static void check_controller_options_opens_the_panel_with_f5(void) /* criterion 4 */
{
    struct rig rig;
    for (size_t index = 0; index < sizeof WORLD_MODES / sizeof WORLD_MODES[0]; ++index) {
        button_rig(&rig, WORLD_MODES[index]);
        touch_recognizer_controller_options(&rig.recognizer);
        CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F5_OPTIONS, true), 1);
        CHECK_EQ(all_key_events(&rig), 1);
        rig_step(&rig, 1090); /* the tap lasts 90 ms like every key tap */
        CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F5_OPTIONS, false), 1);
    }
}

static void check_controller_options_closes_the_panel_like_back(void) /* criterion 4 */
{
    struct rig rig;
    button_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_LIVE);
    touch_recognizer_controller_options(&rig.recognizer);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F1, true), 1);
    button_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_BUY);
    touch_recognizer_controller_options(&rig.recognizer);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F2_BUY, true), 1);
    button_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_BUILD);
    touch_recognizer_controller_options(&rig.recognizer);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F3_BUILD, true), 1);
    button_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_TOWN);
    touch_recognizer_controller_options(&rig.recognizer);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_ESCAPE, true), 1);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F5_OPTIONS, true), 0); /* never F5 again while Options is open */
    rig_init(&rig); /* Options opened over Buy and the context lost the mode: the remembered one returns */
    rig.context = TOUCH_CONTEXT_BUY;
    rig_step(&rig, 0);
    rig.context = TOUCH_CONTEXT_OPTIONS;
    rig_step(&rig, 10);
    touch_recognizer_controller_options(&rig.recognizer);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F2_BUY, true), 1);
    CHECK_EQ(rig_key_events(&rig, TOUCH_VK_F5_OPTIONS, true), 0);
}

static void check_controller_options_does_nothing_elsewhere(void) /* criterion 4 */
{
    struct rig rig;
    for (size_t mode = 0; mode < sizeof WORLD_MODES / sizeof WORLD_MODES[0]; ++mode)
        for (size_t flag = 0; flag < sizeof OTHER_FLAGS / sizeof OTHER_FLAGS[0]; ++flag) {
            button_rig(&rig, WORLD_MODES[mode] | OTHER_FLAGS[flag]);
            touch_recognizer_controller_options(&rig.recognizer);
            CHECK_EQ(all_key_events(&rig), 0);
        }
    button_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_LIVE | TOUCH_CONTEXT_MODAL); /* a dialog over Options */
    touch_recognizer_controller_options(&rig.recognizer);
    CHECK_EQ(all_key_events(&rig), 0);
    button_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_TEXT_FOCUS); /* typing inside Options */
    touch_recognizer_controller_options(&rig.recognizer);
    CHECK_EQ(all_key_events(&rig), 0);
    button_rig(&rig, 0); /* no mode at all (loading screens) */
    touch_recognizer_controller_options(&rig.recognizer);
    CHECK_EQ(all_key_events(&rig), 0);
}

static void check_controller_options_and_floor_ignored_while_blocked_or_touched(void) /* criteria 4 and 5 */
{
    struct rig rig;
    button_rig(&rig, TOUCH_CONTEXT_LIVE);
    touch_recognizer_set_blocked(&rig.recognizer, true);
    touch_recognizer_controller_options(&rig.recognizer);
    touch_recognizer_controller_floor(&rig.recognizer, 1);
    CHECK_EQ(all_key_events(&rig), 0);
    button_rig(&rig, TOUCH_CONTEXT_LIVE);
    rig_set(&rig, 1, 100, 100); /* a finger is down: the touch owns the screen */
    rig_step(&rig, 1100);
    rig_clear_log(&rig);
    touch_recognizer_controller_options(&rig.recognizer);
    touch_recognizer_controller_floor(&rig.recognizer, -1);
    CHECK_EQ(all_key_events(&rig), 0);
    button_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_LIVE); /* closing Options is blocked too, as Back is */
    touch_recognizer_set_blocked(&rig.recognizer, true);
    touch_recognizer_controller_options(&rig.recognizer);
    CHECK_EQ(all_key_events(&rig), 0);
}

static void check_controller_floor_taps_the_page_keys_in_a_lot(void) /* criterion 5 */
{
    struct rig rig;
    for (size_t index = 0; index < sizeof LOT_MODES / sizeof LOT_MODES[0]; ++index) {
        button_rig(&rig, LOT_MODES[index]);
        touch_recognizer_controller_floor(&rig.recognizer, 1); /* R: one floor up, as the three-finger swipe up */
        CHECK_EQ(rig_key_events(&rig, TOUCH_VK_PAGE_UP, true), 1);
        CHECK_EQ(all_key_events(&rig), 1);
        rig_step(&rig, 1090);
        CHECK_EQ(rig_key_events(&rig, TOUCH_VK_PAGE_UP, false), 1);
        touch_recognizer_controller_floor(&rig.recognizer, -1); /* L: one floor down */
        CHECK_EQ(rig_key_events(&rig, TOUCH_VK_PAGE_DOWN, true), 1);
        CHECK_EQ(all_key_events(&rig), 3);
        touch_recognizer_controller_floor(&rig.recognizer, 5); /* any positive amount is up */
        rig_step(&rig, 1200);
        CHECK_EQ(rig_key_events(&rig, TOUCH_VK_PAGE_UP, true), 2);
    }
}

static void check_controller_floor_does_nothing_outside_a_lot(void) /* criterion 5 */
{
    struct rig rig;
    button_rig(&rig, TOUCH_CONTEXT_TOWN); /* the floor swipe is a lot gesture and so is this */
    touch_recognizer_controller_floor(&rig.recognizer, 1);
    touch_recognizer_controller_floor(&rig.recognizer, -1);
    CHECK_EQ(all_key_events(&rig), 0);
    for (size_t mode = 0; mode < sizeof LOT_MODES / sizeof LOT_MODES[0]; ++mode)
        for (size_t flag = 0; flag < sizeof OTHER_FLAGS / sizeof OTHER_FLAGS[0]; ++flag) {
            button_rig(&rig, LOT_MODES[mode] | OTHER_FLAGS[flag]);
            touch_recognizer_controller_floor(&rig.recognizer, 1);
            touch_recognizer_controller_floor(&rig.recognizer, -1);
            CHECK_EQ(all_key_events(&rig), 0);
        }
    button_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_LIVE);
    touch_recognizer_controller_floor(&rig.recognizer, 1);
    CHECK_EQ(all_key_events(&rig), 0);
    button_rig(&rig, TOUCH_CONTEXT_LIVE);
    touch_recognizer_controller_floor(&rig.recognizer, 0); /* no direction, no key */
    CHECK_EQ(all_key_events(&rig), 0);
}

/* Y cycles the game speed and R3 centres the camera on the active Sim, in Live only (spec 2026-12-10, criteria 2 and 3). The
 * keys are numbers on purpose: 0x31, 0x32, 0x33 are the keys 1, 2, 3 (Normal, Fast, Ultra) and 0x0D is Enter. */
static void press_speed(struct rig *rig) { touch_recognizer_controller_speed(&rig->recognizer); }
static void press_center(struct rig *rig) { touch_recognizer_controller_center(&rig->recognizer); }

static void check_controller_speed_cycles_the_three_speed_keys_in_live(void) /* criterion 2 */
{
    struct rig rig;
    static const uint32_t cycle[] = {0x32, 0x33, 0x31, 0x32, 0x33, 0x31, 0x32}; /* a fresh start is Normal: Fast comes first */
    button_rig(&rig, TOUCH_CONTEXT_LIVE);
    for (size_t index = 0; index < sizeof cycle / sizeof cycle[0]; ++index) {
        rig_clear_log(&rig);
        press_speed(&rig);
        CHECK_EQ(rig_key_events(&rig, cycle[index], true), 1);
        CHECK_EQ(all_key_events(&rig), 1);
        rig_step(&rig, 1100 + (uint64_t)index * 200); /* the tap lasts 90 ms like every key tap */
        CHECK_EQ(rig_key_events(&rig, cycle[index], false), 1);
    }
}

static void check_controller_speed_does_nothing_outside_live_and_does_not_advance(void) /* criterion 2 */
{
    struct rig rig;
    for (size_t mode = 0; mode < sizeof WORLD_MODES / sizeof WORLD_MODES[0]; ++mode) {
        if (WORLD_MODES[mode] == TOUCH_CONTEXT_LIVE)
            continue;
        button_rig(&rig, WORLD_MODES[mode]); /* Town, Buy and Build: the speed keys have no known meaning there */
        press_speed(&rig);
        CHECK_EQ(all_key_events(&rig), 0);
    }
    for (size_t flag = 0; flag < sizeof OTHER_FLAGS / sizeof OTHER_FLAGS[0]; ++flag) {
        button_rig(&rig, TOUCH_CONTEXT_LIVE | OTHER_FLAGS[flag]);
        press_speed(&rig);
        CHECK_EQ(all_key_events(&rig), 0);
    }
    button_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_LIVE);
    press_speed(&rig);
    CHECK_EQ(all_key_events(&rig), 0);
    button_rig(&rig, 0); /* no mode at all (loading screens) */
    press_speed(&rig);
    CHECK_EQ(all_key_events(&rig), 0);
    button_rig(&rig, TOUCH_CONTEXT_TOWN); /* one recogniser refused four times, then Live: the refusals did not advance the cycle */
    press_speed(&rig);
    rig.context = TOUCH_CONTEXT_LIVE | TOUCH_CONTEXT_MODAL;
    press_speed(&rig);
    rig.context = TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_LIVE;
    press_speed(&rig);
    rig.context = TOUCH_CONTEXT_BUY;
    press_speed(&rig);
    CHECK_EQ(all_key_events(&rig), 0);
    rig.context = TOUCH_CONTEXT_LIVE;
    press_speed(&rig);
    CHECK_EQ(rig_key_events(&rig, 0x32, true), 1); /* still the first step: Fast */
    CHECK_EQ(all_key_events(&rig), 1);
}

static void check_controller_speed_ignored_while_blocked_or_touched(void) /* criterion 2 */
{
    struct rig rig;
    button_rig(&rig, TOUCH_CONTEXT_LIVE);
    touch_recognizer_set_blocked(&rig.recognizer, true);
    press_speed(&rig);
    CHECK_EQ(all_key_events(&rig), 0);
    touch_recognizer_set_blocked(&rig.recognizer, false);
    press_speed(&rig);
    CHECK_EQ(rig_key_events(&rig, 0x32, true), 1); /* the blocked press did not advance the cycle */
    button_rig(&rig, TOUCH_CONTEXT_LIVE);
    rig_set(&rig, 1, 100, 100); /* a finger is down: the touch owns the screen */
    rig_step(&rig, 1100);
    rig_clear_log(&rig);
    press_speed(&rig);
    CHECK_EQ(all_key_events(&rig), 0);
    rig_lift(&rig, 1);
    rig_step(&rig, 1300);
    rig_clear_log(&rig);
    press_speed(&rig);
    CHECK_EQ(rig_key_events(&rig, 0x32, true), 1); /* nor did the press with a finger down */
}

static void check_controller_speed_restarts_when_the_player_leaves_the_lot(void) /* criterion 2 */
{
    struct rig rig;
    button_rig(&rig, TOUCH_CONTEXT_LIVE);
    press_speed(&rig); /* Fast */
    rig_step(&rig, 1200);
    press_speed(&rig); /* Ultra */
    rig_step(&rig, 1400);
    rig.context = TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_LIVE; /* Options and a dialog over the lot do not restart the cycle */
    rig_step(&rig, 1600);
    rig.context = TOUCH_CONTEXT_LIVE | TOUCH_CONTEXT_MODAL;
    rig_step(&rig, 1800);
    rig.context = TOUCH_CONTEXT_LIVE;
    rig_step(&rig, 2000);
    rig_clear_log(&rig);
    press_speed(&rig);
    CHECK_EQ(rig_key_events(&rig, 0x31, true), 1); /* Ultra goes on to Normal */
    rig_step(&rig, 2200);
    press_speed(&rig); /* Fast */
    rig_step(&rig, 2400);
    rig.context = TOUCH_CONTEXT_TOWN; /* the player leaves the lot for the neighbourhood... */
    rig_step(&rig, 2600);
    rig.context = TOUCH_CONTEXT_LIVE;
    rig_step(&rig, 2800);
    rig_clear_log(&rig);
    press_speed(&rig);
    CHECK_EQ(rig_key_events(&rig, 0x32, true), 1); /* ...and the cycle starts again: Fast, not Ultra */
    rig_step(&rig, 3000);
    press_speed(&rig); /* Ultra */
    rig_step(&rig, 3200);
    rig.context = TOUCH_CONTEXT_CAS; /* Create-a-Sim leaves the lot as well */
    rig_step(&rig, 3400);
    rig.context = TOUCH_CONTEXT_LIVE;
    rig_step(&rig, 3600);
    rig_clear_log(&rig);
    press_speed(&rig);
    CHECK_EQ(rig_key_events(&rig, 0x32, true), 1);
}

static void check_controller_center_taps_enter_in_live_only(void) /* criterion 3 */
{
    struct rig rig;
    button_rig(&rig, TOUCH_CONTEXT_LIVE);
    press_center(&rig);
    CHECK_EQ(rig_key_events(&rig, 0x0D, true), 1);
    CHECK_EQ(all_key_events(&rig), 1);
    rig_step(&rig, 1090); /* the tap lasts 90 ms like every key tap */
    CHECK_EQ(rig_key_events(&rig, 0x0D, false), 1);
    press_center(&rig); /* no state: every press is a tap */
    rig_step(&rig, 1300);
    CHECK_EQ(rig_key_events(&rig, 0x0D, true), 2);
    for (size_t mode = 0; mode < sizeof WORLD_MODES / sizeof WORLD_MODES[0]; ++mode) {
        if (WORLD_MODES[mode] == TOUCH_CONTEXT_LIVE)
            continue;
        button_rig(&rig, WORLD_MODES[mode]); /* Town has no active Sim, Buy and Build are not where the pad looks for one */
        press_center(&rig);
        CHECK_EQ(all_key_events(&rig), 0);
    }
    for (size_t flag = 0; flag < sizeof OTHER_FLAGS / sizeof OTHER_FLAGS[0]; ++flag) {
        button_rig(&rig, TOUCH_CONTEXT_LIVE | OTHER_FLAGS[flag]); /* Enter would confirm a dialog or be typed into a field */
        press_center(&rig);
        CHECK_EQ(all_key_events(&rig), 0);
    }
    button_rig(&rig, TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_LIVE);
    press_center(&rig);
    CHECK_EQ(all_key_events(&rig), 0);
    button_rig(&rig, 0);
    press_center(&rig);
    CHECK_EQ(all_key_events(&rig), 0);
}

static void check_controller_center_ignored_while_blocked_or_touched(void) /* criterion 3 */
{
    struct rig rig;
    button_rig(&rig, TOUCH_CONTEXT_LIVE);
    touch_recognizer_set_blocked(&rig.recognizer, true);
    press_center(&rig);
    CHECK_EQ(all_key_events(&rig), 0);
    button_rig(&rig, TOUCH_CONTEXT_LIVE);
    rig_set(&rig, 1, 100, 100);
    rig_step(&rig, 1100);
    rig_clear_log(&rig);
    press_center(&rig);
    CHECK_EQ(all_key_events(&rig), 0);
}

static void check_controller_key_waits_for_a_text_field(void) /* criterion 6 */
{
    struct rig rig;
    button_rig(&rig, TOUCH_CONTEXT_LIVE | TOUCH_CONTEXT_TEXT_FOCUS); /* a Sim is being named */
    touch_recognizer_controller_key(&rig.recognizer, 0x50);
    CHECK_EQ(all_key_events(&rig), 0);
    rig.context = TOUCH_CONTEXT_LIVE; /* the field lost the focus */
    touch_recognizer_controller_key(&rig.recognizer, 0x50);
    CHECK_EQ(rig_key_events(&rig, 0x50, true), 1);
    button_rig(&rig, TOUCH_CONTEXT_LIVE);
    touch_recognizer_set_blocked(&rig.recognizer, true);
    touch_recognizer_controller_key(&rig.recognizer, 0x50);
    CHECK_EQ(all_key_events(&rig), 0);
}

/* The D-pad pans the camera except over a list, where it keeps scrolling (spec 2026-12-09, criteria 5 and 6). */
static struct rig *pan_rig(struct rig *rig, uint32_t kind)
{
    rig_init(rig);
    rig->context = TOUCH_CONTEXT_TOWN;
    rig->default_kind = kind;
    rig_step(rig, 1000);
    return rig;
}

static void check_controller_pan_reaches_the_camera(void)
{
    struct rig rig;
    pan_rig(&rig, TOUCH_KIND_WORLD);
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f, -0.01f, 0.02f);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 1);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_CAMERA, 0)->dx, -0.01, 1e-9);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_CAMERA, 0)->dy, 0.02, 1e-9);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_CAMERA, 0)->radians, 0.0, 0.0); /* a pan only moves the camera */
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_CAMERA, 0)->zoom, 0.0, 0.0);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_CAMERA, 0)->pitch, 0.0, 0.0);
    pan_rig(&rig, TOUCH_KIND_UI); /* plain original UI under the pointer: the camera still pans */
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f, 0.01f, 0.0f);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 1);
}

static void check_controller_pan_leaves_lists_to_the_scroll(void)
{
    struct rig rig;
    pan_rig(&rig, TOUCH_KIND_UI | TOUCH_KIND_NATIVE_SCROLL);
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f, 0.0f, 0.02f);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 0);
    pan_rig(&rig, TOUCH_KIND_UI | TOUCH_KIND_CATALOG_BIT);
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f, 0.0f, 0.02f);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 0);
    pan_rig(&rig, TOUCH_KIND_UI | TOUCH_KIND_SCROLL_LIST); /* a list a finger drag scrolls: the D-pad scrolls it too */
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f, 0.0f, 0.02f);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 0);
    pan_rig(&rig, TOUCH_KIND_UI | TOUCH_KIND_DRAGGABLE | TOUCH_KIND_PAN_BACKGROUND); /* other UI bits do not make a list */
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f, 0.0f, 0.02f);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 1);
}

static void check_controller_pan_ignored_while_blocked_or_touched(void)
{
    struct rig rig;
    pan_rig(&rig, TOUCH_KIND_WORLD);
    touch_recognizer_set_blocked(&rig.recognizer, true);
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f, 0.0f, 0.02f);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 0);
    pan_rig(&rig, TOUCH_KIND_WORLD);
    rig_set(&rig, 1, 100, 100); /* a finger is down: the touch owns the camera */
    rig_step(&rig, 1100);
    rig_clear_log(&rig);
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f, 0.0f, 0.02f);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 0);
}

static void check_controller_pan_asks_the_world_once_per_gesture(void) /* criterion 6 */
{
    struct rig rig;
    CHECK_EQ(TOUCH_PAN_GATE_GAP_MS, 100);
    CHECK_NEAR(TOUCH_PAN_GATE_MOVE, 0.02, 1e-9);
    pan_rig(&rig, TOUCH_KIND_WORLD);
    for (uint64_t at = 1008; at <= 1080; at += 8) { /* a held D-pad: one event per 8 ms tick */
        rig_step(&rig, at);
        touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f, 0.0f, 0.002f);
    }
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 10);
    CHECK_EQ(rig.hit_calls, 1); /* the pick is a round trip to the game thread: asked once */
    rig_step(&rig, 1088);
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f + 0.015f, 0.0f, 0.002f); /* small drift: same answer */
    CHECK_EQ(rig.hit_calls, 1);
    rig_step(&rig, 1096);
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f + 0.03f, 0.0f, 0.002f); /* moved: ask again */
    CHECK_EQ(rig.hit_calls, 2);
    rig_step(&rig, 1104);
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f + 0.03f, 0.0f, 0.002f);
    CHECK_EQ(rig.hit_calls, 2);
    rig_step(&rig, 1300); /* the D-pad was let go and pressed again */
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f + 0.03f, 0.0f, 0.002f);
    CHECK_EQ(rig.hit_calls, 3);
}

static void check_controller_pan_follows_the_pointer_onto_and_off_a_list(void)
{
    struct rig rig;
    pan_rig(&rig, TOUCH_KIND_WORLD);
    rig_region(&rig, 0.0f, 0.0f, 0.5f, 1.0f, TOUCH_KIND_UI | TOUCH_KIND_NATIVE_SCROLL);
    rig_step(&rig, 1008);
    touch_recognizer_controller_pan(&rig.recognizer, 0.8f, 0.4f, 0.0f, 0.002f); /* world: pans */
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 1);
    rig_step(&rig, 1016);
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f, 0.0f, 0.002f); /* the stick moved the pointer onto the list */
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 1);
    rig_step(&rig, 1024);
    touch_recognizer_controller_pan(&rig.recognizer, 0.3f, 0.4f, 0.0f, 0.002f); /* still the list: the answer is kept */
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 1);
    CHECK_EQ(rig.hit_calls, 2);
    rig_step(&rig, 1032);
    touch_recognizer_controller_pan(&rig.recognizer, 0.8f, 0.4f, 0.0f, 0.002f); /* and off it again */
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CAMERA), 2);
}

static void check_invalid_frames_and_many_touches(void) /* rows B23 B24 B25 */
{
    struct rig rig;
    world_rig(&rig, TOUCH_CONTEXT_TOWN, 0);
    rig.frame.touch_count = INPUT_FRAME_MAX_TOUCH_POINTS + 1;
    CHECK_EQ(touch_recognizer_update(&rig.recognizer, &rig.frame), INPUT_FRAME_FULL);
    CHECK_EQ(rig.log_count, 0);
    input_frame_clear(&rig.frame, 0);
    for (uint32_t id = 0; id < INPUT_FRAME_MAX_TOUCH_POINTS; ++id)
        rig_set(&rig, id, 50.0f + 40.0f * id, 100);
    rig_step(&rig, 10);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_MOUSE_BUTTON), 0);
    input_frame_clear(&rig.frame, 20);
    rig_step(&rig, 20);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_PAN), 0);
}

static void check_time_going_backwards_is_clamped(void) /* row B26 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI;
    rig_set(&rig, 1, 100, 100);
    rig_step(&rig, 1000);
    rig_lift(&rig, 1);
    rig.frame.timestamp_ms = 900;
    touch_recognizer_update(&rig.recognizer, &rig.frame);
    touch_recognizer_tick(&rig.recognizer, 1049);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0); /* press due 50 ms after the clamped 1000 */
    touch_recognizer_tick(&rig.recognizer, 1050);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
}

int main(void)
{
    check_pinch_zoom_event();
    check_pinch_ignored_below_two_thresholds();
    check_twist_and_pitch();
    check_lifting_one_pinch_finger_keeps_panning();
    check_floor_swipe_thresholds();
    check_floor_swipe_direction_and_slant();
    check_floor_swipe_window_is_250_ms();
    check_two_finger_chord_goes_back();
    check_chord_expires_after_450_ms();
    check_list_scroll_wheel_steps();
    check_list_scroll_native_and_clamp();
    check_rejected_scroll_keeps_the_distance();
    check_widget_swipe_steps();
    check_swipe_disabled_by_preference();
    check_fling_runs_and_ends();
    check_slow_release_does_not_fling();
    check_touch_stops_a_fling();
    check_back_key_selection();
    check_back_from_options();
    check_back_key_release_after_90_ms();
    check_blocked_releases_and_drops_touches();
    check_context_change_releases_a_held_button();
    check_controller_click();
    check_controller_key_and_scroll();
    check_controller_key_waits_for_a_text_field();
    check_controller_options_opens_the_panel_with_f5();
    check_controller_options_closes_the_panel_like_back();
    check_controller_options_does_nothing_elsewhere();
    check_controller_options_and_floor_ignored_while_blocked_or_touched();
    check_controller_floor_taps_the_page_keys_in_a_lot();
    check_controller_floor_does_nothing_outside_a_lot();
    check_controller_speed_cycles_the_three_speed_keys_in_live();
    check_controller_speed_does_nothing_outside_live_and_does_not_advance();
    check_controller_speed_ignored_while_blocked_or_touched();
    check_controller_speed_restarts_when_the_player_leaves_the_lot();
    check_controller_center_taps_enter_in_live_only();
    check_controller_center_ignored_while_blocked_or_touched();
    check_controller_pan_reaches_the_camera();
    check_controller_pan_leaves_lists_to_the_scroll();
    check_controller_pan_ignored_while_blocked_or_touched();
    check_controller_pan_asks_the_world_once_per_gesture();
    check_controller_pan_follows_the_pointer_onto_and_off_a_list();
    check_invalid_frames_and_many_touches();
    check_time_going_backwards_is_clamped();
    return check_finish("touch_recognizer_multi");
}
