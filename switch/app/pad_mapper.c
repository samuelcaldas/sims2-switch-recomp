/* pad_mapper: GamepadLayer.java for Switch. See pad_mapper.h for the contract and deviations. */
#include "pad_mapper.h"

#include <math.h>

static float clampf(float value, float low, float high)
{
    return fmaxf(low, fminf(high, value));
}

float pad_normalize_axis(float value, float flat)
{
    float magnitude;
    if (!isfinite(value) || !isfinite(flat))
        return 0.0f;
    flat = clampf(flat, PAD_STICK_DEADZONE_MIN, PAD_STICK_DEADZONE_MAX);
    magnitude = clampf((fabsf(value) - flat) / (1.0f - flat), 0.0f, 1.0f);
    return copysignf(magnitude * magnitude, value);
}

void pad_mapper_init(struct pad_mapper *mapper, struct pad_sink sink)
{
    *mapper = (struct pad_mapper){.sink = sink, .x = 0.5f, .y = 0.5f,
        .pointer_speed = 1.0f, .acceleration_scale = 1.0f, .deadzone = PAD_STICK_DEADZONE};
}

void pad_mapper_profile(struct pad_mapper *mapper, float speed, float acceleration, float deadzone)
{
    mapper->pointer_speed = speed;
    mapper->acceleration_scale = acceleration;
    mapper->deadzone = deadzone;
    mapper->hold_ms = 0;
}

void pad_mapper_release(struct pad_mapper *mapper)
{
    mapper->previous_buttons = 0;
    mapper->hold_ms = 0;
    mapper->started = false;
}

static void emit(struct pad_mapper *mapper, struct pad_event event)
{
    mapper->sink.emit(mapper->sink.user, &event);
}

static void emit_scroll(struct pad_mapper *mapper, uint64_t now_ms, int amount)
{
    bool too_soon = mapper->scrolled && now_ms - mapper->last_scroll_ms < PAD_DPAD_REPEAT_MS;
    if (too_soon)
        return;
    mapper->scrolled = true;
    mapper->last_scroll_ms = now_ms;
    emit(mapper, (struct pad_event){.kind = PAD_EVENT_SCROLL, .x = mapper->x, .y = mapper->y, .amount = amount});
}

static void handle_dpad(struct pad_mapper *mapper, uint32_t pressed, uint64_t now_ms)
{
    if ((pressed & (INPUT_BUTTON_DPAD_UP | INPUT_BUTTON_DPAD_LEFT)) != 0)
        emit_scroll(mapper, now_ms, 1);
    if ((pressed & (INPUT_BUTTON_DPAD_DOWN | INPUT_BUTTON_DPAD_RIGHT)) != 0)
        emit_scroll(mapper, now_ms, -1);
}

static void handle_pressed(struct pad_mapper *mapper, uint32_t pressed, uint64_t now_ms)
{
    bool docked = mapper->mode == INPUT_MODE_DOCKED;
    if (docked && (pressed & INPUT_BUTTON_A) != 0)
        emit(mapper, (struct pad_event){.kind = PAD_EVENT_CLICK, .x = mapper->x, .y = mapper->y});
    if (docked && (pressed & INPUT_BUTTON_X) != 0)
        emit(mapper, (struct pad_event){.kind = PAD_EVENT_CLICK, .x = mapper->x, .y = mapper->y, .right = true});
    if ((pressed & INPUT_BUTTON_B) != 0)
        emit(mapper, (struct pad_event){.kind = PAD_EVENT_BACK});
    if ((pressed & INPUT_BUTTON_Y) != 0)
        emit(mapper, (struct pad_event){.kind = PAD_EVENT_KEY, .vk = PAD_VK_PAUSE_KEY});
    if ((pressed & INPUT_BUTTON_PLUS) != 0)
        emit(mapper, (struct pad_event){.kind = PAD_EVENT_SETTINGS_REQUESTED});
    if ((pressed & INPUT_BUTTON_MINUS) != 0)
        emit(mapper, (struct pad_event){.kind = PAD_EVENT_HELP_NOTICE});
    handle_dpad(mapper, pressed, now_ms);
}

/* Pointer speed multiplier: 1 at the start of a push, ramping linearly to the cap. */
static float acceleration(const struct pad_mapper *mapper)
{
    float progress = fminf(1.0f, (float)mapper->hold_ms / (float)PAD_ACCEL_RAMP_MS);
    return 1.0f + (PAD_ACCEL_MAX_MULTIPLIER - 1.0f) * progress * mapper->acceleration_scale;
}

static void move_pointer(struct pad_mapper *mapper, float ax, float ay, bool slow, float dt)
{
    float speed = slow ? PAD_POINTER_SLOW_SPEED : PAD_POINTER_SPEED;
    bool pushing = ax != 0.0f || ay != 0.0f;
    if (!pushing || slow)
        mapper->hold_ms = 0;
    if (!slow)
        speed *= acceleration(mapper);
    speed *= mapper->pointer_speed;
    mapper->x = clampf(mapper->x + ax * speed * dt, PAD_POINTER_MARGIN, 1.0f - PAD_POINTER_MARGIN);
    mapper->y = clampf(mapper->y + ay * speed * dt, PAD_POINTER_MARGIN, 1.0f - PAD_POINTER_MARGIN);
    if (pushing && !slow)
        mapper->hold_ms += (uint64_t)(dt * 1000.0f + 0.5f);
}

static void move_camera(struct pad_mapper *mapper, const struct input_frame *frame, float dt)
{
    float rx = pad_normalize_axis(frame->right_stick.x, mapper->deadzone);
    float ry = pad_normalize_axis(-frame->right_stick.y, mapper->deadzone);
    uint32_t held = frame->button_mask;
    bool tilt = (held & INPUT_BUTTON_STICK_RIGHT) != 0;
    float turn = (((held & INPUT_BUTTON_R) != 0) - ((held & INPUT_BUTTON_L) != 0)) * PAD_CAMERA_TURN_RATE * dt;
    float zoom = (((held & INPUT_BUTTON_ZR) != 0) - ((held & INPUT_BUTTON_ZL) != 0)) * PAD_CAMERA_ZOOM_RATE * dt;
    if (rx == 0 && ry == 0 && turn == 0 && zoom == 0)
        return;
    emit(mapper, (struct pad_event){.kind = PAD_EVENT_CAMERA, .dx = tilt ? 0 : -rx * PAD_CAMERA_ORBIT_RATE * dt,
        .dy = tilt ? 0 : -ry * PAD_CAMERA_ORBIT_RATE * dt, .radians = turn, .zoom = zoom,
        .pitch = tilt ? ry * dt : 0});
}

static bool anything_moving(const struct input_frame *frame, float ax, float ay)
{
    uint32_t held = frame->button_mask;
    uint32_t moving_buttons = INPUT_BUTTON_L | INPUT_BUTTON_R | INPUT_BUTTON_ZL | INPUT_BUTTON_ZR;
    return ax != 0 || ay != 0 || frame->right_stick.x != 0 || frame->right_stick.y != 0
        || (held & moving_buttons) != 0;
}

static float frame_seconds(struct pad_mapper *mapper, uint64_t now_ms)
{
    float dt = 0.0f;
    if (mapper->started && now_ms > mapper->last_ms)
        dt = fminf(PAD_TICK_MAX_SECONDS, (float)(now_ms - mapper->last_ms) / 1000.0f);
    mapper->started = true;
    if (now_ms > mapper->last_ms)
        mapper->last_ms = now_ms;
    return dt;
}

enum input_frame_status pad_mapper_update(struct pad_mapper *mapper, const struct input_frame *frame)
{
    enum input_frame_status status = input_frame_validate(frame);
    bool docked = frame->mode == INPUT_MODE_DOCKED;
    uint64_t now_ms;
    float dt, ax, ay;
    if (status != INPUT_FRAME_OK)
        return status;
    if (frame->mode != mapper->mode)
        mapper->hold_ms = 0;
    mapper->mode = frame->mode;
    dt = frame_seconds(mapper, frame->timestamp_ms);
    now_ms = mapper->last_ms;
    handle_pressed(mapper, frame->button_mask & ~mapper->previous_buttons, now_ms);
    mapper->previous_buttons = frame->button_mask;
    ax = pad_normalize_axis(frame->left_stick.x, mapper->deadzone);
    ay = pad_normalize_axis(-frame->left_stick.y, mapper->deadzone);
    if (docked)
        move_pointer(mapper, ax, ay, (frame->button_mask & INPUT_BUTTON_STICK_LEFT) != 0, dt);
    move_camera(mapper, frame, dt);
    if (docked && anything_moving(frame, ax, ay))
        emit(mapper, (struct pad_event){.kind = PAD_EVENT_POINTER_WARP, .x = mapper->x, .y = mapper->y});
    return INPUT_FRAME_OK;
}
