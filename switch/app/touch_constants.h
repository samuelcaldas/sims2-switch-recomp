/* Named constants of the touch recogniser. Each value is extracted from
 * android/app/src/org/sims2/port/TouchLayer.java; the characterization table in
 * docs/sot/switch-java-port-map.md lists the Java line for every one of them.
 * dp values are scaled by touch_config.density at run time (Android: display density). */
#ifndef SWITCH_APP_TOUCH_CONSTANTS_H
#define SWITCH_APP_TOUCH_CONSTANTS_H

/* Game context bits (TouchLayer.java:19-20). */
#define TOUCH_CONTEXT_MODAL 1u
#define TOUCH_CONTEXT_OPTIONS 2u
#define TOUCH_CONTEXT_CAS 4u
#define TOUCH_CONTEXT_CHOOSER 8u
#define TOUCH_CONTEXT_LOADING 16u
#define TOUCH_CONTEXT_LOT_INFO 32u
#define TOUCH_CONTEXT_TOWN 64u
#define TOUCH_CONTEXT_LIVE 128u
#define TOUCH_CONTEXT_BUY 256u
#define TOUCH_CONTEXT_BUILD 512u
#define TOUCH_CONTEXT_TEXT_FOCUS 1024u
#define TOUCH_CONTEXT_BLOCKERS (TOUCH_CONTEXT_MODAL | TOUCH_CONTEXT_OPTIONS | TOUCH_CONTEXT_CHOOSER | \
                                TOUCH_CONTEXT_LOADING | TOUCH_CONTEXT_LOT_INFO)
#define TOUCH_CONTEXT_WORLD_MODES (TOUCH_CONTEXT_TOWN | TOUCH_CONTEXT_LIVE | TOUCH_CONTEXT_BUY | \
                                   TOUCH_CONTEXT_BUILD)

/* Hit kind bits returned by touch_world.ui_pick / hit_kind (TouchLayer.java:56-65, 84-99). */
#define TOUCH_KIND_CLASS_MASK 3u /* 0 none, 1 original UI, 2 world */
#define TOUCH_KIND_UI 1u
#define TOUCH_KIND_WORLD 2u
#define TOUCH_KIND_DRAGGABLE 4u
#define TOUCH_KIND_SCROLL_LIST 8u
#define TOUCH_KIND_TEXT_FIELD 16u
#define TOUCH_KIND_NATIVE_SCROLL 32u
#define TOUCH_KIND_CATALOG_BIT 64u
#define TOUCH_KIND_MORE_BUTTON 128u
#define TOUCH_KIND_SWIPE_HORIZONTAL 256u
#define TOUCH_KIND_SWIPE_VERTICAL 512u
#define TOUCH_KIND_PAN_BACKGROUND 8192u
#define TOUCH_KIND_PIE_DISMISS 16384u
#define TOUCH_KIND_PIE_ITEM 32768u
#define TOUCH_KIND_HOLD_BUTTON 65536u
#define TOUCH_KIND_DRAG_STEP_SHIFT 18u

/* Tool tokens (TouchLayer.java:23-24, 303). */
#define TOUCH_TOOL_HAND 1
#define TOUCH_TOOL_OBJECT 2
#define TOUCH_TOOL_TOWN_LOT 7
#define TOUCH_TOOL_NO_DRAG 6
#define TOUCH_TOOL_FIRST_CAPTURE 3

/* Virtual keys sent to the game (TouchLayer.java:22, 269, 273, 768). */
#define TOUCH_VK_ESCAPE 0x1B
#define TOUCH_VK_PAGE_UP 0x21
#define TOUCH_VK_PAGE_DOWN 0x22
#define TOUCH_VK_F1 0x70
#define TOUCH_VK_F2_BUY 0x71
#define TOUCH_VK_F3_BUILD 0x72
#define TOUCH_VK_F5_OPTIONS 0x74         /* opens the game's Options (TouchLayer.java:266); Plus on the controller */
#define TOUCH_VK_H_HAND 0x48
/* Y and R3 on the controller (owner decision 2026-12-10, spec 2026-12-10-switch-controller-speed-center-design.md). The keys are
 * from EA's Legacy Collection control guide as a web-search summary reports it: INFERRED, never pressed on a device. */
#define TOUCH_VK_SPEED_NORMAL 0x31       /* the key 1 is Normal; 2 is Fast and 3 is Ultra, one past it each */
#define TOUCH_SPEED_COUNT 3
#define TOUCH_VK_ENTER_CENTER 0x0D       /* Enter centres the camera on the active Sim */

/* Timings in milliseconds. */
#define TOUCH_LONG_PRESS_MS 450u         /* TouchLayer.java:694 */
#define TOUCH_CLICK_PRESS_DELAY_MS 50u   /* :453 */
#define TOUCH_CLICK_RELEASE_DELAY_MS 90u /* :397 */
#define TOUCH_KEY_RELEASE_MS 90u         /* :283, 454 */
#define TOUCH_TAP_LIMIT_MS 450u          /* :872, tap needs strictly less */
#define TOUCH_CHORD_LIFETIME_MS 750u     /* :576, chord dies when strictly greater */
#define TOUCH_CHORD_THREE_FINGER_MS 250u /* :705, allowed when <= */
#define TOUCH_CHORD_TWO_FINGER_MS 220u   /* :731, allowed when <= */
#define TOUCH_CHORD_CANCEL_MS 450u       /* :516, :835, expired when strictly greater */
#define TOUCH_FLING_TICK_MS 32u          /* :46 */

/* Distances (dp unless noted). */
#define TOUCH_SLOP_DP 8.0f               /* :107 threshold = 8 * density */
#define TOUCH_CHORD_SLOP_FACTOR 2.0f     /* :580 threshold * 2 */
#define TOUCH_PAIR_MIN_SPAN_FACTOR 2.0f  /* :536 threshold * 2 */
#define TOUCH_UI_PICK_DP 48.0f           /* :666 */
#define TOUCH_FLOOR_SWIPE_DP 48.0f       /* :765 */
#define TOUCH_FLOOR_SWIPE_RATIO 0.5f     /* :765 |dx| must not exceed |dy| * 0.5 */
#define TOUCH_FLING_MAX_DP_PER_S 4000.0f /* :109 */
#define TOUCH_FLING_MIN_DP_PER_S 50.0f   /* Android ViewConfiguration default, INFERRED */
#define TOUCH_FLING_BOUND_SCREENS 2.0f   /* :619 */
#define TOUCH_TARGET_PICK_RADIUS_PX 1.5f /* :254 one-pixel pie probe tolerance */

/* Scrolling and widget swipes (TouchLayer.java:624-639, 798-804). */
#define TOUCH_SCROLL_DP_SCALE 4.0f
#define TOUCH_SCROLL_STEP_NATIVE 256.0f
#define TOUCH_SCROLL_STEP_WHEEL 120.0f
#define TOUCH_SCROLL_CLAMP_STEPS 8.0f
#define TOUCH_SCROLL_LINES_DRAG 8
#define TOUCH_SCROLL_LINES_INERTIA 2
#define TOUCH_WIDGET_STEP_HORIZONTAL_DP 64.0f
#define TOUCH_WIDGET_STEP_VERTICAL_DP 40.0f
#define TOUCH_WIDGET_MAX_STEPS 8
#define TOUCH_WHEEL_DETENT 120

/* Camera (TouchLayer.java:532, 564). */
#define TOUCH_CAS_ZOOM_GAIN 3.0f
#define TOUCH_CAS_ZOOM_DETENT_RATIO 1.15f

/* Controller camera pan (docs/superpowers/specs/2026-12-09-switch-controller-camera-design.md; no Java counterpart, the
 * Java pad had no D-pad pan). The D-pad scrolls lists, so the pan asks what is under the pointer, a round trip to the game
 * thread. The answer is kept while the pointer moves less than TOUCH_PAN_GATE_MOVE (fraction of the view) and the pan
 * events come less than TOUCH_PAN_GATE_GAP_MS apart. A list is anything a finger drag scrolls or the D-pad scrolls. */
#define TOUCH_PAN_GATE_MOVE 0.02f
#define TOUCH_PAN_GATE_GAP_MS 100
#define TOUCH_KIND_LIST_MASK (TOUCH_KIND_SCROLL_LIST | TOUCH_KIND_NATIVE_SCROLL | TOUCH_KIND_CATALOG_BIT)

/* Simplified fling model (DEVIATION from OverScroller, see the map). */
#define TOUCH_FLING_DECAY_PER_S 3.0f

/* Switch handheld density: 6.2 in 1280x720 panel is about 236 dpi, 236 / 160 = 1.475; INFERRED. */
#define TOUCH_DENSITY_HANDHELD 1.5f
#define TOUCH_DEFAULT_TARGET_RADIUS 16 /* GamePreferences.java DEFAULT_TARGET_RADIUS */

#define TOUCH_MAX_KEYS 8
#define TOUCH_MAX_TARGETS 16
#define TOUCH_VELOCITY_SAMPLES 8
#define TOUCH_VELOCITY_WINDOW_MS 100u

#endif
