#ifndef SWITCH_HOST_INPUT_SESSION_H
#define SWITCH_HOST_INPUT_SESSION_H

#include "input_bridge.h"
#include "preferences.h"

struct input_session {
    struct input_bridge bridge;
    struct touch_recognizer recognizer;
    struct pad_mapper mapper;
    struct preferences preferences;
    enum input_mode mode;
};

void input_session_init(struct input_session *session, const struct runtime_input_port *port,
                        const struct bridge_ui *ui, const struct touch_world *world,
                        const struct preferences *preferences, uint32_t width, uint32_t height);
enum input_frame_status input_session_update(struct input_session *session, const struct input_frame *frame);

#endif
