/* touch_recognizer: controller buttons that become game hotkeys by context (Plus: Options, L/R: floors, Y: speed, R3: centre).
 * Specs: docs/superpowers/specs/2026-12-09-switch-controller-buttons-design.md and
 * docs/superpowers/specs/2026-12-10-switch-controller-speed-center-design.md. GamepadLayer.java has none of them (owner decisions
 * 2026-12-09 and 2026-12-10). The other controller helpers (key, scroll, pan, click) are in touch_back.c. */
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

/* Exactly Live and nothing else: the speed keys have no known meaning in Buy and Build, Town has no active Sim, and Enter
 * confirms a dialog or is typed into a text field, so every other flag keeps both buttons quiet. */
static bool controller_in_live(const struct touch_recognizer *recognizer)
{
    const struct touch_world *world = &recognizer->world;
    return controller_idle(recognizer) && world->context(world->user) == TOUCH_CONTEXT_LIVE;
}

void touch_recognizer_controller_speed(struct touch_recognizer *recognizer)
{
    if (!controller_in_live(recognizer))
        return;
    recognizer->controller_speed = (recognizer->controller_speed + 1) % TOUCH_SPEED_COUNT;
    touch_key_tap(recognizer, TOUCH_VK_SPEED_NORMAL + (uint32_t)recognizer->controller_speed);
}

void touch_recognizer_controller_center(struct touch_recognizer *recognizer)
{
    if (controller_in_live(recognizer))
        touch_key_tap(recognizer, TOUCH_VK_ENTER_CENTER);
}

/* Called on every tick with the game context: the speed belongs to the lot, so leaving it for the neighbourhood or for
 * Create-a-Sim restarts the cycle at Normal (INFERRED that a lot starts at Normal). Options or a dialog over the lot do not. */
void touch_controller_sync(struct touch_recognizer *recognizer, uint32_t context)
{
    if ((context & (TOUCH_CONTEXT_TOWN | TOUCH_CONTEXT_CAS)) != 0)
        recognizer->controller_speed = 0;
}
