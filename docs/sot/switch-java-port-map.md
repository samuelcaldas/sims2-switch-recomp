# Switch port map: Android Java layer to Switch C

Status: **spike, not playable**. Binding rules: [switch-java-port-rules.md](switch-java-port-rules.md).
Everything below is host-tested only. Nothing was run in the emulator or on hardware: those gates are
**NOT RUN**. Evidence marks: VERIFIED (ran it or read the source), INFERRED, UNVERIFIED.

Android is unchanged: no file under `android/` was edited for this work.

## How to read the tables

- **Coverage** column: `TESTED` (a named host test pins the row), `DEVIATION` (Switch behaves
  differently, reason given), `NOT PORTED` (deliberately left out of this pass, reason given; the
  Switch code fails safe, it never guesses).
- Every Java member listed here was read in `android/app/src/org/sims2/port/`. Line numbers refer to
  the Java files at the base commit of this branch.
- Host checks run through `python3 tools/check_switch_all.py` (rows named `check_switch_*.py`).

## Shared model: `switch/app/input_frame.h`

One `input_frame` per rendered frame feeds every input module and every scripted test:
`timestamp_ms`, `mode` (`INPUT_MODE_HANDHELD` or `INPUT_MODE_DOCKED`), `button_mask`, `left_stick`,
`right_stick`, and `touch_count` (0..10) with `touches[]` (`id`, `x`, `y` in panel pixels).

| Property | Value | Evidence |
|---|---|---|
| Touch points | up to 10 (`INPUT_FRAME_MAX_TOUCH_POINTS`); libnx reports up to 16, the adapter must drop extras | VERIFIED (`HidTouchScreenState.touches[16]` in the pinned libnx) |
| Stick range | normalised `[-1, 1]`, `+y` up (libnx axis is `+-0x7FFF`, `JOYSTICK_MAX 0x7FFF`) | range VERIFIED, `+y` up INFERRED |
| Android stick `+y` | down; `pad_mapper` flips | VERIFIED (GamepadLayer adds `p.y` to a screen y) |
| Button bits | libnx `HidNpadButton` positions | A..ZR, Plus, Minus, Up VERIFIED; Left, Right, Down INFERRED |
| Triggers | ZL/ZR are digital buttons on Switch, so the Java analog `lt`/`rt` path reduces to the Java `leftTrigger`/`rightTrigger` booleans | VERIFIED (no analog trigger in `HidNpadButton`) |

## JNI contract to plain C

Rule 2: the JNI entry points in `android/host/android_main.c` (lines 395-933) are the contract, not
code to copy. The Switch recogniser does not call the native layer directly; it emits a
`touch_event` through an injected sink (`switch/app/touch_events.h`) and queries game state through an
injected `touch_world` (`switch/app/touch_world.h`). The Switch host glue later maps each event to the
native function in the third column (the same function the Android JNI shell calls).

| Java call (`GameActivity.native*`) | Switch event or query | Native callee (`android/host/`) |
|---|---|---|
| `nativeMouseMove(x,y,false)` | `TOUCH_EVENT_MOUSE_MOVE` | `void_input_mouse_move` (absolute: delta from `void_input_cursor`), `s2_touch_camera_pointer_intent` |
| `nativeMouseWarp(x,y)` | `TOUCH_EVENT_MOUSE_WARP` | `void_input_mouse_move` after `void_input_cursor` |
| `nativeMouseButton(b,down)` | `TOUCH_EVENT_MOUSE_BUTTON` | `void_input_mouse_button`; `s2_touch_camera_pointer_intent` on down |
| `nativeMouseWheel(delta)` | `TOUCH_EVENT_MOUSE_WHEEL` | `void_input_mouse_wheel` |
| `nativeKey(vk,down)` | `TOUCH_EVENT_KEY` | `void_input_key` (0 < vk < 256) |
| `nativeTouchCameraContact(active)` | `TOUCH_EVENT_CAMERA_CONTACT` | `s2_touch_camera_contact` |
| `nativeTouchCamera(dx,dy,rad,zoom,pitch)` | `TOUCH_EVENT_CAMERA` | `s2_touch_camera` |
| `nativeTouchPan(fx,fy,tx,ty)` | `TOUCH_EVENT_PAN` | `s2_touch_pan` |
| `nativeTouchPanCas(dy)` | `TOUCH_EVENT_PAN_CAS` | `s2_touch_ui_command(S2_UI_CAS_PAN, ...)` |
| `nativeTouchScroll(x,y,n,ctx,size,epoch)` | `TOUCH_EVENT_SCROLL` (returns accepted) | `s2_touch_scroll` |
| `nativeTouchFling(x,y,n,ctx,size,epoch,owner)` | `TOUCH_EVENT_FLING` (returns accepted) | `s2_touch_fling` |
| `nativeTouchStopFling()` | `TOUCH_EVENT_STOP_FLING` | `s2_touch_cancel_fling` |
| `nativeTouchCatalogInfo(...)` | `TOUCH_EVENT_CATALOG_INFO` | `s2_touch_catalog_info` |
| `nativeTouchClearCatalog()` | `TOUCH_EVENT_CLEAR_CATALOG` | `s2_touch_ui_command(S2_UI_CLEAR_CATALOG, 0)` |
| `GameActivity.touchCheatsRequested()` | `TOUCH_EVENT_CHEATS_REQUESTED` | UI action (item 5, `cheat_commands`) |
| `GameActivity.touchCheatMenuHint()` | `TOUCH_EVENT_CHEAT_MENU_HINT` | UI action (hint toast) |
| `GameActivity.touchTextRequested(x,y)` | `TOUCH_EVENT_TEXT_REQUESTED` | UI action (item 5, `text_input`; native reads via `s2_touch_text_read`) |
| `GameActivity.touchNotice(text)` | `TOUCH_EVENT_NOTICE` (`touch_notice` id) | UI action (overlay toast) |
| `GameActivity.chooseWorldTarget(...)` | `TOUCH_EVENT_TARGET_CHOOSER` | UI action (item 4, `target_menu`) |
| `nativeTouchContext()` | `touch_world.context` | `s2_touch_context` |
| `nativeTouchToolToken()` | `touch_world.tool_token` | `s2_touch_tool_token` |
| `nativeTouchGameSize()` | `touch_world.game_size` | `void_input_screen_size` (width low 32 bits, height high) |
| `nativeTouchLayoutEpoch()` | `touch_world.layout_epoch` | `s2_touch_layout_epoch` |
| `nativeTouchHitKind(x,y)` | `touch_world.hit_kind` | `s2_touch_pick` |
| `nativeTouchUiPick(x,y,d)` | `touch_world.ui_pick` | `s2_touch_ui_pick` |
| `nativeTouchScrollOwner()` | `touch_world.scroll_owner` | `s2_touch_scroll_owner` |
| `nativeTouchRewards()` | `touch_world.rewards` | `s2_touch_rewards` |
| `nativeTouchTargets(x,y,r)` | `touch_world.targets` | `s2_touch_world_targets` |
| `nativeTouchConfirmTarget(x,y,key)` | `touch_world.confirm_target` | `s2_touch_world_confirm` |

The remaining `nativeTouch*` entries (object preview/rotate/height, fill room, slider step, swipe
feedback, text replace, tool menu, Castaway `nativeCs*`) belong to rows marked `NOT PORTED` below.

## Components

Sections are added by the commit that ports each component.

### TouchLayer.java -> `switch/app/touch_recognizer.[ch]` (+ `touch_*.c`)

Files: `touch_recognizer.c` (API, frame ingestion), `touch_query.c`, `touch_timers.c`, `touch_clear.c`,
`touch_click.c`, `touch_capture.c`, `touch_down.c`, `touch_single.c`, `touch_up.c`, `touch_chord.c`,
`touch_pair.c`, `touch_pointer.c`, `touch_scroll.c`, `touch_back.c`, `touch_controller.c` (Plus and L/R, rows P42, P43); constants in
`touch_constants.h`.
Checks: `tools/check_switch_touch_recognizer.py` (probes `touch_recognizer_check.c`,
`touch_recognizer_multi_check.c`, fixture `touch_test_rig.h`). Test rows use density 1.0 so dp equal
pixels; one row repeats at 1.5.

How the Java maps over: `onTouchEvent` MotionEvents become `input_frame` diffs (new id = DOWN or
POINTER_DOWN, vanished id = POINTER_UP or UP, moved id = MOVE; a frame is applied as moves, then downs,
then ups). Each `handler.postDelayed` is a due time in the injected clock; timers fire in due order at
the start of `touch_recognizer_update` / `touch_recognizer_tick`, and a chained timer starts from its
parent's due time (deterministic, unlike the Handler). Native queries go through `touch_world`, native
commands through `touch_event` (see the JNI table above).

**Deviations that apply to every row (stated once):**
- `density` is a config value. Android used the display density; Switch handheld defaults to 1.5
  (6.2 in 1280x720 panel, about 236 dpi; INFERRED), constant `TOUCH_DENSITY_HANDHELD`.
- `MotionEvent` history samples do not exist in frames, so `trackTap`/`trackChord` look at the current
  positions only (a finger that left the slop and came back between two frames is not seen).
- Dropped on purpose (owner decision or scope): Castaway branches (`castaway`, `endCsDrag`, `nativeCs*`),
  stylus hooks (`acceptsStylus`, `stylusPans`, `cancelStylus`, `fingerOwnsCursor`), the Android haptic
  feedback, accessibility announcements, the `onDraw` overlay, `setSystemGestureExclusionRects`.
- Never run on a device or in the emulator: NOT RUN. Host tests only.

Characterization table (Java line refs are TouchLayer.java; coverage per the legend above):

| Row | Java behaviour (constant or transition) | C | Coverage |
|---|---|---|---|
| S1 | DOWN on UI: warp cursor to the picked point (`:692`) | `touch_on_down` | TESTED `ui_tap_click_timing` |
| S2 | tap click starts 50 ms after UP (`:453`) | `touch_click`, `TOUCH_CLICK_PRESS_DELAY_MS` | TESTED (1149 none, 1150 down) |
| S3 | click releases 90 ms after press (`:397`) | `touch_mouse_down` | TESTED (1239 none, 1240 up) |
| S4 | tap needs `< 450` ms (`:872`) | `tap_qualifies` | TESTED (449 left click, 450 right click only) |
| S5 | long press fires at 450 ms (`:694`) | `touch_long_press` | TESTED (449 none, 450 fires) |
| S6 | slop `8 dp`, drag only when `>` (`:107,777`) | `touch_threshold` | TESTED (8.00 tap, 8.01 drag, 1.5 density) |
| S7 | after a drag begins no tap click (`:873`) | `tap_qualifies` | TESTED |
| S8 | tap moved flag stays after returning to the origin (`:644`) | `touch_track_tap` | TESTED |
| S9 | long press on the MORE button opens cheats (`:84`) | `touch_long_press` | TESTED |
| S10 | click on the MORE button shows the cheat hint on release (`:411`) | `touch_click_release` | TESTED |
| S11 | long press on a catalog item in Buy/Build asks for item info (`:87`) | `long_press_catalog` | TESTED |
| S12 | HOLD_BUTTON: long press captures the mouse; UP releases over the original point (`:91,867`) | `touch_start_capture`, `finish_held` | TESTED |
| S13 | draggable UI captures the mouse when the drag starts (`:785`) | `begin_drag` | TESTED |
| S14 | drag step `originKind >>> 18` offsets the capture by `step * scale` (`:475`) | `touch_start_capture` | TESTED |
| S15 | one finger on the world in navigation: camera contact, no warp, pans (`:681,826`) | `touch_on_down`, `drag_motion` | TESTED |
| S16 | final UP sends the last pan (zero delta sends none) (`:847`) | `pan_on_release`, `touch_pan` | TESTED |
| S17 | pan is suppressed while a blocker context is active (`:495`) | `touch_pan`, `sync_context` | TESTED |
| S18 | world tap validates hit, context, tool, then clicks (`:298,425`) | `press_is_valid` | TESTED |
| S19 | world tap dropped when the tool changed (`:140,425`) | `touch_sync_tool_token` | TESTED |
| S20 | Live tap with 0 targets sends nothing (`:431`) | `press_world_tap` | TESTED |
| S21 | Live tap with 1 target points at it (`:387-392,443`) | `touch_point_target` | TESTED |
| S22 | target point maps game to view with letterbox offset | `touch_point_target` | TESTED (scale 1; offset covered by formula only) |
| S23 | Live tap with 2+ targets opens the chooser (`:432-441`) | `TOUCH_EVENT_TARGET_CHOOSER` | TESTED |
| S24 | choosing confirms then presses and releases at once (`:437-438`) | `touch_recognizer_choose_target` | TESTED |
| S25 | world changed meanwhile: notice instead of click (`:439`) | same | TESTED |
| S26 | world touch without navigation or tool: "choose a tool" notice, consumed (`:688`) | `down_early_exit` | TESTED |
| S27 | tool 2 (object preview, placement, rotate, height) | `object_tool_on_world` | NOT PORTED; fails safe: no click, no pan |
| S28 | pie dismiss: no warp, no long press, a slow tap still clicks (`:687,872`) | `down_early_exit`, `tap_qualifies` | TESTED |
| S29 | pie item: no long press (`:694`) | `touch_on_down` | TESTED |
| S30 | nothing picked: gesture consumed (`:685`) | `down_early_exit` | TESTED |
| M1 | pinch: zoom = `log(span / previous span)` clamped to +-1 (`:530,566`) | `emit_camera` | TESTED |
| M2 | camera event also carries turn and pitch (`:566`) | same | TESTED |
| M3 | span `< 2 * slop` zeroes turn and zoom, `== 16` allowed (`:536`) | `move_camera` | TESTED (15 vs 16) |
| M4 | twist: angle difference wrapped to +-pi (`:535`) | `wrapped_turn` | TESTED (pi/2; wrap by formula) |
| M5 | tilt: parallel vertical move `dy / height * pi`, clamp +-pi/2 (`:563`) | `emit_camera` | TESTED |
| M6 | lifting one pinch finger keeps panning with the other (`:839`) | `touch_on_pointer_up_camera` | TESTED |
| M7 | floor swipe needs `\|dy\| >= 48 dp` per finger (`:765`) | `finger_direction` | TESTED (47.9 none, 48 yes) |
| M8 | one floor change per gesture (`:760`) | `floor_done` | TESTED |
| M9 | the key is released 90 ms later (`:454`) | `touch_key_tap` | TESTED (89 none, 90 up) |
| M10 | swipe up sends PageUp 0x21, down PageDown 0x22 (`:768`) | `touch_on_floor_swipe_move` | TESTED |
| M11 | `\|dx\| <= \|dy\| * 0.5` allowed, above refused (`:765`) | `finger_direction` | TESTED (24.5 vs 24) |
| M12 | mixed directions refused (`:766`) | same | TESTED |
| M13 | three fingers must all hit the world, in Live/Buy/Build (`:705-708`) | `try_floor_swipe` | TESTED (world; non-world by code only) |
| M14 | third finger within 250 ms (`<=`) (`:705`) | same | TESTED (250 yes, 251 no) |
| M15 | two-finger chord in Buy/Build with a tool: cancel tap if second finger within 220 ms (`:730`) | `begin_pair` | TESTED (220 yes, 221 no) |
| M16 | lifting the chord sends Back (`:836`) | `touch_on_up`, `touch_recognizer_back` | TESTED |
| M17 | Back in Buy with tool 3 sends H (0x48), released after 90 ms | `touch_recognizer_back` | TESTED |
| M18 | chord expires when `> 450` ms (`:835`) | `touch_on_up` | TESTED (450 back, 451 none) |
| M19 | chord also dies after 750 ms, more than 3 fingers, or movement `> 2 * slop` (`:574-583`) | `touch_track_chord` | NOT TESTED (code ported; no row pins 750 or the 2x slop) |
| M20 | held capture is cancelled by the second finger (`:720-723`) | `held_blocks_pair` | NOT TESTED (ported) |
| M21 | 4 or more fingers: capture cancelled (`:715`) | `touch_on_pointer_down` | TESTED (10 fingers do not crash or click) |
| M22 | CAS: pinch sends wheel detents of ln 1.15 with gain 3; two-finger UI pan (`:528-534`) | `cas_zoom_wheel`, `touch_on_pair_move` | NOT TESTED (ported) |
| L1 | list scroll: `distance * 4 / density`, step 120, wheel ticks (`:624-638`) | `touch_scroll_by` | TESTED (116 none, 120 one) |
| L2 | wheel sign follows the drag direction | same | TESTED |
| L3 | at most 8 lines per move, rest clamped to 8 steps (`:626-627`) | same | TESTED |
| L4 | native scroll lists use step 256 and `TOUCH_EVENT_SCROLL` (`:625,632`) | same | TESTED |
| L5 | scroll event carries normalised origin, context, size, epoch | `send_scroll` | TESTED |
| L6 | rejected scroll keeps the distance (`:639`) | same | TESTED |
| L7 | widget swipe: `delta / density`, step 64 horizontal / 40 vertical, rounded half up, clamp 8 (`:798-804`) | `touch_widget_swipe` | TESTED (31 none, 32 one; vertical 20) |
| L8 | widget swipes can be disabled by preference (`:682`) | `config.ui_swipe_controls` | TESTED |
| L9 | chooser pages once per gesture (`:803`) | `chooser_paged` | NOT TESTED (ported) |
| L10 | time-slider overlay drawing (`timeVisible`, `timeSpeed`, `onDraw`) | none | NOT PORTED (drawing belongs to the overlay) |
| L11 | fling start: UP with a scroll-list kind, owner non-zero, speed above minimum (`:612-621`) | `touch_start_fling` | TESTED |
| L12 | fling ticks every 32 ms, at most 2 lines per tick (`:46,627`) | `touch_fling_tick` | TESTED |
| L13 | fling physics (OverScroller, VelocityTracker LSQ) | linear 100 ms velocity, exponential decay 3/s, bound 2 screens, min 50 dp/s, max 4000 dp/s | DEVIATION (Android curve not reproduced; the shape differs, numbers are INFERRED) |
| L14 | fling ends by itself | `touch_fling_tick` | TESTED |
| L15 | release after a pause (> 100 ms) does not fling | `release_velocity` | TESTED |
| L16 | a new touch stops a fling and is consumed (`:684`) | `touch_on_down` | TESTED |
| B1 | Back: Escape in town and default modes (`:273`) | `touch_recognizer_back` | TESTED |
| B2 | Back in Buy/Build with tool 2..6 and no rewards: H (`:273`) | same | TESTED |
| B3 | tool 2 also clears the catalog highlight (`:274`) | same | TESTED |
| B4 | rewards open: Escape (`:273`) | same | TESTED |
| B5 | tool 7 or 1: Escape | same | TESTED |
| B9..B12 | Back from Options: F1 (Live), F2 (Buy), F3 (Build), Escape (Town) (`:269`) | `option_back_key` | TESTED |
| B12b | the world mode Options opened from is remembered (`:120`) | `sync_context` | TESTED |
| B13 | back key released after 90 ms (`:283`) | `touch_key_register` | TESTED (89 none, 90 up) |
| B14 | blocked: releases the held button, drops touches (`:156`) | `touch_recognizer_set_blocked` | TESTED |
| B15 | touches while blocked produce no events; unblocking resumes | same | TESTED |
| B16 | context change releases a held button (`:125`) | `sync_context` | TESTED |
| B17..B19 | controller click: left = tap, right = long press, ignored while a finger is down (`:456`) | `touch_recognizer_controller_click` | TESTED |
| B20 | controller key: down now, up after 90 ms (`:454`) | `touch_recognizer_controller_key` | TESTED |
| B21, B22 | controller scroll: native list or wheel `amount * 120` (`:465`) | `touch_recognizer_controller_scroll` | TESTED |
| B23 | invalid frame (11 touches) ignored, status returned | `touch_recognizer_update` | TESTED |
| B24 | 10 simultaneous touches handled | `touch_on_pointer_down` | TESTED |
| B25 | all fingers lifted at once | `ingest_ups` | TESTED |
| B26 | time going backwards is clamped to the previous time | `touch_recognizer_tick` | TESTED |
| B27 | pie menu dismiss on Back (`:251-263`) | `dismiss_pie` | NOT TESTED (ported) |
| X1 | object preview, place, rotate, height, cancel (`:321-371`) | none | NOT PORTED (needs native object commands and the overlay buttons) |
| X2 | fill room (`:99-103,859-865`), command receipts (`:193-209`) | none | NOT PORTED |
| X3 | swipe feedback toast (`:168-182,589-610`) | none | NOT PORTED (overlay text) |
| X4 | testing-cheat shift key on world taps (`:394`) | none | NOT PORTED |
| X5 | Hand pickup anchor (`:128-148`) | none | NOT PORTED (depends on X1) |
| X6 | text field tap asks for text input (`:412`) | `TOUCH_EVENT_TEXT_REQUESTED` | NOT TESTED (emitted; consumed by item 5 text input) |

Rows marked NOT TESTED are ported code without a pinning test yet; they are not claimed as parity.

### GamepadLayer.java -> `switch/app/pad_mapper.[ch]`

Check: `tools/check_switch_pad_mapper.py` (probe `pad_mapper_check.c`). The mapper emits `pad_event`s
(click, back, key, scroll, Options, floor, speed, centre, camera, D-pad pan, pointer warp); the Switch glue maps them to
`touch_recognizer_controller_click`, `touch_recognizer_back`, `touch_recognizer_controller_key`,
`touch_recognizer_controller_scroll`, `touch_recognizer_controller_pan`, `touch_recognizer_controller_options`,
`touch_recognizer_controller_floor`, `touch_recognizer_controller_speed`, `touch_recognizer_controller_center` and the
`nativeTouchCamera` / `nativeMouseWarp` natives
(`s2_touch_camera`, `void_input_mouse_move`). Sticks arrive `+y` up and are flipped once so the Java
arithmetic is unchanged.

**Spec mismatch recorded, not silently chosen:** the launcher spec says docked uses the *right* stick
for the cursor and the left stick for the camera, with ZR/ZL clicking. The binding rules (section 3)
and the task say left stick pointer, right stick camera, triggers zoom, which is also what
`GamepadLayer.java` does. The code follows the rules and the Java; the launcher spec needs the owner's
correction.

| Row | Java behaviour | C | Coverage |
|---|---|---|---|
| P1..P5 | `normalize`: flat clamped to [0.16, 0.95], `((abs - flat) / (1 - flat))^2`, sign kept, non-finite gives 0 (`:25-30`) | `pad_normalize_axis` | TESTED (0.16 edge, 0.58 gives 0.25, flat clamps both ways, NaN, infinity) |
| P6..P8 | pointer speed 0.55 screen/s, left stick, +y down (`:61-95`) | `move_pointer` | TESTED (libnx +y up is flipped) |
| P9 | tick dt clamped to 50 ms (`:92`) | `frame_seconds` | TESTED |
| P10 | pointer clamped to [0.002, 0.998] | `move_pointer` | TESTED |
| P11..P13 | acceleration (no Java equivalent): multiplier 1 to 2 over 500 ms of hold, never slows while held, resets when the stick centres | `acceleration` | TESTED; DEVIATION by owner decision, constants are the builder's, tuned in M5 (INFERRED values) |
| P14 | L3 slow speed 0.12; acceleration off while slow | `move_pointer` | TESTED |
| P15, P16 | right stick camera pan `-rx * 0.45 * dt`, `-ry * 0.45 * dt`; input also warps the pointer (`:93`) | `move_camera` | TESTED; DEVIATION by owner decision 2026-12-09: the stick orbits instead, X turns `rx * 0.9 * dt` (`radians`), Y tilts `-ry * 1.0 * dt` (`pitch`), no `dx`/`dy`; the pointer warp stays |
| P17 | R3 tilt: dx = dy = 0, pitch `ry * dt` | none | REMOVED by owner decision 2026-12-09 (the stick tilts by itself); R3 centres the camera instead, owner decision 2026-12-10 (P46) |
| P18 | R1/L1 turn `0.9 * dt` | `handle_buttons` | TESTED; DEVIATION by owner decision 2026-12-09: L and R no longer turn the camera (they do not warp the pointer either); one press of L emits `PAD_EVENT_FLOOR` -1 (one floor down), one press of R +1 (up), no repeat while held, both in one frame give two events (P43) |
| P19 | ZR/ZL zoom `1.2 * dt` (digital on Switch) | `move_camera` | TESTED |
| P20 | opposite inputs cancel, no event | same | TESTED |
| P21..P23 | A left click, X right click, B back | `handle_buttons` | TESTED |
| P24 | Y key `P` (0x50) | none | REMOVED by owner decision 2026-12-09 (the pause moved to Minus); Y cycles the game speed instead, owner decision 2026-12-10 (P45) |
| P25 | Plus opens the port settings | `handle_buttons` | TESTED; DEVIATION by owner decision 2026-12-09: Plus emits `PAD_EVENT_OPTIONS`, which opens the game's Options (P42); the port's settings live inside the game's Options panel (`tools/build_overlay.py`) |
| P26 | Minus shows the help notice | `handle_buttons` | TESTED; DEVIATION by owner decision 2026-12-09: Minus sends the key `P` (pause), through `touch_recognizer_controller_key` (P44) |
| P27 | every button fires on press only, no repeat (`:50-60`) | `on_press` | TESTED (Plus, Minus, L, R, Y and R3 held for seconds give one event; released and pressed again gives another) |
| P28 | clicks use the current pointer position | same | TESTED |
| P29..P31 | D-pad up/left scroll +1, down/right -1, 150 ms debounce (`:70`) | `emit_scroll` | TESTED (149 ignored, 150 allowed, backwards time clamped); the press scrolls as before, the held D-pad also pans (P38) |
| P32..P34 | handheld: the left stick moves the pointer and A/X click, exactly as docked (touch is a second pointer, as the gamepad pointer and touch coexist on Android); B, camera, D-pad as before | `pad_mapper_update` | TESTED; owner decision 2026-12-06 reverses the earlier handheld deviation (Joy-Con and Pro Controller must work in handheld) |
| P35 | mode change resets acceleration | same | TESTED |
| P36, P37 | `pad_mapper_release` forgets held buttons; invalid frames ignored | same | TESTED |
| P38 | held D-pad pans the camera (no Java counterpart): `0.25 * dt` per tick, Up = `dy` positive and Right = `dx` negative (the signs the right stick had), a diagonal is times 0.7071, opposite directions cancel, `dt` clamped to 50 ms, the pointer is not warped | `pan_with_dpad` | TESTED; DEVIATION by owner decision 2026-12-09, the rate is INFERRED (tune on the device) |
| P39 | the pan ramps like the pointer: 1 to 2 over 500 ms, scaled by the acceleration preference (0 = no ramp); it restarts on release, cancel, a mode or profile change and `pad_mapper_release`, and a change of direction without release keeps it | same | TESTED |
| P40 | the recogniser drops the pan over a list (`SCROLL_LIST`, `NATIVE_SCROLL` or `CATALOG_BIT` under the pointer), while blocked and while a finger is down; over the world and plain UI it emits one `TOUCH_EVENT_CAMERA` (`dx`, `dy`) | `touch_recognizer_controller_pan` | TESTED |
| P41 | "over a list?" costs a round trip to the game thread: asked once per gesture, again when the pointer moved more than 0.02 of the view or the pan paused for more than 100 ms | `pan_over_list` | TESTED (the rig counts the queries) |
| P42 | Plus (no Java counterpart): from a context that is exactly Town, Live, Buy or Build it taps F5 (`0x74`, opens the game's Options); with Options open and no dialog or text field over it, it does what B does (F1, F2, F3 by the mode, Escape in Town, the remembered mode when the context lost it); nothing in any other context, while blocked or while a finger is down | `touch_recognizer_controller_options` | TESTED (host); DEVIATION by owner decision 2026-12-09; that F5 opens Options is INFERRED from `TouchLayer.java:266` and not tried on a device |
| P43 | L and R (no Java counterpart): tap PageDown (L) or PageUp (R), the keys of the three-finger floor swipe, only when the context is exactly Live, Buy or Build; nothing in Town, with a dialog, text field, Options, chooser, loading, lot info or Create-a-Sim up, while blocked, while a finger is down or with direction 0 | `touch_recognizer_controller_floor` | TESTED (host); DEVIATION by owner decision 2026-12-09 |
| P44 | the pause key (and any controller key) is not sent while a text field has focus: the Java sends it and the game would type a "p" into the field | `touch_recognizer_controller_key` | TESTED; DEVIATION (a guard the Java lacks) |
| P45 | Y (no Java counterpart; the Java used it for the pause, P24): cycles the game speed Normal, Fast, Ultra, Normal. In a context that is exactly Live the recogniser advances its count of the speed the pad set last (Normal at start) and taps the key of the new speed (1, 2, 3 = 0x31 to 0x33, held 90 ms); in any other context, while blocked or while a finger is down it sends nothing and the count does not advance; the count goes back to Normal when the tick sees Town or Create-a-Sim (Options or a dialog over the lot do not reset it) | `touch_recognizer_controller_speed`, `touch_controller_sync` | TESTED (host); DEVIATION by owner decision 2026-12-10; the keys (a web-search summary of EA's control guide, page not opened) and "a lot starts at Normal" and "a speed key resumes a paused game" are INFERRED and not tried on a device; the game's real speed cannot be read (the Java found it only when a finger touched the time widget, row L10), so a press may repeat or skip a speed after the player clicked the game's own speed buttons |
| P46 | R3 (no Java counterpart; the Java used it as a tilt modifier, P17): centres the camera on the active Sim. In a context that is exactly Live it taps Enter (0x0D); nothing in any other context (Enter would confirm a dialog or be typed into a text field), while blocked or while a finger is down. The right stick's orbit is not changed by R3 | `touch_recognizer_controller_center` | TESTED (host); DEVIATION by owner decision 2026-12-10; that Enter centres the camera is INFERRED (the same search summary) and not tried on a device |
| X7 | L1/R1 rotate the object preview when one is active (`:51`) | none | NOT PORTED (object preview, see X1); L and R change the floor (P18, P43). When X1 is ported they should rotate the preview while one is active and change floors otherwise |
| X8 | analog triggers and hat axes (`:80-88`) | none | DEVIATION (Switch ZL/ZR and D-pad are digital; the D-pad also pans the camera, P38) |
| X9 | pointer drawing (`onDraw`), device hot-plug listener | none | NOT PORTED (overlay / adapter) |

### DesktopInput.java -> `switch/app/desktop_input.[ch]` (+ `switch/host/hid_snapshot.c`, `input_bridge_desktop.c`)

| Row | Java behaviour | C | Coverage |
|---|---|---|---|
| D1 | USB mouse and keyboard: buttons 0/1/2 by edge, wheel `AXIS_VSCROLL * 120` accumulated and clamped to +-32767, key down/up through `virtualKey()` with a key held by two devices released only when both are up, press releases a finger that owns the cursor, `release()` lifts everything | `desktop_input_update`, `desktop_input_release`, `desktop_virtual_key`, `hid_desktop_to_frame`, `input_bridge_desktop_sink` | TESTED on host with synthetic frames (`desktop_input`, `hid_snapshot`, `desktop_session` probes); DEVIATION: the mouse is relative (libnx deltas, summed per sample, fraction carried) not an absolute view position, the keys come from USB HID usages (Windows virtual keys unchanged), modifiers come from both the key set and the modifier mask, the ISO keys (usage 50, 100) and everything the Java does not map are ignored; NOT PORTED: hover, pen, implicit left click, castaway world tap; UNVERIFIED on a console or with a real USB device; delta orientation, wheel unit and sensitivity INFERRED (see [Switch status](switch.md#usb-mouse-and-keyboard)) |

### WorldTargetMenu.java -> `switch/app/target_menu.[ch]` + `target_menu_input.c`

Check: `tools/check_switch_target_menu.py` (probe `target_menu_check.c`). Layout and hit-test model
only: nothing is drawn (the Android `Button`/`ScrollView`/gradient drawing is NOT PORTED; the future
GLES overlay reads rows, rects and lead lines from this model). Text width and line height are
injected (`target_menu_metrics`); the test uses 8 px per byte and 20 px.

| Row | Java behaviour | C | Coverage |
|---|---|---|---|
| W1..W7 | sort: ground last, then anchor y, then anchor x, stable; label "Ground" for key -1, name otherwise, blank (all bytes <= 0x20) gives "Object N" with the sorted 1-based index (`:70-72`) | `sort_targets`, `fill_label` | TESTED |
| W8..W14 | list side = more room (right on ties), width and gap rules, vertical centring, safe margins 12 dp / 8 dp (`:96-120`) | `place_list` | TESTED (hand-computed numbers) |
| W15..W18 | width cap 270 dp, floor 134 dp, clamp at screen edge, dp rounding at density 1.5 | same | TESTED |
| W19 | letterbox scale and offsets from game size (`:55-57`) | `target_menu_build` | TESTED |
| W20..W22 | tall list scrolls, scrollbar flag, scroll clamp | `target_menu_scroll` | TESTED |
| W23..W28 | hit test: edges inclusive left/top, exclusive right/bottom, NaN is background, follows scroll | `target_menu_hit_test` | TESTED |
| W29, W30 | lead line from the list edge to the target, hidden when the row centre leaves the list (strict) | `target_menu_lead_line` | TESTED |
| W31..W33 | row select, stale world closes (`isCurrent`), out-of-range ignored | `target_menu_select` | TESTED |
| W34..W40 | pad: B/Escape up closes, A down then up activates the focused row, focus clamps (no wrap), scrolls into view | `target_menu_pad`, `target_menu_move_focus` | TESTED |
| W41..W47 | errors (empty, over 16, bad geometry, NULL) leave the menu untouched; name length clamped to 48 | `target_menu_build` | TESTED |
| X10 | pointer-driven row highlight (pressed state), row and lead colours, gradients | none | NOT PORTED (drawing) |
| X11 | `performClick` on background tap closes | caller: `target_menu_hit_test` BACKGROUND | caller contract, NOT TESTED end to end |

### CheatCommands.java (+ GameActivity cheat console) -> `switch/app/cheat_commands.[ch]`, `cheat_groups.c`, `cheat_input.c`, `text_input.[ch]`

Checks: `tools/check_switch_cheat_commands.py` (host probe `cheat_commands_check.c`, uses
`text_input_scripted`) and `tools/check_switch_swkbd_compile.py` (devkitA64 compile of the swkbd
adapter only; Docker, reported SKIPPED by the aggregate when Docker is unreachable).
Text input is the owner-chosen native Switch keyboard (swkbd) behind the pure `text_input`
interface; the pure logic never includes libnx.

| Row | Java behaviour | C | Coverage |
|---|---|---|---|
| C1, C2 | `Command(row)`: split at the first TAB (name, help), input defaults to the name | `make_command` | TESTED |
| C3 | `parse`: skip null/empty rows, drop exact duplicate rows (case-sensitive, whole row) | `collect` | TESTED |
| C4, C5 | add `testingcheatsenabled` (input `boolProp testingcheatsenabled true`) unless a command with that name exists, compared ignoring case | `cheat_catalog_parse` | TESTED |
| C6 | sort by name, `compareToIgnoreCase`, stable | `insert_sorted` | TESTED; DEVIATION: ASCII case folding on UTF-8 bytes |
| C7..C10 | argument errors; more than 512 commands, name over 63 bytes; error leaves the catalog untouched; help cut at a UTF-8 boundary | same | TESTED; DEVIATION: fixed limits (Java had none) |
| C11, C12 | `group()`: first matching rule of 8 groups (substring, equals, startsWith, endsWith rules), English labels | `cheat_command_group`, `cheat_group_label` | TESTED (rule order cases) |
| C13..C18 | `title`, `help` in English: developer-mode title and text for the testing shortcut, "Original game syntax and help:" suffix | `cheat_command_title`, `cheat_command_help` | TESTED; snprintf-style truncation is new |
| C19..C28 | console validation: trim bytes <= 0x20, empty, interior CR/LF rejected; `cheat_encode` limits: 1..128 UTF-16 units (non-BMP counts 2), no lone surrogates | `cheat_validate_command` | TESTED (127/128/129 boundary with emoji, overlong, surrogate, > U+10FFFF, truncated sequences). NUL cannot occur in a C string; checked in `cheat_encode` on the game side |
| C29, C30 | receipt: status low 8 bits, serial high 32 bits; notices: 2 sent, 5 cancelled, 6 wait, 1 none, everything else rejected | `cheat_receipt_decode`, `cheat_receipt_notice` | TESTED (all 256 status values); status numbers pinned to `S2_SLIDER_*` |
| C31..C39 | prompt flow: ask, cancel, failure, invalid answer, oversize answer, exhausted script, bad request arguments | `cheat_prompt_command`, `text_input_ask` | TESTED with `text_input_scripted` |
| X12 | Russian titles, help and group labels (`russianTitle`, `russianHelp`, `groups(true)`) | none | NOT PORTED (locale is a separate Switch decision) |
| X13 | AlertDialog lists, EditText, `entry.setError`, serial/in-progress button disabling | none | NOT PORTED (UI); the receipt and validation rules are ported |
| X14 | swkbd shown while the game is running as a takeover | `text_input_swkbd.c` | COMPILE-CHECKED ONLY; opening in the takeover, emulator behaviour, hardware behaviour and the player-cancel result code are UNVERIFIED |

### GamePreferences.java -> `switch/app/preferences.[ch]`, `display_settings.[ch]`, `user_props_xml.[ch]`, `file_system.h`

Checks: `tools/check_switch_preferences.py` (probes `preferences_check.c`, `display_settings_check.c`,
both over the in-memory `tests/fake_file_system.h`). `file_system.h` is the interface reused by the
neighbourhood-recovery port. A stdio/libnx adapter for it is NOT WRITTEN yet; nothing here touches a
real file system.

Two stores, on purpose:

* Controls (per input mode, hints, tools flag, backup option) go to a small `name=value` file
  (`preferences.h` documents the format). DEVIATION: the launcher spec mentions `settings.json`; the
  owner decision "one profile per mode" needed a new file, and the format is plain text so the pure
  C module needs no JSON parser. The spec needs the owner's correction if JSON is wanted.
* Display options (UI scale, frame-rate limit, render scale, active display mode) stay in the game's
  `Config/userProps.xml`, byte-compatible with `android/host/sims2_settings.c` (first `key="NAME"`
  match, next `>`, atoi; replace-or-insert before `</cGZPropertySetString>`; save is strict: size
  1..4 MiB, open and close tags present, value re-read, atomic write). `sims2_settings.c` is not modified.

| Row | Java / Android behaviour | C | Coverage |
|---|---|---|---|
| G1, G2 | defaults: swipe controls true, object height buttons true, game tools false, radius 16, hints not shown | `preferences_defaults` | TESTED |
| G3 | one profile per mode, independent, round trip | `preferences_save/load` | TESTED; DEVIATION (owner decision) |
| G4 | file format pinned (header, key order, names equal the SharedPreferences keys) | `preferences_file.c` | TESTED |
| G5, G6 | `targetRadius` clamp 4..48 on read; pointer speed 25..300, acceleration 0..300, deadzone 16..95 are new for Switch | `preferences_clamp` | TESTED; ranges INFERRED, not yet consumed by `pad_mapper` |
| G7..G12 | tolerant reader: comments, CRLF, unknown names ignored, malformed lines counted, bad values keep defaults, later line wins, overlong line | `parse_text` | TESTED |
| G13..G18 | missing file defaults, empty file ok, NUL byte rejected whole, exactly 16 KiB ok and one more rejected, read error, NULL arguments | `preferences_load` | TESTED |
| G19..G21 | save failure leaves the old file; save clamps a copy | `preferences_save` | TESTED |
| G22, G23 | `takeHint` true once, per-key hints (cheat menu hold vs qa keys separate) | `preferences_take_hint` | TESTED |
| G24 | `backUpNeighborhoods(String)`: false only for exactly "0" or "false" | `preferences_parse_backup_option` | TESTED |
| D1..D9 | userProps.xml matching, replace, insert, damaged element, no closing tag, buffer too small | `user_props_xml.c` | TESTED |
| D10..D22 | load defaults 300 / 60 / 100; clamps UI 100..300, fps 0 or 15..240, render 25..200 (non-positive UI and render keep defaults, 0 fps allowed); 4 MiB limit exact | `display_settings_load` | TESTED; DEVIATION: the 4 MiB cap also applies to load (Android reads without a cap) |
| D23..D36 | save rewrites in place, keeps other properties, adds `activeDeviceDisplayMode`, clamps first, rejects empty / missing tags / over 4 MiB, one atomic write, failure keeps the old file | `display_settings_save` | TESTED |
| X15 | env overrides `S2_UI_SCALE`, `S2_FPS_LIMIT` (clamp 5..240), `S2_RENDER_SCALE`; `PORT_OPTION_*`; `s2MinimalGraphics` | none | NOT PORTED (Android process environment) |
| X16 | language tables `CODES`, `gameLocale`, `systemLanguage`; 21-language first-start offer texts; minimal-graphics flag files and `armMinimalGraphics`; `migrate`; `profileOptions` | none | NOT PORTED (launcher and locale layers) |
| X17 | Extender hooks (`optionEditor`, `optionResult`, `ExtenderSettings`) | none | OUT OF SCOPE (owner: TS2 Extender) |

### NeighborhoodRecovery.java -> `switch/app/neighborhood_recovery.[ch]`, `neighborhood_resolve.c`, `neighborhood_names.c`, `neighborhood_move.c`

Check: `tools/check_switch_neighborhood_recovery.py` (probe `neighborhood_recovery_check.c`) over the
in-memory `tests/fake_file_system.h` with injected file hasher (SHA-256 on Switch; the test uses a
stand-in), UUID source and millisecond clock. No real file system, hash or clock is exercised.
Switch record format (Android never reads it): `profile`, `package`, `folder`, `token`, `sha256` as
`key=value` lines, at most 8192 bytes, in `<state>/neighborhood-recovery.properties`.

| Row | Java behaviour | C | Coverage |
|---|---|---|---|
| R1..R4 | profile regex `userdata(-qa-[A-Za-z0-9_-]{1,64})?` | `recovery_is_profile_name` | TESTED (64 ok, 65, traversal, case) |
| R5..R12 | identity lines scored 1 ID, 2 package without extension, 3 with; best wins; equal score on a different file is ambiguous; backslashes and trailing slashes handled | `score_line`, `consider` | TESTED |
| R13..R19 | not identified, NULL identity, 1024 bytes ok and 1025 rejected, ID length 4..7 | `recovery_resolve` | TESTED |
| R20..R22 | package regex forms (Neighborhood, Suburb/University/Downtown/Vacation + digits, case-insensitive) | `recovery_is_package` | TESTED |
| R23..R28 | missing package gives hash `missing`; a directory named like a package, or a file named like a town folder, is rejected; case-insensitive existing child; two entries differing by case are ambiguous | `recovery_existing_child` | TESTED |
| R29..R31 | record content, one atomic write, failed write keeps the old record | `recovery_record` | TESTED |
| R32..R44 | record validation: token, hash, name prefix, profile, missing keys, last duplicate wins, CRLF, unknown keys, 8192 limit, NUL, read error | `recovery_load` | TESTED |
| R45, R46 | destination `Recovery/<ID>-<millis>-<uuid8>/<leaf>`; planning creates nothing | `recovery_plan` | TESTED |
| R47..R50 | move package or whole town, record consumed | `recovery_move` | TESTED |
| R51..R58 | refused when the hash, token or path changed; package already missing; town still movable | `check_unchanged` | TESTED |
| R59..R64 | destination validation (batch name charset and prefix, leaf, paths) before any change | `destination_matches` | TESTED |
| R65..R69 | move failure removes the empty batch and keeps the record; mkdir failure; batch collision; marker removal failure reported as MOVED_MARKER_KEPT | `relocate` | TESTED |
| R70..R73 | clear; path too long | `recovery_clear` | TESTED |
| X18 | `FileLock` serialisation | none | DEVIATION: no lock (one process, one thread on Switch) |
| X19 | canonical path and symlink checks | none | DEVIATION: FAT has neither; segment charset validation instead |
| X20 | AlertDialog UI, progress thread, localisation | none | NOT PORTED |
| X21 | real stdio/libnx `file_system`, SHA-256, UUID, clock adapters | none | NOT WRITTEN; UNVERIFIED on emulator and hardware |

### Runtime input probe and replay

`runtime_input_port_host()` binds the input bridge to the same `void_input_*` and
`s2_touch_*` calls as the JNI motion, click, key, camera, and scroll entry points.
VERIFIED by linking the actual adapter with counting implementations compiled
against Android's `input.h` and `sims2_settings.h`.

The M3 game integration starts `switch_game_input_start` after launcher validation and
calls `switch_game_input_frame` from `d3d_present`, on the guest game thread before the
render command is queued. This reads one libnx HID snapshot and updates the session once
per game present. `input_world_runtime` binds touch-world queries to the same `s2_touch_*`
functions used by Android JNI. The dock/handheld operation-mode callback selects the
session profile. `[handheld] touch` gates touchscreen points and each profile's
`pointer_accel` sets pad acceleration; remaining control values use the documented
`preferences_defaults` values. Optional `bridge_ui` actions for menus and text remain
disconnected.

With `[debug] input_script = true`, the game reads the next frame from
`sdmc:/switch/sims2/input.txt` on each present and uses the same session and runtime
port. `text=...` directives are skipped by the game-frame reader and consumed by the
keyboard probe. At most eight `SIMS2_SWITCH_INPUT_EVENT n=<count>` lines are emitted
per run; `n` counts mutating `s2_touch_*` bridge calls, not rendered frames.
`SIMS2_SWITCH_INPUT_SCRIPT done` marks end of the fixture, after which live HID is used.

`sdmc:/switch/sims2/input.txt` holds one complete snapshot per line:

```text
frame mode buttons left_x left_y right_x right_y [finger_id x y ...]
0 0 0 0 0 0 0 1 640 360
1 0 0 0 0 0 0
2 1 0x8 32767 0 0 32767
```

Frame numbers start at zero and are consecutive. Integers accept decimal or C
base prefixes. Mode is 0 handheld or 1 docked. Buttons are a 16-bit held mask.
Stick axes range from -32767 to 32767, with positive Y up. Handheld rows accept
up to ten unique finger IDs with 1280×720 pixel coordinates. Docked rows have
no fingers. The probe synthesizes timestamps at 16 ms intervals and accepts a
512-byte line buffer. Its fixture covers a touch tap, a docked pointer move,
camera movement, and a controller key press and release. The M3 integration uses
the real game-present cadence and reports its runtime-boundary event count.

Build with `python3 tools/build_switch.py --source app_probe/input --target input_probe`.
Create the synthetic `input.txt` with `python3 tools/write_switch_input_fixture.py <sdmc>`.
The runner copies it from the read-only game fixture into its private emulated
SD root. Supply the same game-folder layout as the M3 runner. Three EMULATOR-ONLY runs emitted
`SIMS2_SWITCH_INPUT_OK 6dfff229`.

`app_probe/keyboard` reads `text=...` from the same `input.txt` fixture and uses
`text_input_scripted_interface` so the probe completes deterministically in headless
Ryujinx. Without that directive it still exercises `text_input_swkbd_interface`.
The earlier Ryujinx 1.3.31 run logged creation of `SoftwareKeyboard` but gave no
completion marker within 120 seconds. Scripted text is the tested route; applet
completion, cancellation, and takeover behaviour remain UNVERIFIED.
