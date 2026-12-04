/* touch_recognizer: mouse capture and the long press action (TouchLayer.startCapture, longPress). */
#include <string.h>

#include "touch_internal.h"

static bool is_class(uint32_t kind, uint32_t value) { return (kind & TOUCH_KIND_CLASS_MASK) == value; }

void touch_start_capture(struct touch_recognizer *recognizer, float x, float y)
{
    uint32_t step = recognizer->origin_kind >> TOUCH_KIND_DRAG_STEP_SHIFT;
    float scale;
    touch_camera_contact(recognizer, false);
    touch_emit_mouse_move(recognizer, x, y, false);
    touch_emit_button(recognizer, 0, true);
    recognizer->flag.held = true;
    if (step != 0) {
        scale = fminf((float)recognizer->origin_width / (float)(uint32_t)recognizer->origin_size,
                      (float)recognizer->origin_height / (float)(uint32_t)(recognizer->origin_size >> 32));
        touch_emit_mouse_move(recognizer, x + (float)step * scale, y, false);
    }
    recognizer->flag.held_world = is_class(recognizer->origin_kind, TOUCH_KIND_WORLD)
        && (recognizer->origin_context & TOUCH_CONTEXT_CAS) == 0;
}

void touch_cancel_world_capture(struct touch_recognizer *recognizer)
{
    touch_camera_contact(recognizer, false);
    recognizer->long_press_timer.armed = false;
    if (recognizer->flag.held_world) {
        touch_key(recognizer, TOUCH_VK_ESCAPE, true);
        touch_emit_button(recognizer, 0, false);
        recognizer->flag.held = false;
        recognizer->flag.held_world = false;
        touch_key_release_later(recognizer, TOUCH_VK_ESCAPE);
    }
    recognizer->flag.consumed = true;
    recognizer->flag.multi = true;
    recognizer->flag.camera = false;
    recognizer->flag.ui_pan = false;
}

static bool long_press_catalog(struct touch_recognizer *recognizer)
{
    struct touch_event info = {.kind = TOUCH_EVENT_CATALOG_INFO, .context = recognizer->origin_context,
                               .size = recognizer->origin_size, .epoch = recognizer->origin_epoch};
    if ((recognizer->origin_kind & 65u) != 65u
        || (recognizer->origin_context & (TOUCH_CONTEXT_BUY | TOUCH_CONTEXT_BUILD)) == 0
        || !touch_stable_origin(recognizer))
        return false;
    info.x = recognizer->down_x / (float)recognizer->origin_width;
    info.y = recognizer->down_y / (float)recognizer->origin_height;
    touch_emit(recognizer, &info);
    return true;
}

/* TouchLayer.longPress: the 450 ms action, chosen by what the finger landed on. */
void touch_long_press(struct touch_recognizer *recognizer)
{
    struct touch_flags *flag = &recognizer->flag;
    uint32_t kind = recognizer->origin_kind;
    if (flag->blocked || recognizer->pointer == TOUCH_NO_POINTER || flag->dragging || flag->multi
        || flag->consumed)
        return;
    flag->long_pressed = true;
    flag->chord_possible = false;
    if ((kind & TOUCH_KIND_MORE_BUTTON) != 0 && touch_stable_origin(recognizer)) {
        flag->consumed = true;
        touch_emit_simple(recognizer, TOUCH_EVENT_CHEATS_REQUESTED);
        return;
    }
    flag->consumed = long_press_catalog(recognizer);
    if (!flag->consumed && (kind & TOUCH_KIND_HOLD_BUTTON) != 0 && (kind & (4u | 16u)) == 0
        && touch_stable_origin(recognizer)) {
        flag->consumed = true;
        touch_start_capture(recognizer, recognizer->down_x, recognizer->down_y);
        flag->held_button = true;
    }
    if (!flag->consumed && is_class(kind, TOUCH_KIND_UI) && (kind & (4u | 16u)) == 0
        && touch_stable_origin(recognizer)) {
        flag->consumed = true;
        touch_click(recognizer);
        recognizer->pending.button = 1;
        recognizer->press_timer.due_ms = recognizer->now_ms;
    }
}
