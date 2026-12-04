/* input_bridge: connects touch_recognizer and pad_mapper events to the game runtime.
 *
 * Purpose: replaces the JNI calls of GameActivity/TouchLayer/GamepadLayer. Coordinates arrive
 * view-normalised (0..1); the bridge converts them to game pixels through view_fit and calls the
 * runtime_input_port with the same guards as android_main.c: keys outside 1..255 and mouse buttons
 * outside 0..7 are filtered, a pointer-intent call precedes pointer motion, clicks and wheel,
 * scroll/fling/catalog events with an epoch above UINT32_MAX or a non-finite point return false
 * without calling the runtime. UI events (cheats, text, notices, target chooser, settings, help)
 * go to optional bridge_ui callbacks; a NULL callback drops that event.
 */
#ifndef SWITCH_HOST_INPUT_BRIDGE_H
#define SWITCH_HOST_INPUT_BRIDGE_H

#include "pad_mapper.h"
#include "runtime_input_port.h"
#include "touch_recognizer.h"
#include "view_fit.h"

struct bridge_ui {
    void *user;
    void (*cheats_requested)(void *user);
    void (*cheat_menu_hint)(void *user);
    void (*text_requested)(void *user, float x, float y);
    void (*notice)(void *user, enum touch_notice notice);
    void (*target_chooser)(void *user, uint32_t count);
    void (*settings_requested)(void *user);
    void (*help_notice)(void *user);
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

#endif
