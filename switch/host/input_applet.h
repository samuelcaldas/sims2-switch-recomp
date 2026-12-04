#ifndef SWITCH_HOST_INPUT_APPLET_H
#define SWITCH_HOST_INPUT_APPLET_H

#include <switch.h>
#include <stdatomic.h>
#include "input_session.h"
#include "platform_services.h"

struct input_applet {
    AppletHookCookie hook;
    struct monotonic_clock clock;
    _Atomic enum input_mode mode;
};

void input_applet_start(struct input_applet *input);
void input_applet_stop(struct input_applet *input);
enum input_frame_status input_applet_read_frame(struct input_applet *input, struct input_frame *frame);
enum input_frame_status input_applet_update(struct input_applet *input, struct input_session *session);

#endif
