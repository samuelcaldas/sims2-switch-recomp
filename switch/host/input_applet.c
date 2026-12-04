#include "input_applet.h"
#include "hid_snapshot.h"

static void operation_mode(AppletHookType type, void *user)
{
    struct input_applet *input = user;
    if (type == AppletHookType_OnOperationMode)
        input->mode = appletGetOperationMode() == AppletOperationMode_Console
            ? INPUT_MODE_DOCKED : INPUT_MODE_HANDHELD;
}

void input_applet_start(struct input_applet *input)
{
    input->clock = monotonic_clock_platform();
    operation_mode(AppletHookType_OnOperationMode, input);
    appletHook(&input->hook, operation_mode, input);
}

void input_applet_stop(struct input_applet *input)
{
    appletUnhook(&input->hook);
}

enum input_frame_status input_applet_update(struct input_applet *input, struct input_session *session)
{
    struct hid_snapshot snapshot;
    struct input_frame frame;
    hid_libnx_read(&snapshot);
    enum input_frame_status status = hid_snapshot_to_frame(&snapshot, input->clock.now_ms(input->clock.user),
                                                           input->mode, &frame);
    if (status != INPUT_FRAME_OK)
        return status;
    return input_session_update(session, &frame);
}
