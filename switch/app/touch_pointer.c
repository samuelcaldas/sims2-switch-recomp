/* touch_recognizer: a further finger lands (ACTION_POINTER_DOWN of TouchLayer). */
#include "touch_internal.h"

static bool class_is(const struct touch_recognizer *recognizer, uint32_t value)
{
    return (recognizer->origin_kind & TOUCH_KIND_CLASS_MASK) == value;
}

static bool is_class(uint32_t kind, uint32_t value) { return (kind & TOUCH_KIND_CLASS_MASK) == value; }

/* Three fingers on the world within 250 ms start the floor swipe (TouchLayer.java:705-714). */
static bool try_floor_swipe(struct touch_recognizer *recognizer)
{
    struct touch_flags *flag = &recognizer->flag;
    uint32_t mode = recognizer->origin_context;
    bool in_mode = mode == TOUCH_CONTEXT_LIVE || mode == TOUCH_CONTEXT_BUY || mode == TOUCH_CONTEXT_BUILD;
    if (recognizer->contact_count != 3 || !flag->chord_possible || flag->held || recognizer->pending.active
        || recognizer->now_ms - recognizer->chord_time > TOUCH_CHORD_THREE_FINGER_MS
        || !class_is(recognizer, TOUCH_KIND_WORLD) || !in_mode || !touch_stable_origin(recognizer))
        return false;
    for (uint32_t index = 0; index < 3; ++index)
        if (!is_class(touch_hit(recognizer, recognizer->contacts[index].x, recognizer->contacts[index].y),
                      TOUCH_KIND_WORLD))
            return false;
    if (!touch_stable_origin(recognizer))
        return false;
    touch_camera_contact(recognizer, false);
    flag->camera = flag->ui_pan = flag->cancel_tap = false;
    flag->floor_swipe = flag->consumed = true;
    for (uint32_t index = 0; index < 3; ++index)
        touch_chord_set(recognizer, recognizer->contacts[index].id, recognizer->contacts[index].x,
                        recognizer->contacts[index].y);
    return true;
}

static bool second_finger_is_blocked(struct touch_recognizer *recognizer, uint32_t context)
{
    uint32_t text = TOUCH_CONTEXT_TEXT_FOCUS;
    return (context & ~text) != (recognizer->origin_context & ~text) || (context & TOUCH_CONTEXT_BLOCKERS) != 0;
}

static bool held_blocks_pair(struct touch_recognizer *recognizer)
{
    struct touch_flags *flag = &recognizer->flag;
    if (!flag->held)
        return false;
    if (flag->held_world)
        touch_cancel_world_capture(recognizer);
    else if (class_is(recognizer, TOUCH_KIND_WORLD)) {
        touch_emit_button(recognizer, 0, false);
        flag->held = false;
        flag->consumed = true;
    }
    return true;
}

static bool wants_camera(struct touch_recognizer *recognizer, uint32_t hit, uint32_t context, bool *ui_first)
{
    uint32_t origin = recognizer->origin_kind;
    bool nav = touch_navigation(recognizer);
    bool origin_world = is_class(origin, TOUCH_KIND_WORLD) || ((origin & TOUCH_KIND_PAN_BACKGROUND) != 0 && nav);
    bool second_world = is_class(hit, TOUCH_KIND_WORLD)
        || (is_class(hit, TOUCH_KIND_UI) && (hit & TOUCH_KIND_PAN_BACKGROUND) != 0 && nav);
    bool mixed;
    *ui_first = is_class(origin, TOUCH_KIND_UI) && second_world && (origin & TOUCH_KIND_PIE_DISMISS) == 0;
    mixed = (context & (TOUCH_CONTEXT_CAS | TOUCH_CONTEXT_TEXT_FOCUS)) == 0
        && (recognizer->origin_context & TOUCH_CONTEXT_CAS) == 0 && !recognizer->pending.active
        && !recognizer->flag.held && (*ui_first || (origin_world && is_class(hit, TOUCH_KIND_UI)));
    return ((is_class(origin, TOUCH_KIND_WORLD) && is_class(hit, TOUCH_KIND_WORLD)) || mixed)
        && touch_camera_allowed(recognizer)
        && ((context & TOUCH_CONTEXT_TEXT_FOCUS) == 0 || (context & TOUCH_CONTEXT_CAS) != 0);
}

static void start_camera(struct touch_recognizer *recognizer, const struct touch_contact *finger, bool ui_first)
{
    if (ui_first) {
        if (touch_navigation(recognizer))
            touch_emit_mouse_move(recognizer, finger->x, finger->y, false);
        return;
    }
    if (!touch_navigation(recognizer) || (recognizer->origin_context & TOUCH_CONTEXT_CAS) != 0)
        touch_emit_mouse_move(recognizer, recognizer->down_x, recognizer->down_y, true);
}

static void begin_pair(struct touch_recognizer *recognizer, uint32_t id, uint32_t context)
{
    struct touch_flags *flag = &recognizer->flag;
    struct touch_contact *finger = touch_find_contact(recognizer, id);
    struct touch_contact *first = touch_find_contact(recognizer, recognizer->pointer);
    uint32_t hit = touch_hit(recognizer, finger->x, finger->y);
    bool ui_first;
    recognizer->second = id;
    flag->cancel_tap = (recognizer->origin_context & (TOUCH_CONTEXT_BUY | TOUCH_CONTEXT_BUILD)) != 0
        && class_is(recognizer, TOUCH_KIND_WORLD) && is_class(hit, TOUCH_KIND_WORLD)
        && recognizer->tool >= 2 && recognizer->origin_token != 0 && flag->chord_possible
        && recognizer->now_ms - recognizer->chord_time <= TOUCH_CHORD_TWO_FINGER_MS;
    if (wants_camera(recognizer, hit, context, &ui_first)) {
        flag->camera = true;
        start_camera(recognizer, finger, ui_first);
    } else if ((context & TOUCH_CONTEXT_CAS) != 0 && class_is(recognizer, TOUCH_KIND_UI) && is_class(hit, TOUCH_KIND_UI))
        flag->ui_pan = true;
    else {
        touch_camera_contact(recognizer, false);
        flag->consumed = true;
        if (!flag->cancel_tap)
            return;
    }
    touch_camera_contact(recognizer, flag->camera && (context & TOUCH_CONTEXT_CAS) == 0);
    recognizer->cam_x = (first->x + finger->x) / 2;
    recognizer->cam_y = (first->y + finger->y) / 2;
    recognizer->cam_distance = hypotf(finger->x - first->x, finger->y - first->y);
    recognizer->cam_angle = atan2f(finger->y - first->y, finger->x - first->x);
    recognizer->zoom_rest = 0;
}

void touch_on_pointer_down(struct touch_recognizer *recognizer, uint32_t id)
{
    struct touch_flags *flag = &recognizer->flag;
    struct touch_world *world = &recognizer->world;
    uint32_t context;
    if (flag->blocked || !flag->stream)
        return;
    touch_track_chord(recognizer, true, id);
    touch_track_tap(recognizer);
    recognizer->long_press_timer.armed = false;
    flag->multi = true;
    flag->single_camera = false;
    if (flag->floor_swipe || touch_find_contact(recognizer, recognizer->pointer) == NULL) {
        flag->floor_swipe = false;
        flag->consumed = true;
        return;
    }
    if (try_floor_swipe(recognizer))
        return;
    if (recognizer->contact_count != 2)
        return touch_cancel_world_capture(recognizer);
    if (held_blocks_pair(recognizer))
        return;
    if (flag->consumed || flag->dragging || flag->long_pressed) {
        flag->consumed = true;
        return;
    }
    if (class_is(recognizer, TOUCH_KIND_WORLD) && touch_camera_allowed(recognizer)
        && (recognizer->origin_context & TOUCH_CONTEXT_CAS) == 0)
        touch_camera_contact(recognizer, true);
    context = world->context(world->user);
    if (second_finger_is_blocked(recognizer, context)) {
        touch_camera_contact(recognizer, false);
        flag->consumed = true;
        return;
    }
    begin_pair(recognizer, id, context);
}
