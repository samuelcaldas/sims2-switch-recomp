/* touch_recognizer: second finger down, pinch/twist/tilt camera and the single finger remnant. */
#include <string.h>

#include "touch_internal.h"

struct pair_state {
    float x, y, span, angle;
};

static bool pair_of(struct touch_recognizer *recognizer, struct pair_state *out)
{
    struct touch_contact *first = touch_find_contact(recognizer, recognizer->pointer);
    struct touch_contact *second = touch_find_contact(recognizer, recognizer->second);
    if (first == NULL || second == NULL)
        return false;
    *out = (struct pair_state){(first->x + second->x) / 2, (first->y + second->y) / 2,
                               hypotf(second->x - first->x, second->y - first->y),
                               atan2f(second->y - first->y, second->x - first->x)};
    return true;
}

static void store_pair(struct touch_recognizer *recognizer, const struct pair_state *pair)
{
    recognizer->cam_x = pair->x;
    recognizer->cam_y = pair->y;
    recognizer->cam_distance = pair->span;
    recognizer->cam_angle = pair->angle;
}

static float wrapped_turn(float angle, float previous)
{
    float turn = angle - previous;
    if (turn > (float)M_PI)
        turn -= 2 * (float)M_PI;
    if (turn < -(float)M_PI)
        turn += 2 * (float)M_PI;
    return turn;
}

static float clampf(float value, float low, float high)
{
    return fmaxf(low, fminf(high, value));
}

static void emit_camera(struct touch_recognizer *recognizer, const struct pair_state *pair, float turn, float zoom)
{
    float dy = pair->y - recognizer->cam_y;
    float spread = (pair->span * sinf(pair->angle) - recognizer->cam_distance * sinf(recognizer->cam_angle)) * 0.5f;
    bool tilting = (dy - spread) * (dy + spread) > 0 && fabsf(dy) > fabsf(pair->x - recognizer->cam_x);
    struct touch_event event = {.kind = TOUCH_EVENT_CAMERA, .radians = turn, .zoom = clampf(zoom, -1, 1),
        .pitch = tilting ? clampf(dy / (float)recognizer->config.height * (float)M_PI,
                                  -(float)M_PI / 2, (float)M_PI / 2) : 0};
    touch_emit(recognizer, &event);
}

static void cas_zoom_wheel(struct touch_recognizer *recognizer, const struct pair_state *pair)
{
    float step = logf(TOUCH_CAS_ZOOM_DETENT_RATIO);
    recognizer->zoom_rest += logf(pair->span / recognizer->cam_distance) * TOUCH_CAS_ZOOM_GAIN;
    while (fabsf(recognizer->zoom_rest) >= step) {
        touch_emit_wheel(recognizer, recognizer->zoom_rest > 0 ? TOUCH_WHEEL_DETENT : -TOUCH_WHEEL_DETENT);
        recognizer->zoom_rest += recognizer->zoom_rest > 0 ? -step : step;
    }
}

static void move_camera(struct touch_recognizer *recognizer, const struct pair_state *pair, uint32_t context)
{
    bool measurable = recognizer->cam_distance > 0 && pair->span > 0;
    float zoom = measurable ? logf(pair->span / recognizer->cam_distance) : 0;
    float turn = wrapped_turn(pair->angle, recognizer->cam_angle);
    float limit = touch_threshold(recognizer) * TOUCH_PAIR_MIN_SPAN_FACTOR;
    if ((context & TOUCH_CONTEXT_CAS) != 0 && measurable)
        cas_zoom_wheel(recognizer, pair);
    if (pair->span < limit || recognizer->cam_distance < limit)
        turn = zoom = 0;
    if ((context & (TOUCH_CONTEXT_CAS | TOUCH_CONTEXT_TEXT_FOCUS)) == 0)
        emit_camera(recognizer, pair, turn, zoom);
}

/* TouchLayer.movePair. Returns true (the move belongs to the pair). */
bool touch_on_pair_move(struct touch_recognizer *recognizer)
{
    struct touch_world *world = &recognizer->world;
    struct pair_state pair;
    uint32_t context = world->context(world->user), text = TOUCH_CONTEXT_TEXT_FOCUS;
    if (!pair_of(recognizer, &pair))
        return true;
    if ((context & ~text) != (recognizer->origin_context & ~text) || (context & TOUCH_CONTEXT_BLOCKERS) != 0
        || ((context & text) != 0 && (context & TOUCH_CONTEXT_CAS) == 0)) {
        touch_cancel_world_capture(recognizer);
        return true;
    }
    if (recognizer->flag.cancel_tap) {
        if (recognizer->now_ms - recognizer->chord_time <= TOUCH_CHORD_CANCEL_MS && recognizer->flag.chord_possible)
            return true;
        recognizer->flag.cancel_tap = false;
    }
    if (recognizer->flag.ui_pan) {
        if (pair.y != recognizer->cam_y) {
            struct touch_event event = {.kind = TOUCH_EVENT_PAN_CAS,
                .y = clampf((pair.y - recognizer->cam_y) / (float)recognizer->config.height, -1, 1)};
            touch_emit(recognizer, &event);
        }
    } else
        move_camera(recognizer, &pair, context);
    store_pair(recognizer, &pair);
    return true;
}

/* A pinch finger lifts and one remains: keep panning with it (TouchLayer.java:839-846). */
bool touch_on_pointer_up_camera(struct touch_recognizer *recognizer, uint32_t id, uint32_t index)
{
    struct touch_flags *flag = &recognizer->flag;
    const struct touch_contact *remaining;
    (void)id;
    if (!flag->camera || flag->cancel_tap || recognizer->contact_count != 2
        || (recognizer->origin_context & TOUCH_CONTEXT_CAS) != 0)
        return false;
    remaining = &recognizer->contacts[index == 0 ? 1 : 0];
    recognizer->pointer = remaining->id;
    recognizer->second = TOUCH_NO_POINTER;
    recognizer->gesture_x = recognizer->down_x = recognizer->last_x = remaining->x;
    recognizer->gesture_y = recognizer->down_y = recognizer->last_y = remaining->y;
    flag->camera = flag->multi = flag->consumed = flag->dragging = flag->long_pressed = false;
    flag->cancel_tap = flag->chord_possible = false;
    flag->single_camera = true;
    touch_chord_clear(recognizer);
    touch_chord_set(recognizer, remaining->id, remaining->x, remaining->y);
    return true;
}
