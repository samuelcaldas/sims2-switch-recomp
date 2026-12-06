#include "input_applet.h"
#include "hid_snapshot.h"

#include <stdio.h>

#define INPUT_APPLET_REJECTION_LOG_LIMIT 4u

static void operation_mode(AppletHookType type, void *user)
{
    struct input_applet *input = user;
    if (type == AppletHookType_OnOperationMode)
        atomic_store(&input->mode, appletGetOperationMode() == AppletOperationMode_Console
            ? INPUT_MODE_DOCKED : INPUT_MODE_HANDHELD);
}

void input_applet_start(struct input_applet *input)
{
    input->clock = monotonic_clock_platform();
    pad_trace_init(&input->trace);
    operation_mode(AppletHookType_OnOperationMode, input);
    appletHook(&input->hook, operation_mode, input);
}

void input_applet_log_to(struct input_applet *input, void (*log_line)(const char *line))
{
    input->log_line = log_line;
}

void input_applet_stop(struct input_applet *input)
{
    appletUnhook(&input->hook);
}

static void trace_pad(struct input_applet *input, const struct hid_snapshot *snapshot)
{
    char line[PAD_TRACE_LINE_BYTES];
    if (input->log_line && pad_trace_observe(&input->trace, snapshot, atomic_load(&input->mode), line, sizeof line) > 0)
        input->log_line(line);
}

/* A rejected frame used to vanish without a trace; the first few are named in the log. */
static void trace_rejection(struct input_applet *input, enum input_frame_status status)
{
    char line[PAD_TRACE_LINE_BYTES];
    if (status == INPUT_FRAME_OK || !input->log_line || input->rejected_logged >= INPUT_APPLET_REJECTION_LOG_LIMIT)
        return;
    ++input->rejected_logged;
    snprintf(line, sizeof line, "SIMS2_SWITCH_INPUT error=frame status=%d", (int)status);
    input->log_line(line);
}

enum input_frame_status input_applet_read_frame(struct input_applet *input, struct input_frame *frame)
{
    struct hid_snapshot snapshot;
    enum input_frame_status status;
    hid_libnx_read(&snapshot);
    trace_pad(input, &snapshot);
    status = hid_snapshot_to_frame(&snapshot, input->clock.now_ms(input->clock.user), atomic_load(&input->mode), frame);
    trace_rejection(input, status);
    return status;
}

enum input_frame_status input_applet_update(struct input_applet *input, struct input_session *session)
{
    struct input_frame frame;
    enum input_frame_status status = input_applet_read_frame(input, &frame);
    return status == INPUT_FRAME_OK ? input_session_update(session, &frame) : status;
}
