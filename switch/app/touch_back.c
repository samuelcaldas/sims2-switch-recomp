/* touch_recognizer: Back button and controller helpers (TouchLayer.back, controller*). Plus and L/R: touch_controller.c. */
#include <string.h>

#include "touch_internal.h"

static uint32_t option_back_key(const struct touch_recognizer *recognizer, uint32_t mode)
{
    uint32_t target = mode & TOUCH_CONTEXT_WORLD_MODES;
    if (target == 0)
        target = recognizer->option_return_context;
    if (target == TOUCH_CONTEXT_TOWN)
        return TOUCH_VK_ESCAPE;
    if (target == TOUCH_CONTEXT_BUY)
        return TOUCH_VK_F2_BUY;
    return target == TOUCH_CONTEXT_BUILD ? TOUCH_VK_F3_BUILD : TOUCH_VK_F1;
}

static void release_held_inputs(struct touch_recognizer *recognizer, uint32_t keep_vk)
{
    if (recognizer->flag.held)
        touch_emit_button(recognizer, 0, false);
    if (recognizer->pending.active && recognizer->pending.down)
        touch_emit_button(recognizer, recognizer->pending.button, false);
    for (int index = 0; index < TOUCH_MAX_KEYS; ++index)
        if (recognizer->keys[index].count > 0 && recognizer->keys[index].vk != keep_vk)
            touch_emit_key(recognizer, recognizer->keys[index].vk, false);
}

/* An open pie closes on Escape but loses the next click: close it as a click outside would. */
static bool dismiss_pie(struct touch_recognizer *recognizer, uint32_t mode)
{
    struct touch_world *world = &recognizer->world;
    struct touch_pick pick;
    float width = (float)recognizer->config.width, height = (float)recognizer->config.height;
    bool open = (mode & TOUCH_CONTEXT_LIVE) != 0
        && (mode & (TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_TEXT_FOCUS | TOUCH_CONTEXT_LOADING)) == 0;
    if (!open || width <= 0 || height <= 0)
        return false;
    if (!world->ui_pick(world->user, 0.5f / width, 0.5f / height, TOUCH_TARGET_PICK_RADIUS_PX / width, &pick)
        || (pick.kind & TOUCH_KIND_PIE_DISMISS) == 0 || recognizer->flag.blocked)
        return false;
    release_held_inputs(recognizer, 0xFFFFFFFFu);
    touch_clear(recognizer, false, false);
    recognizer->origin_size = world->game_size(world->user);
    recognizer->origin_epoch = world->layout_epoch(world->user);
    touch_click_begin(recognizer, pick.x * width, pick.y * height, TOUCH_KIND_UI, mode,
                      world->tool_token(world->user));
    touch_click_press(recognizer);
    return true;
}

void touch_recognizer_back(struct touch_recognizer *recognizer)
{
    struct touch_world *world = &recognizer->world;
    uint32_t mode = world->context(world->user), back_key;
    int selected = (int)world->tool_token(world->user);
    bool in_catalog_mode, options, abort_capture, clear_catalog;
    if (recognizer->flag.blocked)
        return;
    touch_stop_fling(recognizer);
    touch_camera_contact(recognizer, false);
    touch_cancel_all_timers(recognizer);
    if (dismiss_pie(recognizer, mode))
        return;
    options = (mode & (TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_MODAL | TOUCH_CONTEXT_TEXT_FOCUS)) == TOUCH_CONTEXT_OPTIONS;
    in_catalog_mode = mode == TOUCH_CONTEXT_BUY || mode == TOUCH_CONTEXT_BUILD;
    back_key = in_catalog_mode && selected >= 2 && selected <= 6 && !world->rewards(world->user)
        ? TOUCH_VK_H_HAND : TOUCH_VK_ESCAPE;
    if (options)
        back_key = option_back_key(recognizer, mode);
    clear_catalog = !options && in_catalog_mode && selected == 2 && back_key == TOUCH_VK_H_HAND;
    abort_capture = back_key != TOUCH_VK_ESCAPE && (recognizer->flag.held_world
        || (recognizer->pending.active && recognizer->pending.down && touch_click_captures_world(&recognizer->pending)));
    touch_emit_key(recognizer, abort_capture ? TOUCH_VK_ESCAPE : back_key, true);
    release_held_inputs(recognizer, back_key);
    if (abort_capture) {
        touch_emit_key(recognizer, TOUCH_VK_ESCAPE, false);
        touch_emit_key(recognizer, back_key, true);
    }
    if (clear_catalog)
        touch_emit_simple(recognizer, TOUCH_EVENT_CLEAR_CATALOG);
    touch_clear(recognizer, false, false);
    touch_key_register(recognizer, back_key);
    touch_key_release_later(recognizer, back_key);
}

/* TouchLayer.controllerKey, plus one guard the Java lacks: a key sent while a text field has focus is typed into it, so the
 * pause (P) must wait (spec 2026-12-09 buttons, criterion 6). */
void touch_recognizer_controller_key(struct touch_recognizer *recognizer, uint32_t vk)
{
    struct touch_world *world = &recognizer->world;
    if (recognizer->flag.blocked || (world->context(world->user) & TOUCH_CONTEXT_TEXT_FOCUS) != 0)
        return;
    touch_key_tap(recognizer, vk);
}

void touch_recognizer_controller_scroll(struct touch_recognizer *recognizer, float x, float y,
                                        int amount)
{
    struct touch_world *world = &recognizer->world;
    struct touch_event scroll = {.kind = TOUCH_EVENT_SCROLL, .x = x, .y = y, .amount = amount};
    uint32_t kind;
    if (recognizer->flag.blocked || recognizer->pointer != TOUCH_NO_POINTER)
        return;
    touch_stop_fling(recognizer);
    kind = world->hit_kind(world->user, x, y);
    scroll.context = world->context(world->user);
    scroll.size = world->game_size(world->user);
    scroll.epoch = world->layout_epoch(world->user);
    if ((kind & (TOUCH_KIND_NATIVE_SCROLL | TOUCH_KIND_CATALOG_BIT)) != 0)
        touch_emit(recognizer, &scroll);
    else if ((kind & TOUCH_KIND_CLASS_MASK) == TOUCH_KIND_UI) {
        touch_emit_mouse_move(recognizer, x * (float)recognizer->config.width,
                              y * (float)recognizer->config.height, true);
        touch_emit_wheel(recognizer, amount * TOUCH_WHEEL_DETENT);
    }
}

/* Is the pointer over a list? The query is a round trip to the game thread, so a fresh answer is reused while the pan goes on
 * and the pointer stays put (spec 2026-12-09, criterion 6). */
static bool pan_over_list(struct touch_recognizer *recognizer, float x, float y)
{
    struct touch_pan_gate *gate = &recognizer->pan_gate;
    bool moved = fabsf(x - gate->x) > TOUCH_PAN_GATE_MOVE || fabsf(y - gate->y) > TOUCH_PAN_GATE_MOVE;
    bool stale = !gate->valid || recognizer->now_ms - gate->last_ms > TOUCH_PAN_GATE_GAP_MS;
    if (stale || moved) {
        uint32_t kind = recognizer->world.hit_kind(recognizer->world.user, x, y);
        *gate = (struct touch_pan_gate){.valid = true, .over_list = (kind & TOUCH_KIND_LIST_MASK) != 0, .x = x, .y = y};
    }
    gate->last_ms = recognizer->now_ms;
    return gate->over_list;
}

void touch_recognizer_controller_pan(struct touch_recognizer *recognizer, float x, float y, float dx, float dy)
{
    struct touch_event pan = {.kind = TOUCH_EVENT_CAMERA, .dx = dx, .dy = dy};
    if (recognizer->flag.blocked || recognizer->pointer != TOUCH_NO_POINTER || pan_over_list(recognizer, x, y))
        return;
    touch_emit(recognizer, &pan);
}

#define CONTROLLER_FINGER_ID 0x7FFF0001u

void touch_recognizer_controller_click(struct touch_recognizer *recognizer, float x, float y,
                                       bool right)
{
    float px = x * (float)recognizer->config.width, py = y * (float)recognizer->config.height;
    if (recognizer->flag.blocked || recognizer->pointer != TOUCH_NO_POINTER || recognizer->pending.active)
        return;
    recognizer->contacts[0] = (struct touch_contact){true, CONTROLLER_FINGER_ID, px, py};
    recognizer->contact_count = 1;
    touch_on_down(recognizer, CONTROLLER_FINGER_ID);
    if (right) {
        recognizer->long_press_timer.armed = false;
        touch_long_press(recognizer);
        recognizer->flag.consumed = true;
    }
    recognizer->now_ms += 1;
    touch_on_up(recognizer, CONTROLLER_FINGER_ID, true);
    recognizer->contact_count = 0;
}

bool touch_recognizer_choose_target(struct touch_recognizer *recognizer,
                                    const struct touch_world_target *target)
{
    struct touch_world *world = &recognizer->world;
    struct touch_click *chooser = &recognizer->chooser;
    bool valid = chooser->active && touch_world_matches(recognizer, chooser)
        && world->confirm_target(world->user, target->x, target->y, target->key)
        && touch_world_matches(recognizer, chooser);
    if (!valid) {
        touch_emit_notice(recognizer, TOUCH_NOTICE_TARGET_CHANGED);
        return false;
    }
    touch_point_target(recognizer, chooser, target);
    recognizer->pending = *chooser;
    chooser->active = false;
    touch_mouse_down(recognizer);
    recognizer->release_timer.armed = false;
    touch_click_release(recognizer);
    return true;
}
