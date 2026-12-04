/* touch_recognizer: the first finger lands (ACTION_DOWN of TouchLayer). */
#include "touch_internal.h"

#define BLOCK_MASK (TOUCH_CONTEXT_BLOCKERS | TOUCH_CONTEXT_CAS | TOUCH_CONTEXT_TEXT_FOCUS)

static bool class_is(const struct touch_recognizer *recognizer, uint32_t value)
{
    return (recognizer->origin_kind & TOUCH_KIND_CLASS_MASK) == value;
}

static void begin_gesture(struct touch_recognizer *recognizer, uint32_t id, float x, float y)
{
    struct touch_world *world = &recognizer->world;
    struct touch_flags *flag = &recognizer->flag;
    recognizer->origin_context = recognizer->context;
    recognizer->origin_token = recognizer->token;
    recognizer->pointer = id;
    recognizer->second = TOUCH_NO_POINTER;
    recognizer->origin_size = world->game_size(world->user);
    recognizer->origin_epoch = world->layout_epoch(world->user);
    recognizer->origin_width = recognizer->config.width;
    recognizer->origin_height = recognizer->config.height;
    recognizer->gesture_x = recognizer->last_x = x;
    recognizer->gesture_y = recognizer->last_y = y;
    recognizer->scroll_owner = world->scroll_owner(world->user);
    flag->tap_moved = flag->chooser_paged = flag->floor_swipe = flag->floor_done = false;
    flag->dragging = flag->consumed = flag->multi = flag->long_pressed = flag->camera = false;
    flag->ui_pan = flag->cancel_tap = flag->single_camera = false;
    recognizer->scroll_rest = 0;
    flag->stream = true;
}

static void pick_origin(struct touch_recognizer *recognizer, float x, float y)
{
    struct touch_world *world = &recognizer->world;
    struct touch_pick pick = {0, 0, 0};
    float width = (float)recognizer->config.width, height = (float)recognizer->config.height;
    bool picked = world->ui_pick(world->user, x / width, y / height,
                                 TOUCH_UI_PICK_DP * recognizer->config.density / width, &pick);
    recognizer->origin_kind = picked ? pick.kind : 0;
    recognizer->context = world->context(world->user);
    touch_sync_tool_token(recognizer, world->tool_token(world->user));
    recognizer->down_x = picked ? pick.x * width : x;
    recognizer->down_y = picked ? pick.y * height : y;
}

static bool down_early_exit(struct touch_recognizer *recognizer, bool stop_only)
{
    struct touch_flags *flag = &recognizer->flag;
    if (stop_only) {
        touch_camera_contact(recognizer, false);
        flag->consumed = true;
        return true;
    }
    if (!class_is(recognizer, TOUCH_KIND_UI) && !class_is(recognizer, TOUCH_KIND_WORLD)) {
        flag->consumed = true;
        return true;
    }
    if ((recognizer->origin_kind & TOUCH_KIND_PIE_DISMISS) != 0)
        return true;
    if (class_is(recognizer, TOUCH_KIND_WORLD) && !touch_navigation(recognizer)
        && (recognizer->tool < 2 || recognizer->token == 0)) {
        flag->consumed = true;
        touch_emit_notice(recognizer, TOUCH_NOTICE_CHOOSE_TOOL);
        return true;
    }
    return false;
}

void touch_on_down(struct touch_recognizer *recognizer, uint32_t id)
{
    struct touch_contact *contact = touch_find_contact(recognizer, id);
    struct touch_flags *flag = &recognizer->flag;
    bool stop_only, hud_background;
    if (recognizer->pending.active) {
        if ((recognizer->pending.kind & TOUCH_KIND_CLASS_MASK) == TOUCH_KIND_UI)
            touch_click_finish_ui(recognizer);
        else
            touch_release_all(recognizer);
    }
    if (flag->blocked)
        return;
    if (recognizer->pointer != TOUCH_NO_POINTER)
        touch_release_all(recognizer);
    stop_only = flag->flinging;
    touch_stop_fling(recognizer);
    touch_velocity_reset(recognizer);
    touch_velocity_add(recognizer, contact->x, contact->y);
    touch_camera_contact(recognizer, (recognizer->world.context(recognizer->world.user) & BLOCK_MASK) == 0);
    pick_origin(recognizer, contact->x, contact->y);
    begin_gesture(recognizer, id, contact->x, contact->y);
    flag->chord_possible = false;
    touch_track_chord(recognizer, true, id);
    touch_camera_contact(recognizer, class_is(recognizer, TOUCH_KIND_WORLD) && touch_navigation(recognizer)
                                         && (recognizer->origin_context & BLOCK_MASK) == 0);
    flag->widget_swipe = recognizer->config.ui_swipe_controls
        && (recognizer->origin_kind & (TOUCH_KIND_SWIPE_HORIZONTAL | TOUCH_KIND_SWIPE_VERTICAL)) != 0;
    if (down_early_exit(recognizer, stop_only))
        return;
    hud_background = (recognizer->origin_kind & TOUCH_KIND_PAN_BACKGROUND) != 0
        && touch_navigation(recognizer) && (recognizer->origin_context & TOUCH_CONTEXT_CAS) == 0;
    if ((!class_is(recognizer, TOUCH_KIND_WORLD) || !touch_navigation(recognizer)
         || (recognizer->origin_context & TOUCH_CONTEXT_CAS) != 0) && !hud_background)
        touch_emit_mouse_move(recognizer, recognizer->down_x, recognizer->down_y, true);
    if ((recognizer->origin_kind & TOUCH_KIND_PIE_ITEM) == 0)
        touch_arm(&recognizer->long_press_timer, recognizer->now_ms + TOUCH_LONG_PRESS_MS);
}
