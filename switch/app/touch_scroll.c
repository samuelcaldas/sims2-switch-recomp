/* touch_recognizer: list scrolling, widget swipes, velocity tracking and the fling.
 * DEVIATION (map rows L12-L14): Android's OverScroller and VelocityTracker are replaced by a
 * linear velocity over the last 100 ms and an exponential decay (TOUCH_FLING_DECAY_PER_S). */
#include <stdlib.h>
#include <string.h>

#include "touch_internal.h"

static float clampf(float value, float low, float high)
{
    return fmaxf(low, fminf(high, value));
}

static bool is_ui_native(uint32_t kind) { return (kind & TOUCH_KIND_NATIVE_SCROLL) != 0; }

static bool send_scroll(struct touch_recognizer *recognizer, int lines, bool inertia)
{
    struct touch_event event = {.kind = inertia ? TOUCH_EVENT_FLING : TOUCH_EVENT_SCROLL,
        .x = recognizer->down_x / (float)recognizer->origin_width,
        .y = recognizer->down_y / (float)recognizer->origin_height, .amount = lines,
        .context = recognizer->origin_context, .size = recognizer->origin_size,
        .epoch = recognizer->origin_epoch, .owner = recognizer->scroll_owner};
    if (inertia || is_ui_native(recognizer->origin_kind))
        return touch_emit(recognizer, &event);
    touch_emit_mouse_move(recognizer, recognizer->down_x, recognizer->down_y, false);
    for (int index = 0; index < abs(lines); ++index)
        touch_emit_wheel(recognizer, lines > 0 ? TOUCH_WHEEL_DETENT : -TOUCH_WHEEL_DETENT);
    return true;
}

void touch_scroll_by(struct touch_recognizer *recognizer, float dx, float dy, bool inertia)
{
    float step = is_ui_native(recognizer->origin_kind) ? TOUCH_SCROLL_STEP_NATIVE : TOUCH_SCROLL_STEP_WHEEL;
    int limit = inertia ? TOUCH_SCROLL_LINES_INERTIA : TOUCH_SCROLL_LINES_DRAG, lines;
    if (!touch_stable_origin(recognizer)) {
        touch_stop_fling(recognizer);
        return;
    }
    recognizer->scroll_rest += (recognizer->flag.scroll_horizontal ? dx : dy) * TOUCH_SCROLL_DP_SCALE
        / recognizer->config.density;
    recognizer->scroll_rest = clampf(recognizer->scroll_rest, -TOUCH_SCROLL_CLAMP_STEPS * step,
                                     TOUCH_SCROLL_CLAMP_STEPS * step);
    lines = (int)clampf(truncf(recognizer->scroll_rest / step), (float)-limit, (float)limit);
    if (lines != 0 && send_scroll(recognizer, lines, inertia))
        recognizer->scroll_rest -= (float)lines * step;
}

/* TouchLayer.java:795-808: horizontal or vertical widget (time slider, chooser) drag. */
void touch_widget_swipe(struct touch_recognizer *recognizer, float x, float y)
{
    struct touch_flags *flag = &recognizer->flag;
    bool horizontal = (recognizer->origin_kind & TOUCH_KIND_SWIPE_HORIZONTAL) != 0;
    float step = horizontal ? TOUCH_WIDGET_STEP_HORIZONTAL_DP : TOUCH_WIDGET_STEP_VERTICAL_DP;
    struct touch_event event = {.kind = TOUCH_EVENT_SCROLL, .context = recognizer->origin_context,
        .x = recognizer->gesture_x / (float)recognizer->origin_width,
        .y = recognizer->gesture_y / (float)recognizer->origin_height,
        .size = recognizer->origin_size, .epoch = recognizer->origin_epoch};
    int steps;
    if (!touch_stable_origin(recognizer))
        return touch_release_all(recognizer);
    recognizer->scroll_rest += (horizontal ? x - recognizer->last_x : y - recognizer->last_y)
        / recognizer->config.density;
    steps = (int)copysignf((float)(int)(fabsf(recognizer->scroll_rest) / step + 0.5f), recognizer->scroll_rest);
    steps = (int)clampf((float)steps, -TOUCH_WIDGET_MAX_STEPS, TOUCH_WIDGET_MAX_STEPS);
    event.amount = steps;
    if (steps != 0 && !flag->chooser_paged && touch_emit(recognizer, &event)) {
        flag->chooser_paged = recognizer->origin_context == TOUCH_CONTEXT_CHOOSER;
        recognizer->scroll_rest -= (float)steps * step;
    }
    recognizer->last_x = x;
    recognizer->last_y = y;
}

void touch_velocity_reset(struct touch_recognizer *recognizer)
{
    recognizer->velocity_count = 0;
}

void touch_velocity_add(struct touch_recognizer *recognizer, float x, float y)
{
    if (recognizer->velocity_count == TOUCH_VELOCITY_SAMPLES) {
        memmove(recognizer->velocity, recognizer->velocity + 1,
                (TOUCH_VELOCITY_SAMPLES - 1) * sizeof recognizer->velocity[0]);
        --recognizer->velocity_count;
    }
    recognizer->velocity[recognizer->velocity_count++] = (struct touch_velocity_sample){recognizer->now_ms, x, y};
}

/* Velocity in px/s along the scroll axis over the last 100 ms; 0 with fewer than two samples. */
static float release_velocity(const struct touch_recognizer *recognizer)
{
    const struct touch_velocity_sample *last, *first = NULL;
    if (recognizer->velocity_count < 2)
        return 0;
    last = &recognizer->velocity[recognizer->velocity_count - 1];
    for (uint32_t index = 0; index + 1 < recognizer->velocity_count && first == NULL; ++index)
        if (last->time_ms - recognizer->velocity[index].time_ms <= TOUCH_VELOCITY_WINDOW_MS)
            first = &recognizer->velocity[index];
    if (first == NULL || last->time_ms == first->time_ms)
        return 0;
    return (recognizer->flag.scroll_horizontal ? last->x - first->x : last->y - first->y) * 1000.0f
        / (float)(last->time_ms - first->time_ms);
}

void touch_start_fling(struct touch_recognizer *recognizer)
{
    float density = recognizer->config.density;
    float speed = clampf(release_velocity(recognizer), -TOUCH_FLING_MAX_DP_PER_S * density,
                         TOUCH_FLING_MAX_DP_PER_S * density);
    if (recognizer->scroll_owner == 0 || !touch_stable_origin(recognizer)
        || fabsf(speed) < TOUCH_FLING_MIN_DP_PER_S * density)
        return;
    recognizer->fling_velocity = speed;
    recognizer->fling_travelled = 0;
    recognizer->flag.flinging = true;
    touch_arm(&recognizer->fling_timer, recognizer->now_ms + TOUCH_FLING_TICK_MS);
}

void touch_stop_fling(struct touch_recognizer *recognizer)
{
    bool was_flinging = recognizer->flag.flinging;
    recognizer->flag.flinging = false;
    recognizer->fling_timer.armed = false;
    if (was_flinging)
        touch_emit_simple(recognizer, TOUCH_EVENT_STOP_FLING);
}

void touch_fling_tick(struct touch_recognizer *recognizer)
{
    float dt = (float)TOUCH_FLING_TICK_MS / 1000.0f, delta = recognizer->fling_velocity * dt;
    float bound = TOUCH_FLING_BOUND_SCREENS * (float)(recognizer->flag.scroll_horizontal
        ? recognizer->config.width : recognizer->config.height);
    float floor_speed = TOUCH_FLING_MIN_DP_PER_S * recognizer->config.density;
    if (!recognizer->flag.flinging || !touch_stable_origin(recognizer)
        || fabsf(recognizer->fling_travelled + delta) > bound || fabsf(recognizer->fling_velocity) < floor_speed) {
        touch_stop_fling(recognizer);
        return;
    }
    recognizer->fling_travelled += delta;
    touch_scroll_by(recognizer, delta, delta, true);
    recognizer->fling_velocity *= expf(-TOUCH_FLING_DECAY_PER_S * dt);
    touch_arm(&recognizer->fling_timer, recognizer->now_ms + TOUCH_FLING_TICK_MS);
}
