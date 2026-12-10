/* touch_recognizer: controller buttons that become game hotkeys by context (Plus: Options, L/R: floors).
 * Spec: docs/superpowers/specs/2026-12-09-switch-controller-buttons-design.md. GamepadLayer.java has neither (owner decision
 * 2026-12-09). The other controller helpers (key, scroll, pan, click) are in touch_back.c. */
#include "touch_internal.h"

/* Options is open when its flag is set and no dialog or text field sits over it: the same test as TouchLayer.back(). */
#define TOUCH_OPTIONS_OPEN_MASK (TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_MODAL | TOUCH_CONTEXT_TEXT_FOCUS)

static bool controller_idle(const struct touch_recognizer *recognizer)
{
    return !recognizer->flag.blocked && recognizer->pointer == TOUCH_NO_POINTER;
}

/* Exactly one lot mode and nothing else (no dialog, text field, chooser, Options, Create-a-Sim): the floor swipe's test. */
static bool in_lot_mode(uint32_t mode)
{
    return mode == TOUCH_CONTEXT_LIVE || mode == TOUCH_CONTEXT_BUY || mode == TOUCH_CONTEXT_BUILD;
}

void touch_recognizer_controller_options(struct touch_recognizer *recognizer)
{
    struct touch_world *world = &recognizer->world;
    uint32_t mode;
    if (!controller_idle(recognizer))
        return;
    mode = world->context(world->user);
    if ((mode & TOUCH_OPTIONS_OPEN_MASK) == TOUCH_CONTEXT_OPTIONS)
        touch_recognizer_back(recognizer);
    else if (mode == TOUCH_CONTEXT_TOWN || in_lot_mode(mode))
        touch_key_tap(recognizer, TOUCH_VK_F5_OPTIONS);
}

void touch_recognizer_controller_floor(struct touch_recognizer *recognizer, int direction)
{
    struct touch_world *world = &recognizer->world;
    if (!controller_idle(recognizer) || direction == 0)
        return;
    if (in_lot_mode(world->context(world->user)))
        touch_key_tap(recognizer, direction > 0 ? TOUCH_VK_PAGE_UP : TOUCH_VK_PAGE_DOWN);
}
