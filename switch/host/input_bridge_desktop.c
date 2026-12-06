/* Desktop (USB mouse and keyboard) events to the game runtime. See input_bridge.h.
 * Mirrors GameActivity.nativeMouseMove(relative), nativeMouseButton, nativeMouseWheel and nativeKey
 * in android_main.c, and the finger release DesktopInput.pointer does on a press. */
#include "input_bridge.h"

/* TouchLayer.fingerOwnsCursor: a finger gesture holds the pointer or has a click waiting. It reads the
 * recogniser's public state (stream, pending click, held mouse button) the same way the Java does. */
static bool finger_owns_cursor(const struct touch_recognizer *recognizer)
{
    return recognizer->flag.stream || recognizer->pending.active || recognizer->flag.held;
}

static void announce_intent(const struct input_bridge *bridge)
{
    bridge->port.pointer_intent(bridge->port.user);
}

static void desktop_move(void *user, int dx, int dy)
{
    struct input_bridge *bridge = user;
    if (dx != 0 || dy != 0)
        announce_intent(bridge);
    bridge->port.mouse_move(bridge->port.user, dx, dy);
}

static void release_finger(struct input_bridge *bridge)
{
    if (bridge->recognizer && finger_owns_cursor(bridge->recognizer))
        touch_recognizer_release(bridge->recognizer);
}

static void desktop_button(void *user, int button, bool down)
{
    struct input_bridge *bridge = user;
    if (down)
        release_finger(bridge);
    if (down && button >= 0 && button <= INPUT_BRIDGE_MAX_MOUSE_BUTTON)
        announce_intent(bridge);
    bridge->port.mouse_button(bridge->port.user, button, down);
}

static void desktop_wheel(void *user, int units)
{
    struct input_bridge *bridge = user;
    if (units != 0)
        announce_intent(bridge);
    bridge->port.mouse_wheel(bridge->port.user, units);
}

static void desktop_key(void *user, uint32_t vk, bool down)
{
    struct input_bridge *bridge = user;
    if (vk > 0 && vk <= INPUT_BRIDGE_MAX_VIRTUAL_KEY)
        bridge->port.key(bridge->port.user, vk, down);
}

struct desktop_sink input_bridge_desktop_sink(struct input_bridge *bridge)
{
    return (struct desktop_sink){bridge, desktop_move, desktop_button, desktop_wheel, desktop_key};
}
