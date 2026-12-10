/* pad_mapper: pure C port of android/app/src/org/sims2/port/GamepadLayer.java for Switch.
 *
 * Purpose: turn input_frame buttons and sticks into game actions through an injected sink.
 * Handheld and Docked alike (Joy-Con or Pro Controller): the left stick drives a software pointer
 * (speed 0.55 screen/s at full deflection, with the squared response of the Java, plus hold-time
 * acceleration), L3 slows it, A/X click at the pointer, B back.
 * Camera (owner decision 2026-12-09, a deliberate deviation from GamepadLayer.java, whose right stick
 * pans): the right stick orbits (X yaw, Y tilt), ZL/ZR zoom, and the held D-pad pans the
 * camera (PAD_EVENT_DPAD_PAN, speed ramping like the pointer); a D-pad press still sends one scroll
 * notch, and the recogniser drops the pan over a list, where the D-pad keeps scrolling. R3 centres the camera on the
 * active Sim (PAD_EVENT_CENTER, one per press; owner decision 2026-12-10).
 * Buttons (owner decisions 2026-12-09 and 2026-12-10, a deliberate deviation from GamepadLayer.java, where Y paused,
 * Start opened the settings, Select showed help and L1/R1 turned the camera): Plus opens (and closes) the game's Options
 * (PAD_EVENT_OPTIONS), Minus pauses (the key P), L/R change the floor (PAD_EVENT_FLOOR, one per press), Y cycles the game
 * speed (PAD_EVENT_SPEED, one per press; the recogniser keeps the count and sends the keys 1, 2, 3).
 * Specs: docs/superpowers/specs/2026-12-09-switch-controller-camera-design.md,
 * docs/superpowers/specs/2026-12-09-switch-controller-buttons-design.md and
 * docs/superpowers/specs/2026-12-10-switch-controller-speed-center-design.md. In Handheld the touch screen is a
 * second pointer, as on Android where the gamepad pointer and touch coexist (owner 2026-12-06: the
 * earlier Handheld deviation, no stick pointer and no A/X click, is removed because the controller
 * must work in Handheld too).
 * No gyro. Sticks arrive +y up (input_frame.h); the Java formulas expect +y down, so the mapper
 * flips y once at the boundary and then follows the Java arithmetic exactly.
 * Time: dt comes from input_frame.timestamp_ms, clamped to 50 ms like the Java tick. No clock,
 * no globals, no libnx. Host-tested only.
 */
#ifndef SWITCH_APP_PAD_MAPPER_H
#define SWITCH_APP_PAD_MAPPER_H

#include <stdbool.h>
#include <stdint.h>

#include "input_frame.h"

/* Values from GamepadLayer.java unless marked. */
#define PAD_STICK_DEADZONE_MIN 0.16f     /* normalize(): flat clamped to [0.16, 0.95] */
#define PAD_STICK_DEADZONE_MAX 0.95f
#define PAD_STICK_DEADZONE 0.16f         /* Switch default flat; INFERRED (libnx gives no flat) */
#define PAD_POINTER_SPEED 0.55f          /* screen fractions per second at full deflection */
#define PAD_POINTER_SLOW_SPEED 0.12f     /* while L3 is held */
#define PAD_POINTER_MARGIN 0.002f        /* the pointer stays inside [0.002, 0.998] */
#define PAD_TICK_MAX_SECONDS 0.05f
#define PAD_CAMERA_TURN_RATE 0.9f        /* rad/s: the right stick X at full deflection */
#define PAD_CAMERA_TILT_RATE 1.0f        /* rad/s: right stick Y at full deflection (the old R3 chord rate) */
#define PAD_CAMERA_ZOOM_RATE 1.2f
#define PAD_DPAD_PAN_RATE 0.25f          /* camera units/s while the D-pad is held, before the ramp; INFERRED */
#define PAD_DPAD_REPEAT_MS 150u
#define PAD_VK_PAUSE_KEY 0x50            /* Minus sends 'P' */
/* Owner-mandated acceleration (no Java equivalent; constants are the builder's, tuned in M5). */
#define PAD_ACCEL_MAX_MULTIPLIER 2.0f
#define PAD_ACCEL_RAMP_MS 500u

enum pad_event_kind {
    PAD_EVENT_POINTER_WARP,       /* x, y: pointer position, normalised */
    PAD_EVENT_CLICK,              /* x, y, right */
    PAD_EVENT_BACK,
    PAD_EVENT_KEY,                /* vk (tap: down then up 90 ms later, done by the receiver) */
    PAD_EVENT_SCROLL,             /* x, y, amount (+1 up/left, -1 down/right) */
    PAD_EVENT_OPTIONS,            /* Plus: open the game's Options, or close them when open */
    PAD_EVENT_FLOOR,              /* L/R: amount -1 = one floor down (L), +1 = one floor up (R) */
    PAD_EVENT_SPEED,              /* Y: the next game speed (Normal, Fast, Ultra, Normal...); the receiver keeps the count */
    PAD_EVENT_CENTER,             /* R3: centre the camera on the active Sim */
    PAD_EVENT_CAMERA,             /* dx, dy, radians, zoom, pitch */
    PAD_EVENT_DPAD_PAN            /* x, y: pointer position (what is under it decides), dx, dy: camera pan */
};

struct pad_event {
    enum pad_event_kind kind;
    float x, y;
    float dx, dy, radians, zoom, pitch;
    int32_t amount;
    uint32_t vk;
    bool right;
};

struct pad_sink {
    void *user;
    void (*emit)(void *user, const struct pad_event *event);
};

struct pad_mapper {
    struct pad_sink sink;
    float x, y;
    float pointer_speed, acceleration_scale, deadzone;
    uint64_t last_ms, last_scroll_ms, hold_ms, pan_hold_ms;
    uint32_t previous_buttons;
    enum input_mode mode;
    bool started, scrolled;
};

/* Normalise one axis: dead zone `flat` (clamped), then the squared response of GamepadLayer.
 * Non-finite input gives 0. Result in [-1, 1]. */
float pad_normalize_axis(float value, float flat);

/* Reset to a centred pointer; `sink.emit` must be non-NULL. */
void pad_mapper_init(struct pad_mapper *mapper, struct pad_sink sink);

/* Apply validated preference multipliers and normalized deadzone. */
void pad_mapper_profile(struct pad_mapper *mapper, float speed, float acceleration, float deadzone);

/* Process one frame. A frame that fails input_frame_validate is ignored (status returned). */
enum input_frame_status pad_mapper_update(struct pad_mapper *mapper, const struct input_frame *frame);

/* The controller went away (or the game lost input): forget held buttons and acceleration. */
void pad_mapper_release(struct pad_mapper *mapper);

#endif
