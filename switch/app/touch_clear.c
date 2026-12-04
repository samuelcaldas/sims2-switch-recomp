/* touch_recognizer: clearing gesture state (TouchLayer.clear / releaseAll). */
#include <string.h>

#include "touch_internal.h"

static void send_releases(struct touch_recognizer *recognizer, bool escape)
{
    if (escape)
        touch_emit_key(recognizer, TOUCH_VK_ESCAPE, true);
    if (recognizer->flag.held)
        touch_emit_button(recognizer, 0, false);
    if (recognizer->pending.active && recognizer->pending.down)
        touch_emit_button(recognizer, recognizer->pending.button, false);
    for (int index = 0; index < TOUCH_MAX_KEYS; ++index)
        if (recognizer->keys[index].count > 0)
            touch_emit_key(recognizer, recognizer->keys[index].vk, false);
    if (escape)
        touch_emit_key(recognizer, TOUCH_VK_ESCAPE, false);
}

static void reset_flags(struct touch_recognizer *recognizer)
{
    struct touch_flags *flag = &recognizer->flag;
    bool blocked = flag->blocked, camera_contact = flag->camera_contact;
    memset(flag, 0, sizeof *flag);
    flag->blocked = blocked;
    flag->camera_contact = camera_contact;
    recognizer->pointer = TOUCH_NO_POINTER;
    recognizer->second = TOUCH_NO_POINTER;
    memset(recognizer->chord_points, 0, sizeof recognizer->chord_points);
    recognizer->scroll_rest = 0;
}

/* `send` false drops state without telling the game (back() already sent what it needed). */
void touch_clear(struct touch_recognizer *recognizer, bool send, bool escape)
{
    touch_stop_fling(recognizer);
    touch_velocity_reset(recognizer);
    touch_cancel_all_timers(recognizer);
    if (send)
        touch_camera_contact(recognizer, false);
    else
        recognizer->flag.camera_contact = false;
    if (send)
        send_releases(recognizer, escape);
    memset(recognizer->keys, 0, sizeof recognizer->keys);
    recognizer->pending.active = false;
    recognizer->pending.down = false;
    reset_flags(recognizer);
}

void touch_release_all(struct touch_recognizer *recognizer)
{
    bool escape = recognizer->flag.held_world
        || (recognizer->pending.active && recognizer->pending.down
            && touch_click_captures_world(&recognizer->pending));
    touch_clear(recognizer, true, escape);
}
