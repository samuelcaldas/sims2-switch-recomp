/* State of touch_recognizer. Public only so callers can allocate it on the stack; treat every
 * field as private. Names follow the Java fields of TouchLayer.java. */
#ifndef SWITCH_APP_TOUCH_STATE_H
#define SWITCH_APP_TOUCH_STATE_H

#include <stdbool.h>
#include <stdint.h>

#include "input_frame.h"
#include "touch_constants.h"
#include "touch_events.h"
#include "touch_world.h"

struct touch_config {
    uint32_t width;  /* view size in pixels */
    uint32_t height;
    float density;   /* Android display density (dp to px) */
    bool ui_swipe_controls; /* GamePreferences.uiSwipeControls, default true */
    int target_radius;      /* GamePreferences.targetRadius, 4..48 */
};

struct touch_timer {
    bool armed;
    uint64_t due_ms;
};

struct touch_contact {
    bool used;
    uint32_t id;
    float x;
    float y;
};

struct touch_key_hold {
    uint32_t vk;
    int count;
};

struct touch_key_release {
    bool armed;
    uint32_t vk;
    uint64_t due_ms;
};

struct touch_velocity_sample {
    uint64_t time_ms;
    float x;
    float y;
};

/* TouchLayer.Click, minus the testing-cheat shift and the object placement preview. */
struct touch_click {
    bool active;
    bool down;
    uint32_t button;
    float x;
    float y;
    uint32_t kind;
    uint32_t mode;
    uint64_t expected;
    uint64_t size;
    uint64_t epoch;
    uint32_t width;
    uint32_t height;
};

/* Controller camera pan: the last answer to "is the pointer over a list?", where and when it was asked. */
struct touch_pan_gate {
    bool valid;
    bool over_list;
    float x;
    float y;
    uint64_t last_ms;
};

struct touch_flags {
    bool blocked, held, held_world, dragging, consumed, long_pressed, multi;
    bool camera, ui_pan, chord_possible, stream, camera_contact, cancel_tap;
    bool single_camera, tap_moved, floor_swipe, floor_done, held_button;
    bool scroll_horizontal, widget_swipe, chooser_paged, flinging, catalog_drag;
};

struct touch_recognizer {
    struct touch_config config;
    struct touch_world world;
    struct touch_event_sink sink;
    uint64_t now_ms;
    struct touch_flags flag;
    struct touch_contact contacts[INPUT_FRAME_MAX_TOUCH_POINTS];
    uint32_t contact_count;
    struct touch_contact chord_points[INPUT_FRAME_MAX_TOUCH_POINTS];
    struct touch_key_hold keys[TOUCH_MAX_KEYS];
    struct touch_key_release key_releases[TOUCH_MAX_KEYS];
    struct touch_timer long_press_timer, press_timer, release_timer, fling_timer;
    struct touch_click pending;
    struct touch_click chooser;
    struct touch_pan_gate pan_gate;
    struct touch_world_target targets[TOUCH_MAX_TARGETS];
    struct touch_velocity_sample velocity[TOUCH_VELOCITY_SAMPLES];
    uint32_t velocity_count;
    int64_t pointer, second;
    uint32_t origin_kind, context, origin_context, option_return_context;
    int controller_speed; /* 0 Normal, 1 Fast, 2 Ultra: the speed Y set last (the game cannot be asked); touch_controller.c */
    int tool;
    uint64_t token, origin_token, chord_time, origin_size, origin_epoch, scroll_owner;
    uint32_t origin_width, origin_height;
    float down_x, down_y, last_x, last_y, gesture_x, gesture_y;
    float cam_x, cam_y, cam_distance, cam_angle, zoom_rest, scroll_rest;
    float fling_velocity, fling_travelled;
};

#endif
