/* input_bridge: connects touch_recognizer and pad_mapper events to the game runtime.
 *
 * Purpose: replaces the JNI calls of GameActivity/TouchLayer/GamepadLayer. Coordinates arrive
 * view-normalised (0..1); the bridge converts them to game pixels through view_fit and calls the
 * runtime_input_port with the same guards as android_main.c: keys outside 1..255 and mouse buttons
 * outside 0..7 are filtered, a pointer-intent call precedes pointer motion, clicks and wheel,
 * scroll/fling/catalog events with an epoch above UINT32_MAX or a non-finite point return false
 * without calling the runtime. UI events (cheats, text, notices, target chooser)
 * go to optional bridge_ui callbacks; a NULL callback drops that event. Controller events (click, key, scroll,
 * D-pad pan, Options, floors, back) go through the attached recogniser and are dropped when none is attached.
 *
 * Desktop input (input_bridge_desktop.c): the sink for desktop_input, the USB mouse and keyboard.
 * It repeats what GameActivity.nativeMouseMove(relative), nativeMouseButton, nativeMouseWheel and
 * nativeKey do in android_main.c: a pointer-intent call before a non-zero relative move, before a
 * button press with an index 0..7 and before a non-zero wheel; keys outside 1..255 are dropped. A
 * mouse press first releases a finger gesture that owns the cursor (DesktopInput.pointer calls
 * TouchLayer.releaseFingerInput when fingerOwnsCursor), through the attached recogniser.
 */
#ifndef SWITCH_HOST_INPUT_BRIDGE_H
#define SWITCH_HOST_INPUT_BRIDGE_H

#include "desktop_input.h"
#include "pad_mapper.h"
#include "runtime_input_port.h"
#include "touch_recognizer.h"
#include "view_fit.h"

#define INPUT_BRIDGE_MAX_VIRTUAL_KEY 255
#define INPUT_BRIDGE_MAX_MOUSE_BUTTON 7

struct bridge_ui {
    void *user;
    void (*cheats_requested)(void *user);
    void (*cheat_menu_hint)(void *user);
    void (*text_requested)(void *user, float x, float y);
    void (*notice)(void *user, enum touch_notice notice);
    void (*target_chooser)(void *user, uint32_t count);
};

struct input_bridge {
    struct runtime_input_port port;
    struct bridge_ui ui;
    struct view_fit fit;
    struct touch_recognizer *recognizer; /* controller click/key/scroll/back go through it; may be NULL */
};

/* `port` must have every function set; `ui` may be NULL. View size is in pixels. */
void input_bridge_init(struct input_bridge *bridge, const struct runtime_input_port *port,
                       const struct bridge_ui *ui, float view_width, float view_height);

void input_bridge_attach_recognizer(struct input_bridge *bridge, struct touch_recognizer *recognizer);

struct touch_event_sink input_bridge_touch_sink(struct input_bridge *bridge);
struct pad_sink input_bridge_pad_sink(struct input_bridge *bridge);

/* The sink for desktop_input (input_bridge_desktop.c); `bridge` must outlive it. */
struct desktop_sink input_bridge_desktop_sink(struct input_bridge *bridge);

#endif
