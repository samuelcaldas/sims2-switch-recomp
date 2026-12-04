/* touch_recognizer: event emission, key bookkeeping, timers and state clearing.
 * Every Java Handler.postDelayed becomes a touch_timer with a due time in the injected clock. */
#include <string.h>

#include "touch_internal.h"

bool touch_emit(struct touch_recognizer *recognizer, const struct touch_event *event)
{
    return recognizer->sink.emit(recognizer->sink.user, event);
}

void touch_emit_simple(struct touch_recognizer *recognizer, enum touch_event_kind kind)
{
    struct touch_event event = {.kind = kind};
    touch_emit(recognizer, &event);
}

void touch_emit_notice(struct touch_recognizer *recognizer, enum touch_notice notice)
{
    struct touch_event event = {.kind = TOUCH_EVENT_NOTICE, .notice = notice};
    touch_emit(recognizer, &event);
}

void touch_emit_mouse_move(struct touch_recognizer *recognizer, float x, float y, bool warp)
{
    struct touch_event event = {.kind = warp ? TOUCH_EVENT_MOUSE_WARP : TOUCH_EVENT_MOUSE_MOVE,
                                .x = x / (float)recognizer->config.width,
                                .y = y / (float)recognizer->config.height};
    touch_emit(recognizer, &event);
}

void touch_emit_button(struct touch_recognizer *recognizer, uint32_t button, bool down)
{
    struct touch_event event = {.kind = TOUCH_EVENT_MOUSE_BUTTON, .button = button, .down = down};
    touch_emit(recognizer, &event);
}

void touch_emit_wheel(struct touch_recognizer *recognizer, int amount)
{
    struct touch_event event = {.kind = TOUCH_EVENT_MOUSE_WHEEL, .amount = amount};
    touch_emit(recognizer, &event);
}

void touch_emit_key(struct touch_recognizer *recognizer, uint32_t vk, bool down)
{
    struct touch_event event = {.kind = TOUCH_EVENT_KEY, .vk = vk, .down = down};
    touch_emit(recognizer, &event);
}

void touch_camera_contact(struct touch_recognizer *recognizer, bool active)
{
    struct touch_event event = {.kind = TOUCH_EVENT_CAMERA_CONTACT, .down = active};
    if (recognizer->flag.camera_contact == active)
        return;
    recognizer->flag.camera_contact = active;
    touch_emit(recognizer, &event);
}

static struct touch_key_hold *find_key(struct touch_recognizer *recognizer, uint32_t vk)
{
    for (int index = 0; index < TOUCH_MAX_KEYS; ++index)
        if (recognizer->keys[index].count > 0 && recognizer->keys[index].vk == vk)
            return &recognizer->keys[index];
    return NULL;
}

static struct touch_key_hold *free_key(struct touch_recognizer *recognizer)
{
    for (int index = 0; index < TOUCH_MAX_KEYS; ++index)
        if (recognizer->keys[index].count == 0)
            return &recognizer->keys[index];
    return NULL;
}

/* TouchLayer.key: reference counted; only the 0 <-> 1 transitions reach the game. */
void touch_key(struct touch_recognizer *recognizer, uint32_t vk, bool down)
{
    struct touch_key_hold *hold = find_key(recognizer, vk);
    int before = hold ? hold->count : 0;
    int after = before + (down ? 1 : -1);
    if (after < 0)
        after = 0;
    if (hold == NULL && down)
        hold = free_key(recognizer);
    if (hold == NULL)
        return;
    hold->vk = vk;
    hold->count = after;
    if ((before == 0) != (after == 0))
        touch_emit_key(recognizer, vk, down);
}

/* TouchLayer `keys.put(vk, 1)`: remember a key as held without sending anything. */
void touch_key_register(struct touch_recognizer *recognizer, uint32_t vk)
{
    struct touch_key_hold *hold = free_key(recognizer);
    if (hold != NULL)
        *hold = (struct touch_key_hold){vk, 1};
}

void touch_key_release_later(struct touch_recognizer *recognizer, uint32_t vk)
{
    for (int index = 0; index < TOUCH_MAX_KEYS; ++index) {
        struct touch_key_release *release = &recognizer->key_releases[index];
        if (release->armed)
            continue;
        *release = (struct touch_key_release){true, vk, recognizer->now_ms + TOUCH_KEY_RELEASE_MS};
        return;
    }
}

void touch_key_tap(struct touch_recognizer *recognizer, uint32_t vk)
{
    touch_key(recognizer, vk, true);
    touch_key_release_later(recognizer, vk);
}

void touch_arm(struct touch_timer *timer, uint64_t due_ms)
{
    timer->armed = true;
    timer->due_ms = due_ms;
}

void touch_cancel_all_timers(struct touch_recognizer *recognizer)
{
    memset(recognizer->key_releases, 0, sizeof recognizer->key_releases);
    recognizer->long_press_timer.armed = false;
    recognizer->press_timer.armed = false;
    recognizer->release_timer.armed = false;
    recognizer->fling_timer.armed = false;
}

struct due_item {
    struct touch_timer *timer;
    struct touch_key_release *key;
    uint64_t due_ms;
    bool found;
};

static void consider(struct due_item *best, struct touch_timer *timer,
                     struct touch_key_release *key, uint64_t due_ms, uint64_t until_ms)
{
    if (due_ms > until_ms || (best->found && best->due_ms <= due_ms))
        return;
    *best = (struct due_item){timer, key, due_ms, true};
}

static struct due_item earliest(struct touch_recognizer *recognizer, uint64_t until_ms)
{
    struct touch_timer *list[] = {&recognizer->long_press_timer, &recognizer->press_timer,
                                  &recognizer->release_timer, &recognizer->fling_timer};
    struct due_item best = {NULL, NULL, 0, false};
    for (int index = 0; index < 4; ++index)
        if (list[index]->armed)
            consider(&best, list[index], NULL, list[index]->due_ms, until_ms);
    for (int index = 0; index < TOUCH_MAX_KEYS; ++index)
        if (recognizer->key_releases[index].armed)
            consider(&best, NULL, &recognizer->key_releases[index],
                     recognizer->key_releases[index].due_ms, until_ms);
    return best;
}

static void fire(struct touch_recognizer *recognizer, const struct due_item *item)
{
    recognizer->now_ms = item->due_ms;
    if (item->key != NULL) {
        item->key->armed = false;
        touch_key(recognizer, item->key->vk, false);
        return;
    }
    item->timer->armed = false;
    if (item->timer == &recognizer->long_press_timer)
        touch_long_press(recognizer);
    else if (item->timer == &recognizer->press_timer)
        touch_click_press(recognizer);
    else if (item->timer == &recognizer->release_timer)
        touch_click_release(recognizer);
    else
        touch_fling_tick(recognizer);
}

/* Fire every timer due at or before `until_ms`, earliest first, then move the clock there. */
void touch_run_timers(struct touch_recognizer *recognizer, uint64_t until_ms)
{
    struct due_item item = earliest(recognizer, until_ms);
    while (item.found) {
        fire(recognizer, &item);
        item = earliest(recognizer, until_ms);
    }
    if (until_ms > recognizer->now_ms)
        recognizer->now_ms = until_ms;
}
