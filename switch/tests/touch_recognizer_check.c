/* Host check for touch_recognizer, single finger rows (table T-S in the port map).
 * Expected values come from reading TouchLayer.java, not from the C implementation. */
#include "touch_test_rig.h"

#define UI TOUCH_KIND_UI
#define WORLD TOUCH_KIND_WORLD

static void tap_down(struct rig *rig, float x, float y, uint64_t at)
{
    rig_set(rig, 1, x, y);
    rig_step(rig, at);
}

static void tap_up(struct rig *rig, uint64_t at)
{
    rig_lift(rig, 1);
    rig_step(rig, at);
}

static void check_ui_tap_click_timing(void) /* rows S1 S2 S3 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI;
    tap_down(&rig, 100, 100, 1000);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_MOUSE_WARP), 1);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_MOUSE_WARP, 0)->x, 0.1, 1e-6);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_MOUSE_WARP, 0)->y, 0.2, 1e-6);
    tap_up(&rig, 1100);
    rig_step(&rig, 1149);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0);
    rig_step(&rig, 1150);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
    rig_step(&rig, 1239);
    CHECK_EQ(rig_button_events(&rig, 0, false), 0);
    rig_step(&rig, 1240);
    CHECK_EQ(rig_button_events(&rig, 0, false), 1);
}

static void check_tap_limit_is_strictly_below_450(void) /* row S4 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI;
    tap_down(&rig, 100, 100, 0);
    tap_up(&rig, 449);
    rig_step(&rig, 600);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
    CHECK_EQ(rig_button_events(&rig, 1, true), 0);
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI;
    tap_down(&rig, 100, 100, 0);
    tap_up(&rig, 450); /* the 450 ms long press fires first: a right click, never a left click */
    rig_step(&rig, 600);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0);
    CHECK_EQ(rig_button_events(&rig, 1, true), 1);
    CHECK_EQ(rig_button_events(&rig, 1, false), 1);
}

static void check_long_press_fires_at_450_not_449(void) /* row S5 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI;
    tap_down(&rig, 100, 100, 0);
    rig_step(&rig, 449);
    CHECK_EQ(rig_button_events(&rig, 1, true), 0);
    rig_step(&rig, 450);
    CHECK_EQ(rig_button_events(&rig, 1, true), 1);
    tap_up(&rig, 460);
    rig_step(&rig, 700);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0); /* longPressed suppresses the tap click */
}

static void check_slop_boundary(void) /* rows S6 S7 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI;
    tap_down(&rig, 100, 100, 0);
    rig_set(&rig, 1, 108, 100); /* exactly 8 dp: not a drag */
    rig_step(&rig, 20);
    tap_up(&rig, 40);
    rig_step(&rig, 200);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI;
    tap_down(&rig, 100, 100, 0);
    rig_set(&rig, 1, 108.01f, 100); /* just beyond: a drag, no click */
    rig_step(&rig, 20);
    tap_up(&rig, 40);
    rig_step(&rig, 200);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0);
}

static void check_moved_and_returned_is_not_a_tap(void) /* row S8 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI;
    tap_down(&rig, 100, 100, 0);
    rig_set(&rig, 1, 130, 100);
    rig_step(&rig, 20);
    rig_set(&rig, 1, 100, 100);
    rig_step(&rig, 40);
    tap_up(&rig, 60);
    rig_step(&rig, 300);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0);
}

static void check_density_scales_the_slop(void) /* row S6 at density 1.5 */
{
    struct rig rig;
    rig_init_density(&rig, 1.5f);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI;
    tap_down(&rig, 100, 100, 0);
    rig_set(&rig, 1, 112, 100); /* 12 px == 8 dp * 1.5 */
    rig_step(&rig, 20);
    tap_up(&rig, 40);
    rig_step(&rig, 200);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
}

static void check_more_button_long_press_opens_cheats(void) /* row S9 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI | TOUCH_KIND_MORE_BUTTON;
    tap_down(&rig, 100, 100, 0);
    rig_step(&rig, 450);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CHEATS_REQUESTED), 1);
    tap_up(&rig, 500);
    rig_step(&rig, 700);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0);
    CHECK_EQ(rig_button_events(&rig, 1, true), 0);
}

static void check_more_button_tap_shows_hint_after_click(void) /* row S10 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI | TOUCH_KIND_MORE_BUTTON;
    tap_down(&rig, 100, 100, 0);
    tap_up(&rig, 100);
    rig_step(&rig, 300);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_CHEAT_MENU_HINT), 1);
}

static void check_catalog_long_press_requests_info(void) /* row S11 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_BUY;
    rig.default_kind = UI | TOUCH_KIND_CATALOG_BIT;
    tap_down(&rig, 250, 125, 0);
    rig_step(&rig, 450);
    const struct touch_event *info = rig_nth(&rig, TOUCH_EVENT_CATALOG_INFO, 0);
    CHECK(info != &rig_missing);
    if (info == &rig_missing)
        return;
    CHECK_NEAR(info->x, 0.25, 1e-6);
    CHECK_NEAR(info->y, 0.25, 1e-6);
    CHECK_EQ(info->context, TOUCH_CONTEXT_BUY);
    CHECK_EQ(info->epoch, 1);
}

static void check_hold_button_is_held_until_release(void) /* row S12 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI | TOUCH_KIND_HOLD_BUTTON;
    tap_down(&rig, 100, 100, 0);
    rig_step(&rig, 450);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
    CHECK_EQ(rig_button_events(&rig, 0, false), 0);
    tap_up(&rig, 900);
    CHECK_EQ(rig_button_events(&rig, 0, false), 1);
}

static void check_draggable_ui_captures_the_mouse(void) /* row S13 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI | TOUCH_KIND_DRAGGABLE;
    tap_down(&rig, 100, 100, 0);
    rig_set(&rig, 1, 120, 100);
    rig_step(&rig, 20);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
    rig_set(&rig, 1, 150, 110);
    rig_step(&rig, 40);
    const struct touch_event *last = &rig.log[rig.log_count - 1];
    CHECK_EQ(last->kind, TOUCH_EVENT_MOUSE_MOVE);
    CHECK_NEAR(last->x, 0.15, 1e-6);
    tap_up(&rig, 60);
    CHECK_EQ(rig_button_events(&rig, 0, false), 1);
}

static void check_drag_step_offsets_capture(void) /* row S14 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = UI | TOUCH_KIND_DRAGGABLE | (5u << TOUCH_KIND_DRAG_STEP_SHIFT);
    tap_down(&rig, 100, 100, 0);
    rig_set(&rig, 1, 120, 100);
    rig_step(&rig, 20);
    const struct touch_event *extra = rig_nth(&rig, TOUCH_EVENT_MOUSE_MOVE, 1);
    CHECK(extra != &rig_missing);
    if (extra != &rig_missing)
        CHECK_NEAR(extra->x, 0.105, 1e-6); /* down x 100 + step 5 * scale 1 */
}

static void check_world_one_finger_pans_camera(void) /* rows S15 S16 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = WORLD;
    tap_down(&rig, 100, 100, 0);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_MOUSE_WARP), 0); /* navigation never warps */
    CHECK(rig_nth(&rig, TOUCH_EVENT_CAMERA_CONTACT, 0)->down);
    rig_set(&rig, 1, 130, 100);
    rig_step(&rig, 20);
    const struct touch_event *pan = rig_nth(&rig, TOUCH_EVENT_PAN, 0);
    CHECK(pan != &rig_missing);
    if (pan == &rig_missing)
        return;
    CHECK_NEAR(pan->x, 0.1, 1e-6);
    CHECK_NEAR(pan->to_x, 0.13, 1e-6);
    rig_set(&rig, 1, 140, 120);
    rig_step(&rig, 40);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_PAN), 2);
    tap_up(&rig, 60);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_PAN), 2); /* zero final delta sends nothing */
    CHECK(!rig.log[rig.log_count - 1].down);
    CHECK_EQ(rig.log[rig.log_count - 1].kind, TOUCH_EVENT_CAMERA_CONTACT);
}

static void check_pan_blocked_by_blocker_context(void) /* row S17 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = WORLD;
    tap_down(&rig, 100, 100, 0);
    rig.context = TOUCH_CONTEXT_TOWN | TOUCH_CONTEXT_MODAL;
    rig_set(&rig, 1, 200, 100);
    rig_step(&rig, 20);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_PAN), 0);
}

static void check_world_tap_clicks_validated_target(void) /* row S18 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = WORLD;
    tap_down(&rig, 100, 100, 0);
    tap_up(&rig, 100);
    rig_step(&rig, 400);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
    CHECK_EQ(rig_button_events(&rig, 0, false), 1);
}

static void check_world_tap_dropped_when_tool_changes(void) /* row S19 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_BUILD;
    rig.tool = 3;
    rig.default_kind = WORLD;
    tap_down(&rig, 100, 100, 0);
    tap_up(&rig, 100);
    rig.tool = 4; /* validate() requires the tool token of the press to match */
    rig_step(&rig, 400);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0);
}

static void check_live_tap_target_counts(void) /* rows S20 S21 S22 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_LIVE;
    rig.default_kind = WORLD;
    tap_down(&rig, 100, 100, 0);
    tap_up(&rig, 100);
    rig_step(&rig, 400);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0); /* 0 targets: nothing */
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_LIVE;
    rig.default_kind = WORLD;
    rig.target_count = 1;
    rig.targets[0] = (struct touch_world_target){300, 200, 300, 200, 5, {0}, 0};
    tap_down(&rig, 100, 100, 0);
    tap_up(&rig, 100);
    rig_step(&rig, 400);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1); /* 1 target: clicked at the target */
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_MOUSE_MOVE, 0)->x, 0.3, 1e-6);
    CHECK_NEAR(rig_nth(&rig, TOUCH_EVENT_MOUSE_MOVE, 0)->y, 0.4, 1e-6);
}

static void check_live_tap_with_many_targets_opens_chooser(void) /* rows S23 S24 S25 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_LIVE;
    rig.default_kind = WORLD;
    rig.target_count = 2;
    rig.targets[0] = (struct touch_world_target){300, 200, 300, 200, 5, {0}, 0};
    rig.targets[1] = (struct touch_world_target){600, 300, 600, 300, -1, {0}, 0};
    tap_down(&rig, 100, 100, 0);
    tap_up(&rig, 100);
    rig_step(&rig, 400);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_TARGET_CHOOSER), 1);
    CHECK_EQ(rig_nth(&rig, TOUCH_EVENT_TARGET_CHOOSER, 0)->count, 2);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0);
    CHECK(touch_recognizer_choose_target(&rig.recognizer, &rig.targets[1]));
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
    CHECK_EQ(rig_button_events(&rig, 0, false), 1); /* released at once, no 90 ms wait */
    rig_clear_log(&rig);
    rig.confirm_result = false;
    CHECK(!touch_recognizer_choose_target(&rig.recognizer, &rig.targets[0]));
    CHECK_EQ(rig_nth(&rig, TOUCH_EVENT_NOTICE, 0)->notice, TOUCH_NOTICE_TARGET_CHANGED);
}

static void check_world_in_non_navigation_asks_for_a_tool(void) /* row S26 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_BUY;
    rig.tool = 0;
    rig.default_kind = WORLD;
    tap_down(&rig, 100, 100, 0);
    CHECK_EQ(rig_nth(&rig, TOUCH_EVENT_NOTICE, 0)->notice, TOUCH_NOTICE_CHOOSE_TOOL);
    tap_up(&rig, 50);
    rig_step(&rig, 300);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0);
}

static void check_object_tool_fails_safe(void) /* row S27 (NOT PORTED preview) */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_BUY;
    rig.tool = TOUCH_TOOL_OBJECT;
    rig.default_kind = WORLD;
    tap_down(&rig, 100, 100, 0);
    tap_up(&rig, 50);
    rig_step(&rig, 300);
    CHECK_EQ(rig_button_events(&rig, 0, true), 0);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_PAN), 0);
}

static void check_pie_rows(void) /* rows S28 S29 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_LIVE;
    rig.default_kind = UI | TOUCH_KIND_PIE_DISMISS;
    tap_down(&rig, 100, 100, 0);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_MOUSE_WARP), 0); /* no warp: it would highlight an item */
    rig_step(&rig, 600); /* no long press either */
    CHECK_EQ(rig_button_events(&rig, 1, true), 0);
    tap_up(&rig, 700); /* a slow tap still clicks */
    rig_step(&rig, 900);
    CHECK_EQ(rig_button_events(&rig, 0, true), 1);
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_LIVE;
    rig.default_kind = UI | TOUCH_KIND_PIE_ITEM;
    tap_down(&rig, 100, 100, 0);
    rig_step(&rig, 600);
    CHECK_EQ(rig_button_events(&rig, 1, true), 0); /* PIE_ITEM never long presses */
}

static void check_nothing_picked_is_consumed(void) /* row S30 */
{
    struct rig rig;
    rig_init(&rig);
    rig.context = TOUCH_CONTEXT_TOWN;
    rig.default_kind = 0;
    tap_down(&rig, 100, 100, 0);
    tap_up(&rig, 50);
    rig_step(&rig, 300);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_MOUSE_BUTTON), 0);
    CHECK_EQ(rig_count(&rig, TOUCH_EVENT_MOUSE_WARP), 0);
}

int main(void)
{
    check_ui_tap_click_timing();
    check_tap_limit_is_strictly_below_450();
    check_long_press_fires_at_450_not_449();
    check_slop_boundary();
    check_moved_and_returned_is_not_a_tap();
    check_density_scales_the_slop();
    check_more_button_long_press_opens_cheats();
    check_more_button_tap_shows_hint_after_click();
    check_catalog_long_press_requests_info();
    check_hold_button_is_held_until_release();
    check_draggable_ui_captures_the_mouse();
    check_drag_step_offsets_capture();
    check_world_one_finger_pans_camera();
    check_pan_blocked_by_blocker_context();
    check_world_tap_clicks_validated_target();
    check_world_tap_dropped_when_tool_changes();
    check_live_tap_target_counts();
    check_live_tap_with_many_targets_opens_chooser();
    check_world_in_non_navigation_asks_for_a_tool();
    check_object_tool_fails_safe();
    check_pie_rows();
    check_nothing_picked_is_consumed();
    return check_finish("touch_recognizer");
}
