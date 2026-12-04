/* touch_recognizer: pending click (TouchLayer.Click), long press and mouse capture. */
#include <string.h>

#include "touch_internal.h"

static bool is_class(uint32_t kind, uint32_t value) { return (kind & TOUCH_KIND_CLASS_MASK) == value; }

bool touch_click_captures_world(const struct touch_click *click)
{
    return click->active && is_class(click->kind, TOUCH_KIND_WORLD)
        && (click->mode & (TOUCH_CONTEXT_BUY | TOUCH_CONTEXT_BUILD)) != 0 && (int)click->expected >= 2;
}

void touch_click_begin(struct touch_recognizer *recognizer, float x, float y, uint32_t kind,
                       uint32_t mode, uint64_t expected)
{
    recognizer->pending = (struct touch_click){true, false, 0, x, y, kind, mode, expected,
        recognizer->origin_size, recognizer->origin_epoch, recognizer->config.width,
        recognizer->config.height};
}

void touch_click(struct touch_recognizer *recognizer)
{
    touch_click_begin(recognizer, recognizer->down_x, recognizer->down_y, recognizer->origin_kind,
                      recognizer->origin_context, recognizer->origin_token);
    touch_arm(&recognizer->press_timer, recognizer->now_ms + TOUCH_CLICK_PRESS_DELAY_MS);
}

bool touch_world_matches(struct touch_recognizer *recognizer, const struct touch_click *click)
{
    struct touch_world *world = &recognizer->world;
    return recognizer->config.width == click->width && recognizer->config.height == click->height
        && world->context(world->user) == click->mode
        && world->tool_token(world->user) == click->expected
        && world->game_size(world->user) == click->size
        && world->layout_epoch(world->user) == click->epoch;
}

void touch_point_target(struct touch_recognizer *recognizer, const struct touch_click *click,
                        const struct touch_world_target *target)
{
    float game_w = (float)(uint32_t)click->size, game_h = (float)(uint32_t)(click->size >> 32);
    float scale = fminf((float)click->width / game_w, (float)click->height / game_h);
    float x = (float)target->x * scale + ((float)click->width - game_w * scale) * 0.5f;
    float y = (float)target->y * scale + ((float)click->height - game_h * scale) * 0.5f;
    touch_emit_mouse_move(recognizer, x, y, false);
}

void touch_mouse_down(struct touch_recognizer *recognizer)
{
    touch_emit_button(recognizer, recognizer->pending.button, true);
    recognizer->pending.down = true;
    touch_arm(&recognizer->release_timer, recognizer->now_ms + TOUCH_CLICK_RELEASE_DELAY_MS);
}

void touch_click_release(struct touch_recognizer *recognizer)
{
    struct touch_click click = recognizer->pending;
    struct touch_event text = {.kind = TOUCH_EVENT_TEXT_REQUESTED};
    if (!click.active)
        return;
    touch_emit_button(recognizer, click.button, false);
    recognizer->pending.active = false;
    recognizer->pending.down = false;
    if (click.button == 0 && (click.kind & TOUCH_KIND_MORE_BUTTON) != 0)
        touch_emit_simple(recognizer, TOUCH_EVENT_CHEAT_MENU_HINT);
    if ((click.kind & TOUCH_KIND_TEXT_FIELD) == 0 || recognizer->flag.blocked)
        return;
    text.x = click.x / (float)recognizer->config.width;
    text.y = click.y / (float)recognizer->config.height;
    touch_emit(recognizer, &text);
}

/* Returns true when the press continues to a mouse down (a world tap may open the chooser). */
static bool press_world_tap(struct touch_recognizer *recognizer)
{
    struct touch_click *click = &recognizer->pending;
    struct touch_world *world = &recognizer->world;
    struct touch_event chooser = {.kind = TOUCH_EVENT_TARGET_CHOOSER};
    int count = world->targets(world->user, click->x / (float)click->width,
                               click->y / (float)click->height, recognizer->config.target_radius,
                               recognizer->targets, TOUCH_MAX_TARGETS);
    if (count <= 0 || !touch_world_matches(recognizer, click)) {
        click->active = false;
        return false;
    }
    if (count > 1) {
        recognizer->chooser = *click;
        click->active = false;
        chooser.count = (uint32_t)count;
        touch_emit(recognizer, &chooser);
        return false;
    }
    touch_point_target(recognizer, click, &recognizer->targets[0]);
    return true;
}

static bool press_is_valid(struct touch_recognizer *recognizer, bool world_tap)
{
    struct touch_click *click = &recognizer->pending;
    struct touch_world *world = &recognizer->world;
    uint32_t context = world->context(world->user);
    if (is_class(click->kind, TOUCH_KIND_WORLD))
        return world_tap || touch_validate(recognizer, click->x, click->y, click->expected, click->mode);
    return (context & ~TOUCH_CONTEXT_TEXT_FOCUS) == (click->mode & ~TOUCH_CONTEXT_TEXT_FOCUS);
}

void touch_click_press(struct touch_recognizer *recognizer)
{
    struct touch_click *click = &recognizer->pending;
    struct touch_world *world = &recognizer->world;
    bool world_tap;
    if (!click->active || recognizer->flag.blocked)
        return;
    if (recognizer->config.width != click->width || recognizer->config.height != click->height
        || world->game_size(world->user) != click->size
        || world->layout_epoch(world->user) != click->epoch) {
        click->active = false;
        return;
    }
    touch_camera_contact(recognizer, false);
    world_tap = is_class(click->kind, TOUCH_KIND_WORLD) && click->mode == TOUCH_CONTEXT_LIVE
        && ((int)click->expected == 0 || (int)click->expected == 1);
    if (!press_is_valid(recognizer, world_tap)) {
        click->active = false;
        return;
    }
    if (world_tap ? !press_world_tap(recognizer) : false)
        return;
    if (!world_tap)
        touch_emit_mouse_move(recognizer, click->x, click->y, false);
    touch_mouse_down(recognizer);
}

void touch_click_finish_ui(struct touch_recognizer *recognizer)
{
    recognizer->press_timer.armed = false;
    recognizer->release_timer.armed = false;
    if (recognizer->pending.active && !recognizer->pending.down)
        touch_click_press(recognizer);
    recognizer->release_timer.armed = false;
    if (recognizer->pending.active && recognizer->pending.down)
        touch_click_release(recognizer);
}
