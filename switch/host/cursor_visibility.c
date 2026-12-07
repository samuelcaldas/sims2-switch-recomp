/* cursor_visibility: see cursor_visibility.h. */
#include "cursor_visibility.h"

#include <math.h>

#include "desktop_input.h"
#include "pad_mapper.h"

void cursor_visibility_init(struct cursor_visibility *visibility)
{
    visibility->shown = false;
    visibility->previous_buttons = 0;
}

static bool pad_pointed(const struct input_frame *frame, uint32_t previous_buttons, float deadzone)
{
    uint32_t pressed = frame->button_mask & ~previous_buttons;
    if (pressed & (INPUT_BUTTON_A | INPUT_BUTTON_X))
        return true;
    return pad_normalize_axis(frame->left_stick.x, deadzone) != 0.0f ||
           pad_normalize_axis(frame->left_stick.y, deadzone) != 0.0f;
}

void cursor_visibility_observe(struct cursor_visibility *visibility, const struct input_frame *frame,
                               unsigned desktop_sources, float deadzone)
{
    if (desktop_sources & DESKTOP_SOURCE_MOUSE)
        visibility->shown = true;
    if (!frame)
        return;
    if (frame->touch_count > 0 && !(desktop_sources & DESKTOP_SOURCE_MOUSE))
        visibility->shown = false;
    else if (frame->touch_count == 0 && pad_pointed(frame, visibility->previous_buttons, deadzone))
        visibility->shown = true;
    visibility->previous_buttons = frame->button_mask;
}

bool cursor_visibility_shown(const struct cursor_visibility *visibility)
{
    return visibility->shown;
}
