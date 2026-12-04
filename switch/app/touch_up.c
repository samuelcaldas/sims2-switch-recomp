/* touch_recognizer: finger lift (ACTION_UP / ACTION_POINTER_UP of TouchLayer). */
#include "touch_internal.h"

static bool class_is(const struct touch_recognizer *recognizer, uint32_t value)
{
    return (recognizer->origin_kind & TOUCH_KIND_CLASS_MASK) == value;
}

static bool cas_world(const struct touch_recognizer *recognizer)
{
    return (recognizer->origin_context & TOUCH_CONTEXT_CAS) != 0 && class_is(recognizer, TOUCH_KIND_WORLD);
}

static void finish_held(struct touch_recognizer *recognizer, const struct touch_contact *contact)
{
    struct touch_flags *flag = &recognizer->flag;
    if (flag->held_button && !flag->tap_moved)
        touch_emit_mouse_move(recognizer, recognizer->down_x, recognizer->down_y, false);
    else
        touch_emit_mouse_move(recognizer, contact->x, cas_world(recognizer) ? recognizer->down_y : contact->y, false);
    touch_emit_button(recognizer, 0, false);
    flag->held = flag->held_world = flag->held_button = false;
}

static bool tap_qualifies(const struct touch_recognizer *recognizer)
{
    const struct touch_flags *flag = &recognizer->flag;
    uint32_t pie = TOUCH_KIND_PIE_ITEM | TOUCH_KIND_PIE_DISMISS;
    bool quick = recognizer->now_ms - recognizer->chord_time < TOUCH_TAP_LIMIT_MS;
    bool object_world = recognizer->tool == TOUCH_TOOL_OBJECT && class_is(recognizer, TOUCH_KIND_WORLD);
    return !flag->consumed && !flag->long_pressed && !flag->multi && !flag->tap_moved
        && (quick || (recognizer->origin_kind & pie) != 0) && !flag->dragging && !object_world;
}

static void finish_primary(struct touch_recognizer *recognizer, const struct touch_contact *contact,
                           bool last_finger)
{
    struct touch_flags *flag = &recognizer->flag;
    uint32_t kind = recognizer->origin_kind;
    if (last_finger && flag->dragging && !flag->held && !flag->multi && !flag->consumed
        && !flag->widget_swipe && (kind & 9u) == 9u && (kind & (4u | 64u)) == 0)
        touch_start_fling(recognizer);
    if (flag->held)
        finish_held(recognizer, contact);
    else if (tap_qualifies(recognizer))
        touch_click(recognizer);
    recognizer->pointer = TOUCH_NO_POINTER;
    flag->consumed = true;
}

static void pan_on_release(struct touch_recognizer *recognizer, const struct touch_contact *contact)
{
    struct touch_flags *flag = &recognizer->flag;
    bool dragged_world = flag->dragging && !flag->held && !flag->consumed && !flag->multi
        && class_is(recognizer, TOUCH_KIND_WORLD) && touch_navigation(recognizer)
        && (recognizer->origin_context & TOUCH_CONTEXT_CAS) == 0;
    if ((flag->single_camera || dragged_world) && touch_stable_origin(recognizer))
        touch_pan(recognizer, contact->x - recognizer->last_x, contact->y - recognizer->last_y);
    if (flag->dragging && !flag->consumed && !flag->multi && class_is(recognizer, TOUCH_KIND_WORLD)
        && touch_town_lot_gesture(recognizer) && touch_stable_origin(recognizer))
        touch_emit_mouse_move(recognizer, contact->x, contact->y, false);
}

static void end_of_gesture(struct touch_recognizer *recognizer)
{
    touch_velocity_reset(recognizer);
    recognizer->pointer = TOUCH_NO_POINTER;
    recognizer->second = TOUCH_NO_POINTER;
    recognizer->flag.camera = recognizer->flag.ui_pan = false;
    recognizer->flag.chord_possible = recognizer->flag.stream = false;
}

void touch_on_up(struct touch_recognizer *recognizer, uint32_t id, bool last_finger)
{
    struct touch_flags *flag = &recognizer->flag;
    struct touch_contact *contact = touch_find_contact(recognizer, id);
    uint32_t index = (uint32_t)(contact - recognizer->contacts);
    if (flag->blocked || !flag->stream || contact == NULL)
        return;
    touch_velocity_add(recognizer, contact->x, contact->y);
    touch_track_chord(recognizer, false, id);
    touch_track_tap(recognizer);
    flag->consumed |= flag->floor_swipe;
    flag->floor_swipe = false;
    if (last_finger)
        touch_camera_contact(recognizer, false);
    recognizer->long_press_timer.armed = false;
    if (flag->cancel_tap && (!flag->chord_possible || recognizer->now_ms - recognizer->chord_time > TOUCH_CHORD_CANCEL_MS))
        flag->cancel_tap = false;
    if (flag->cancel_tap) {
        bool valid = touch_stable_origin(recognizer);
        touch_release_all(recognizer);
        if (valid)
            touch_recognizer_back(recognizer);
        return;
    }
    if (!last_finger && touch_on_pointer_up_camera(recognizer, id, index))
        return;
    if (last_finger && (int64_t)id == recognizer->pointer)
        pan_on_release(recognizer, contact);
    flag->consumed |= flag->single_camera || flag->camera || flag->ui_pan;
    flag->single_camera = flag->camera = flag->ui_pan = false;
    if ((int64_t)id == recognizer->pointer)
        finish_primary(recognizer, contact, last_finger);
    if (last_finger)
        end_of_gesture(recognizer);
}
