/* touch_recognizer: the primary finger (ACTION_DOWN, ACTION_MOVE, ACTION_UP of TouchLayer). */
#include <string.h>

#include "touch_internal.h"

#define BLOCK_MASK (TOUCH_CONTEXT_BLOCKERS | TOUCH_CONTEXT_CAS | TOUCH_CONTEXT_TEXT_FOCUS)

static bool class_is(const struct touch_recognizer *recognizer, uint32_t value)
{
    return (recognizer->origin_kind & TOUCH_KIND_CLASS_MASK) == value;
}

static bool object_tool_on_world(const struct touch_recognizer *recognizer)
{
    return recognizer->tool == TOUCH_TOOL_OBJECT && class_is(recognizer, TOUCH_KIND_WORLD);
}

void touch_pan(struct touch_recognizer *recognizer, float dx, float dy)
{
    struct touch_world *world = &recognizer->world;
    float width = (float)recognizer->config.width, height = (float)recognizer->config.height;
    struct touch_event event = {.kind = TOUCH_EVENT_PAN, .x = recognizer->last_x / width,
        .y = recognizer->last_y / height, .to_x = (recognizer->last_x + dx) / width,
        .to_y = (recognizer->last_y + dy) / height};
    if ((world->context(world->user) & BLOCK_MASK) != 0 || (dx == 0 && dy == 0))
        return;
    touch_emit(recognizer, &event);
}

static bool begin_drag(struct touch_recognizer *recognizer, float x, float y)
{
    struct touch_flags *flag = &recognizer->flag;
    uint32_t kind = recognizer->origin_kind;
    flag->dragging = true;
    flag->chord_possible = false;
    recognizer->long_press_timer.armed = false;
    flag->scroll_horizontal = fabsf(x - recognizer->gesture_x) > fabsf(y - recognizer->gesture_y);
    if ((kind & TOUCH_KIND_PAN_BACKGROUND) != 0 && touch_navigation(recognizer)) {
        if (!touch_stable_origin(recognizer))
            return touch_release_all(recognizer), false;
        recognizer->origin_kind = TOUCH_KIND_WORLD;
        touch_camera_contact(recognizer, true);
    }
    if (flag->widget_swipe || (class_is(recognizer, TOUCH_KIND_WORLD) && touch_navigation(recognizer)
                               && (recognizer->origin_context & TOUCH_CONTEXT_CAS) == 0)) {
        recognizer->last_x = recognizer->gesture_x;
        recognizer->last_y = recognizer->gesture_y;
    }
    if (class_is(recognizer, TOUCH_KIND_UI)) {
        if (flag->widget_swipe || (recognizer->origin_kind & TOUCH_KIND_DRAGGABLE) == 0)
            return true;
        if (!touch_stable_origin(recognizer))
            return touch_release_all(recognizer), false;
        touch_start_capture(recognizer, recognizer->down_x, recognizer->down_y);
        return true;
    }
    if (recognizer->tool == TOUCH_TOOL_NO_DRAG)
        return flag->consumed = true, false;
    if ((recognizer->origin_context & TOUCH_CONTEXT_CAS) != 0
        || (recognizer->tool >= TOUCH_TOOL_FIRST_CAPTURE && !touch_town_lot_gesture(recognizer))) {
        if (!touch_validate(recognizer, recognizer->down_x, recognizer->down_y,
                            recognizer->origin_token, recognizer->origin_context))
            return flag->consumed = true, false;
        touch_start_capture(recognizer, recognizer->down_x, recognizer->down_y);
    }
    return true;
}

static void drag_catalog_item(struct touch_recognizer *recognizer, float x, float y)
{
    if (!recognizer->flag.catalog_drag) {
        if (!recognizer->pending.active) {
            touch_click(recognizer);
            touch_click_finish_ui(recognizer);
        }
        recognizer->flag.catalog_drag = true;
        touch_hit(recognizer, x, y);
    }
    touch_sync_tool_token(recognizer, recognizer->world.tool_token(recognizer->world.user));
}

static bool catalog_drag_applies(struct touch_recognizer *recognizer, float x, float y)
{
    uint32_t kind = recognizer->origin_kind;
    return (kind & 65u) == 65u
        && (recognizer->origin_context == TOUCH_CONTEXT_BUY || recognizer->origin_context == TOUCH_CONTEXT_BUILD)
        && (recognizer->flag.catalog_drag || recognizer->down_y - y > touch_threshold(recognizer)
            || (touch_hit(recognizer, x, y) & TOUCH_KIND_CLASS_MASK) == TOUCH_KIND_WORLD);
}

static void drag_motion(struct touch_recognizer *recognizer, float x, float y)
{
    struct touch_flags *flag = &recognizer->flag;
    uint32_t kind = recognizer->origin_kind;
    bool cas_world = (recognizer->origin_context & TOUCH_CONTEXT_CAS) != 0 && class_is(recognizer, TOUCH_KIND_WORLD);
    if (flag->held)
        touch_emit_mouse_move(recognizer, x, cas_world ? recognizer->down_y : y, false);
    else if (class_is(recognizer, TOUCH_KIND_UI) && (kind & TOUCH_KIND_SCROLL_LIST) != 0)
        touch_scroll_by(recognizer, x - recognizer->last_x, y - recognizer->last_y, false);
    else if (class_is(recognizer, TOUCH_KIND_WORLD) && touch_town_lot_gesture(recognizer)) {
        if (touch_stable_origin(recognizer))
            touch_emit_mouse_move(recognizer, x, y, false);
        else
            touch_release_all(recognizer);
    } else if (object_tool_on_world(recognizer))
        return; /* NOT PORTED: object preview drag; fails safe by doing nothing. */
    else if (class_is(recognizer, TOUCH_KIND_WORLD))
        touch_pan(recognizer, x - recognizer->last_x, y - recognizer->last_y);
}

static void handle_single_move(struct touch_recognizer *recognizer, float x, float y)
{
    struct touch_flags *flag = &recognizer->flag;
    if (!flag->dragging && hypotf(x - recognizer->gesture_x, y - recognizer->gesture_y) > touch_threshold(recognizer)
        && !begin_drag(recognizer, x, y))
        return;
    if (flag->dragging) {
        if (flag->widget_swipe) {
            touch_widget_swipe(recognizer, x, y);
            return;
        }
        if (catalog_drag_applies(recognizer, x, y)) {
            drag_catalog_item(recognizer, x, y);
            recognizer->last_x = x;
            recognizer->last_y = y;
            return;
        }
        drag_motion(recognizer, x, y);
    }
    recognizer->last_x = x;
    recognizer->last_y = y;
}

void touch_on_move(struct touch_recognizer *recognizer)
{
    struct touch_flags *flag = &recognizer->flag;
    struct touch_contact *contact;
    if (flag->blocked || !flag->stream)
        return;
    touch_track_chord(recognizer, false, 0);
    touch_track_tap(recognizer);
    contact = touch_find_contact(recognizer, recognizer->pointer);
    if (contact != NULL)
        touch_velocity_add(recognizer, contact->x, contact->y);
    if (flag->floor_swipe)
        return (void)touch_on_floor_swipe_move(recognizer);
    if (flag->single_camera && contact != NULL) {
        if (touch_stable_origin(recognizer))
            touch_pan(recognizer, contact->x - recognizer->last_x, contact->y - recognizer->last_y);
        else
            touch_release_all(recognizer);
        recognizer->last_x = contact->x;
        recognizer->last_y = contact->y;
        return;
    }
    if (flag->camera || flag->ui_pan)
        return (void)touch_on_pair_move(recognizer);
    if (flag->consumed || contact == NULL)
        return;
    handle_single_move(recognizer, contact->x, contact->y);
}
