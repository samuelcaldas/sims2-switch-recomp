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
