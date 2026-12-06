#include "input_session.h"

void input_session_init(struct input_session *session, const struct runtime_input_port *port,
                        const struct bridge_ui *ui, const struct touch_world *world,
                        const struct preferences *preferences, uint32_t width, uint32_t height)
{
    struct touch_config config;
    session->preferences = *preferences;
    preferences_clamp(&session->preferences);
    session->mode = INPUT_MODE_COUNT;
    input_bridge_init(&session->bridge, port, ui, width, height);
    touch_config_default(&config, width, height);
    touch_recognizer_init(&session->recognizer, &config, world, input_bridge_touch_sink(&session->bridge));
    pad_mapper_init(&session->mapper, input_bridge_pad_sink(&session->bridge));
    input_bridge_attach_recognizer(&session->bridge, &session->recognizer);
    desktop_input_init(&session->desktop, input_bridge_desktop_sink(&session->bridge), DESKTOP_MOUSE_SENSITIVITY);
}

static void apply_mode(struct input_session *session, enum input_mode mode)
{
    const struct control_profile *profile = preferences_profile(&session->preferences, mode);
    touch_recognizer_release(&session->recognizer);
    session->recognizer.config.ui_swipe_controls = profile->ui_swipe_controls;
    session->recognizer.config.target_radius = profile->world_target_radius;
    pad_mapper_profile(&session->mapper, profile->pointer_speed_percent / 100.0f,
                       profile->acceleration_percent / 100.0f, profile->stick_deadzone_percent / 100.0f);
    session->mode = mode;
}

enum input_frame_status input_session_update(struct input_session *session, const struct input_frame *frame)
{
    enum input_frame_status status = input_frame_validate(frame);
    if (status != INPUT_FRAME_OK)
        return status;
    if (session->mode != frame->mode)
        apply_mode(session, frame->mode);
    if (frame->mode == INPUT_MODE_HANDHELD)
        touch_recognizer_update(&session->recognizer, frame);
    else
        touch_recognizer_tick(&session->recognizer, frame->timestamp_ms);
    return pad_mapper_update(&session->mapper, frame);
}

unsigned input_session_update_desktop(struct input_session *session, const struct desktop_frame *frame)
{
    return desktop_input_update(&session->desktop, frame);
}

unsigned input_session_release_desktop(struct input_session *session)
{
    return desktop_input_release(&session->desktop);
}
