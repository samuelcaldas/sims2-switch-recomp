/* Internal contract between the touch_recognizer modules. Not for callers outside switch/app.
 * Modules: touch_back.c (back, controller helpers), touch_controller.c (controller buttons by context: Options, floors, speed,
 * centre), touch_clear.c (clear, release), touch_recognizer.c (public API, frame ingestion, sync, back), touch_timers.c (emit
 * helpers, keys, timers, clear), touch_click.c (clicks, long press, capture), touch_single.c
 * (primary finger), touch_chord.c (chord, tap, floor swipe), touch_pair.c (second finger, pinch), touch_scroll.c (scroll,
 * widget swipe, velocity, fling). */
#ifndef SWITCH_APP_TOUCH_INTERNAL_H
#define SWITCH_APP_TOUCH_INTERNAL_H

#include <math.h>
#include <stddef.h>

#include "touch_recognizer.h"

#define TOUCH_NO_POINTER (-1)

/* touch_timers.c */
bool touch_emit(struct touch_recognizer *recognizer, const struct touch_event *event);
void touch_emit_simple(struct touch_recognizer *recognizer, enum touch_event_kind kind);
void touch_emit_notice(struct touch_recognizer *recognizer, enum touch_notice notice);
void touch_emit_mouse_move(struct touch_recognizer *recognizer, float x, float y, bool warp);
void touch_emit_button(struct touch_recognizer *recognizer, uint32_t button, bool down);
void touch_emit_wheel(struct touch_recognizer *recognizer, int amount);
void touch_emit_key(struct touch_recognizer *recognizer, uint32_t vk, bool down);
void touch_camera_contact(struct touch_recognizer *recognizer, bool active);
void touch_key(struct touch_recognizer *recognizer, uint32_t vk, bool down);
void touch_key_tap(struct touch_recognizer *recognizer, uint32_t vk);
void touch_key_release_later(struct touch_recognizer *recognizer, uint32_t vk);
void touch_key_register(struct touch_recognizer *recognizer, uint32_t vk);
void touch_arm(struct touch_timer *timer, uint64_t due_ms);
void touch_run_timers(struct touch_recognizer *recognizer, uint64_t until_ms);
void touch_clear(struct touch_recognizer *recognizer, bool send, bool escape);
void touch_release_all(struct touch_recognizer *recognizer);
void touch_cancel_all_timers(struct touch_recognizer *recognizer);

/* touch_controller.c */
void touch_controller_sync(struct touch_recognizer *recognizer, uint32_t context);

/* touch_recognizer.c */
float touch_threshold(const struct touch_recognizer *recognizer);
uint32_t touch_hit(struct touch_recognizer *recognizer, float x, float y);
bool touch_stable_origin(struct touch_recognizer *recognizer);
bool touch_navigation(const struct touch_recognizer *recognizer);
bool touch_camera_allowed(const struct touch_recognizer *recognizer);
bool touch_town_lot_gesture(const struct touch_recognizer *recognizer);
bool touch_validate(struct touch_recognizer *recognizer, float x, float y, uint64_t expected,
                    uint32_t mode);
void touch_sync_tool_token(struct touch_recognizer *recognizer, uint64_t value);
struct touch_contact *touch_find_contact(struct touch_recognizer *recognizer, int64_t id);

/* touch_click.c */
bool touch_click_captures_world(const struct touch_click *click);
void touch_click_begin(struct touch_recognizer *recognizer, float x, float y, uint32_t kind,
                       uint32_t mode, uint64_t expected);
void touch_click(struct touch_recognizer *recognizer);
void touch_click_press(struct touch_recognizer *recognizer);
void touch_click_release(struct touch_recognizer *recognizer);
void touch_click_finish_ui(struct touch_recognizer *recognizer);
void touch_long_press(struct touch_recognizer *recognizer);
void touch_start_capture(struct touch_recognizer *recognizer, float x, float y);
void touch_cancel_world_capture(struct touch_recognizer *recognizer);
bool touch_world_matches(struct touch_recognizer *recognizer, const struct touch_click *click);
void touch_point_target(struct touch_recognizer *recognizer, const struct touch_click *click,
                        const struct touch_world_target *target);
void touch_mouse_down(struct touch_recognizer *recognizer);

/* touch_single.c: ACTION_DOWN / MOVE / UP of the primary finger. */
void touch_on_down(struct touch_recognizer *recognizer, uint32_t id);
void touch_on_move(struct touch_recognizer *recognizer);
void touch_on_up(struct touch_recognizer *recognizer, uint32_t id, bool last_finger);
void touch_pan(struct touch_recognizer *recognizer, float dx, float dy);

/* touch_chord.c */
void touch_chord_set(struct touch_recognizer *recognizer, uint32_t id, float x, float y);
void touch_chord_clear(struct touch_recognizer *recognizer);
bool touch_any_key_held(const struct touch_recognizer *recognizer);
void touch_track_chord(struct touch_recognizer *recognizer, bool is_down, uint32_t id);
void touch_track_tap(struct touch_recognizer *recognizer);
bool touch_on_floor_swipe_move(struct touch_recognizer *recognizer);

/* touch_pair.c */
void touch_on_pointer_down(struct touch_recognizer *recognizer, uint32_t id);
bool touch_on_pair_move(struct touch_recognizer *recognizer);
bool touch_on_pointer_up_camera(struct touch_recognizer *recognizer, uint32_t id, uint32_t index);

/* touch_scroll.c */
void touch_scroll_by(struct touch_recognizer *recognizer, float dx, float dy, bool inertia);
void touch_widget_swipe(struct touch_recognizer *recognizer, float x, float y);
void touch_velocity_reset(struct touch_recognizer *recognizer);
void touch_velocity_add(struct touch_recognizer *recognizer, float x, float y);
void touch_start_fling(struct touch_recognizer *recognizer);
void touch_stop_fling(struct touch_recognizer *recognizer);
void touch_fling_tick(struct touch_recognizer *recognizer);

#endif
