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
    mapper->pan_hold_ms = 0;
}

void pad_mapper_release(struct pad_mapper *mapper)
{
    mapper->previous_buttons = 0;
    mapper->hold_ms = 0;
    mapper->pan_hold_ms = 0;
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

/* One event for every press (rising edge) of `button`, none while it is held. */
static void on_press(struct pad_mapper *mapper, uint32_t pressed, uint32_t button, struct pad_event event)
{
    if ((pressed & button) != 0)
        emit(mapper, event);
}

/* A and X click at the pointer, B goes back. Owner decisions 2026-12-09 and 2026-12-10 for the rest: Minus pauses, Y asks for the
 * next game speed, Plus opens the game's Options, L/R change the floor, R3 centres the camera on the active Sim. */
static void handle_buttons(struct pad_mapper *mapper, uint32_t pressed)
{
    struct pad_event click = {.kind = PAD_EVENT_CLICK, .x = mapper->x, .y = mapper->y};
    on_press(mapper, pressed, INPUT_BUTTON_A, click);
    click.right = true;
    on_press(mapper, pressed, INPUT_BUTTON_X, click);
    on_press(mapper, pressed, INPUT_BUTTON_B, (struct pad_event){.kind = PAD_EVENT_BACK});
    on_press(mapper, pressed, INPUT_BUTTON_MINUS, (struct pad_event){.kind = PAD_EVENT_KEY, .vk = PAD_VK_PAUSE_KEY});
    on_press(mapper, pressed, INPUT_BUTTON_Y, (struct pad_event){.kind = PAD_EVENT_SPEED});
    on_press(mapper, pressed, INPUT_BUTTON_PLUS, (struct pad_event){.kind = PAD_EVENT_OPTIONS});
    on_press(mapper, pressed, INPUT_BUTTON_L, (struct pad_event){.kind = PAD_EVENT_FLOOR, .amount = -1});
    on_press(mapper, pressed, INPUT_BUTTON_R, (struct pad_event){.kind = PAD_EVENT_FLOOR, .amount = 1});
    on_press(mapper, pressed, INPUT_BUTTON_STICK_RIGHT, (struct pad_event){.kind = PAD_EVENT_CENTER});
}

static void handle_pressed(struct pad_mapper *mapper, uint32_t pressed, uint64_t now_ms)
{
    handle_buttons(mapper, pressed);
    handle_dpad(mapper, pressed, now_ms);
}

/* Speed multiplier after `hold_ms` of a push: 1 at the start, ramping linearly to the cap. */
static float ramp(const struct pad_mapper *mapper, uint64_t hold_ms)
{
    float progress = fminf(1.0f, (float)hold_ms / (float)PAD_ACCEL_RAMP_MS);
    return 1.0f + (PAD_ACCEL_MAX_MULTIPLIER - 1.0f) * progress * mapper->acceleration_scale;
}

static void move_pointer(struct pad_mapper *mapper, float ax, float ay, bool slow, float dt)
{
    float speed = slow ? PAD_POINTER_SLOW_SPEED : PAD_POINTER_SPEED;
    bool pushing = ax != 0.0f || ay != 0.0f;
    if (!pushing || slow)
        mapper->hold_ms = 0;
    if (!slow)
        speed *= ramp(mapper, mapper->hold_ms);
    speed *= mapper->pointer_speed;
    mapper->x = clampf(mapper->x + ax * speed * dt, PAD_POINTER_MARGIN, 1.0f - PAD_POINTER_MARGIN);
    mapper->y = clampf(mapper->y + ay * speed * dt, PAD_POINTER_MARGIN, 1.0f - PAD_POINTER_MARGIN);
    if (pushing && !slow)
        mapper->hold_ms += (uint64_t)(dt * 1000.0f + 0.5f);
}

/* Right stick: X yaws, Y tilts (up is negative, as the old R3 chord was). ZL/ZR zoom. L/R no longer turn (floors). */
static void move_camera(struct pad_mapper *mapper, const struct input_frame *frame, float dt)
{
    float rx = pad_normalize_axis(frame->right_stick.x, mapper->deadzone);
    float ry = pad_normalize_axis(-frame->right_stick.y, mapper->deadzone);
    uint32_t held = frame->button_mask;
    float turn = rx * PAD_CAMERA_TURN_RATE * dt;
    float zoom = (((held & INPUT_BUTTON_ZR) != 0) - ((held & INPUT_BUTTON_ZL) != 0)) * PAD_CAMERA_ZOOM_RATE * dt;
    float pitch = ry * PAD_CAMERA_TILT_RATE * dt;
    if (turn == 0 && zoom == 0 && pitch == 0)
        return;
    emit(mapper, (struct pad_event){.kind = PAD_EVENT_CAMERA, .radians = turn, .zoom = zoom, .pitch = pitch});
}

static int direction(uint32_t held, uint32_t positive, uint32_t negative)
{
    return ((held & positive) != 0) - ((held & negative) != 0);
}

/* Held D-pad: pan the camera, Up and Right as stick up and right did (dy positive, dx negative). */
static void pan_with_dpad(struct pad_mapper *mapper, uint32_t held, float dt)
{
    int right = direction(held, INPUT_BUTTON_DPAD_RIGHT, INPUT_BUTTON_DPAD_LEFT);
    int up = direction(held, INPUT_BUTTON_DPAD_UP, INPUT_BUTTON_DPAD_DOWN);
    float step;
    if (right == 0 && up == 0) {
        mapper->pan_hold_ms = 0;
        return;
    }
    if (dt <= 0.0f)
        return;
    step = PAD_DPAD_PAN_RATE * ramp(mapper, mapper->pan_hold_ms) * dt * (right && up ? 0.70710678f : 1.0f);
    mapper->pan_hold_ms += (uint64_t)(dt * 1000.0f + 0.5f);
    emit(mapper, (struct pad_event){.kind = PAD_EVENT_DPAD_PAN, .x = mapper->x, .y = mapper->y,
        .dx = -(float)right * step, .dy = (float)up * step});
}

static bool anything_moving(const struct input_frame *frame, float ax, float ay)
{
    uint32_t held = frame->button_mask;
    uint32_t moving_buttons = INPUT_BUTTON_ZL | INPUT_BUTTON_ZR;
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
    uint64_t now_ms;
    float dt, ax, ay;
    if (status != INPUT_FRAME_OK)
        return status;
    if (frame->mode != mapper->mode)
        mapper->hold_ms = mapper->pan_hold_ms = 0;
    mapper->mode = frame->mode;
    dt = frame_seconds(mapper, frame->timestamp_ms);
    now_ms = mapper->last_ms;
    handle_pressed(mapper, frame->button_mask & ~mapper->previous_buttons, now_ms);
    mapper->previous_buttons = frame->button_mask;
    ax = pad_normalize_axis(frame->left_stick.x, mapper->deadzone);
    ay = pad_normalize_axis(-frame->left_stick.y, mapper->deadzone);
    move_pointer(mapper, ax, ay, (frame->button_mask & INPUT_BUTTON_STICK_LEFT) != 0, dt);
    move_camera(mapper, frame, dt);
    pan_with_dpad(mapper, frame->button_mask, dt);
    if (anything_moving(frame, ax, ay))
        emit(mapper, (struct pad_event){.kind = PAD_EVENT_POINTER_WARP, .x = mapper->x, .y = mapper->y});
    return INPUT_FRAME_OK;
}
