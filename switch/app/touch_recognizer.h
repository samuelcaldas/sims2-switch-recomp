/* touch_recognizer: pure C port of android/app/src/org/sims2/port/TouchLayer.java.
 *
 * Purpose: turn input_frame touch points into the same logical events the Java layer sent over
 * JNI (touch_events.h): taps and long presses become mouse clicks, one finger drags the camera,
 * lists scroll and fling, two fingers pinch/twist/tilt, a three finger vertical swipe changes the
 * floor. Game state is read through the injected touch_world; time comes only from
 * input_frame.timestamp_ms or touch_recognizer_tick (no clock, no globals, no libnx).
 *
 * Usage: init once, then call touch_recognizer_update for every frame in handheld mode. Frames
 * must carry non-decreasing timestamps; a timestamp that goes backwards is treated as equal to the
 * previous one. A frame that fails input_frame_validate is ignored and reported (return value).
 * Coverage and deviations (object preview/placement, fill room, castaway, stylus, swipe notices,
 * OverScroller physics): docs/sot/switch-java-port-map.md. Behaviour is host-tested only.
 */
#ifndef SWITCH_APP_TOUCH_RECOGNIZER_H
#define SWITCH_APP_TOUCH_RECOGNIZER_H

#include "input_frame.h"
#include "touch_constants.h"
#include "touch_events.h"
#include "touch_state.h"
#include "touch_world.h"

/* Fill `config` with the Switch defaults for a view of width x height pixels. */
void touch_config_default(struct touch_config *config, uint32_t width, uint32_t height);

/* Reset `recognizer` to idle. All pointers must be non-NULL; the world and sink are copied. */
void touch_recognizer_init(struct touch_recognizer *recognizer, const struct touch_config *config,
                           const struct touch_world *world, struct touch_event_sink sink);

/* Advance the clock to `now_ms`, firing every due timer in due order. */
void touch_recognizer_tick(struct touch_recognizer *recognizer, uint64_t now_ms);

/* Fire due timers up to the frame time, then apply the frame's touches. Returns the validation
 * status; anything other than INPUT_FRAME_OK means the frame was ignored. */
enum input_frame_status touch_recognizer_update(struct touch_recognizer *recognizer,
                                                const struct input_frame *frame);

/* While blocked (a modal overlay owns input) all touches are dropped; blocking releases state. */
void touch_recognizer_set_blocked(struct touch_recognizer *recognizer, bool blocked);

/* Abort the current gesture, releasing any held mouse button or key (TouchLayer.releaseAll). */
void touch_recognizer_release(struct touch_recognizer *recognizer);

/* Controller or Back button: send the key that leaves the current mode (TouchLayer.back). */
void touch_recognizer_back(struct touch_recognizer *recognizer);

/* Controller helpers used by pad_mapper (TouchLayer.controllerClick/Key/Scroll, and the D-pad camera pan). */
void touch_recognizer_controller_click(struct touch_recognizer *recognizer, float x, float y,
                                       bool right);
void touch_recognizer_controller_key(struct touch_recognizer *recognizer, uint32_t vk); /* not while blocked or typing */
void touch_recognizer_controller_scroll(struct touch_recognizer *recognizer, float x, float y,
                                        int amount);

/* Plus: from a plain world mode (Town, Live, Buy or Build and nothing else) tap F5, which opens the game's Options; with
 * Options open (no dialog or text field over it) close them like Back. Does nothing while blocked, while a finger is down, or
 * in any other context (dialog, text field, Create-a-Sim, chooser, loading, lot info). touch_controller.c. */
void touch_recognizer_controller_options(struct touch_recognizer *recognizer);

/* L/R: tap PageDown (direction < 0) or PageUp (direction > 0), the keys of the three-finger floor swipe, to change the viewed
 * floor. Only when the context is exactly Live, Buy or Build; nothing in Town or anywhere else, while blocked, or with a
 * finger down. touch_controller.c. */
void touch_recognizer_controller_floor(struct touch_recognizer *recognizer, int direction);

/* Y: cycle the game speed Normal, Fast, Ultra, Normal... by tapping the key of the next speed (1, 2 or 3). The recogniser keeps
 * the count of the speed it set last (the game cannot be asked), starting at Normal; the count advances only when a key is sent
 * and goes back to Normal when the tick sees Town or Create-a-Sim. Only when the context is exactly Live; nothing anywhere
 * else, while blocked or with a finger down. touch_controller.c. */
void touch_recognizer_controller_speed(struct touch_recognizer *recognizer);

/* R3: tap Enter, which centres the camera on the active Sim. Only when the context is exactly Live (Enter confirms a dialog
 * and is typed into a text field, so nothing anywhere else), and not while blocked or with a finger down. touch_controller.c. */
void touch_recognizer_controller_center(struct touch_recognizer *recognizer);

/* Held D-pad: pan the camera by (dx, dy) as one TOUCH_EVENT_CAMERA. (x, y) is the pointer, normalised: over a list (finger drag
 * scrolls it, or the catalog) the pan is dropped, because there the D-pad scrolls. Ignored while blocked or a finger is down.
 * Asks the world what is under the pointer only when the answer is stale (TOUCH_PAN_GATE_*). */
void touch_recognizer_controller_pan(struct touch_recognizer *recognizer, float x, float y, float dx, float dy);

/* The player picked one target of a TOUCH_EVENT_TARGET_CHOOSER. Returns false (and emits
 * TOUCH_NOTICE_TARGET_CHANGED) if the world changed meanwhile. */
bool touch_recognizer_choose_target(struct touch_recognizer *recognizer,
                                    const struct touch_world_target *target);

#endif
