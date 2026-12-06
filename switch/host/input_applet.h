#ifndef SWITCH_HOST_INPUT_APPLET_H
#define SWITCH_HOST_INPUT_APPLET_H

#include <switch.h>
#include <stdatomic.h>
#include "input_session.h"
#include "pad_trace.h"
#include "platform_services.h"

struct input_applet {
    AppletHookCookie hook;
    struct monotonic_clock clock;
    _Atomic enum input_mode mode;
    struct pad_trace trace;
    void (*log_line)(const char *line);
    unsigned rejected_logged;
};

void input_applet_start(struct input_applet *input);
/* Lines from pad_trace go to log_line (the file log); NULL, the default, logs nothing. */
void input_applet_log_to(struct input_applet *input, void (*log_line)(const char *line));
void input_applet_stop(struct input_applet *input);
enum input_frame_status input_applet_read_frame(struct input_applet *input, struct input_frame *frame);
enum input_frame_status input_applet_update(struct input_applet *input, struct input_session *session);

#endif
