#ifndef SWITCH_HOST_INPUT_SESSION_H
#define SWITCH_HOST_INPUT_SESSION_H

#include "desktop_input.h"
#include "input_bridge.h"
#include "preferences.h"

struct input_session {
    struct input_bridge bridge;
    struct touch_recognizer recognizer;
    struct pad_mapper mapper;
    struct preferences preferences;
    struct desktop_input desktop; /* USB mouse and keyboard; independent of the mode */
    enum input_mode mode;
};

void input_session_init(struct input_session *session, const struct runtime_input_port *port,
                        const struct bridge_ui *ui, const struct touch_world *world,
                        const struct preferences *preferences, uint32_t width, uint32_t height);
enum input_frame_status input_session_update(struct input_session *session, const struct input_frame *frame);

/* One USB mouse and keyboard frame, in handheld and docked mode alike. Returns the desktop_source
 * bits that emitted an event. A mouse press first releases a finger gesture that owns the cursor. */
unsigned input_session_update_desktop(struct input_session *session, const struct desktop_frame *frame);

/* Lift every desktop button and key still held (DesktopInput.release). */
unsigned input_session_release_desktop(struct input_session *session);

#endif
