# Switch controller camera mapping — implementation plan

> For agentic workers: execute task by task, test first (RED recorded, then GREEN), one commit per task.
> Status 2026-12-09: tasks 1 to 4 done and host-tested; task 5 (queue verification, emulator regression) follows the commits;
> console behaviour is the owner's verdict and stays UNVERIFIED.

**Goal:** right stick orbits the camera, the D-pad pans it, lists keep scrolling.
**Spec:** [2026-12-09-switch-controller-camera-design.md](../specs/2026-12-09-switch-controller-camera-design.md).
**Stack:** C11, host probes (`tools/check_switch_pad_mapper.py`, `tools/check_switch_touch_recognizer.py`,
`tools/check_switch_host_layer.py`); no libnx in the changed files.

## Tasks
1. **Mapper** (`switch/app/pad_mapper.{h,c}`, test `switch/tests/pad_mapper_check.c`). Replace
   `PAD_CAMERA_ORBIT_RATE` by `PAD_CAMERA_TILT_RATE` (1.0) and add `PAD_DPAD_PAN_RATE` (0.25); new
   `PAD_EVENT_DPAD_PAN` (after `PAD_EVENT_CAMERA`); `struct pad_mapper.pan_hold_ms`. `move_camera` maps stick X to yaw and
   stick Y to pitch; a new `pan_with_dpad` follows acceptance criteria 2 and 3. Tests: the camera rows P15 to P17 are
   rewritten for the new meaning, new tests for the pan (directions, diagonal, cancel, ramp, preference 0, reset,
   dt clamp, no warp) and for R3.
2. **Recogniser** (`switch/app/touch_back.c`, `touch_recognizer.h`, `touch_state.h`, `touch_constants.h`, rig counter in
   `switch/tests/touch_test_rig.h`, tests in `touch_recognizer_multi_check.c`):
   `touch_recognizer_controller_pan(recognizer, x, y, dx, dy)` per acceptance criteria 5 and 6 with a small
   `struct touch_pan_gate` in the recogniser state; a list is `TOUCH_KIND_LIST_MASK` (drag-scroll, native scroll or catalog).
3. **Bridge** (`switch/host/input_bridge.c`, test `switch/tests/input_bridge_check.c`): `pad_controller` routes
   `PAD_EVENT_DPAD_PAN`; with no recogniser attached it is dropped without a crash.
4. **Docs**: `pad_mapper.h` header comment, `docs/sot/switch-java-port-map.md` (rows P15 to P19, P29 to P31, X7, X8),
   `docs/sot/switch-java-port-rules.md`, `docs/sot/switch.md` (controls and links to the spec and this plan).
5. **Verify**: host checks, `check_all`, link build, emulator regression (no regression only: the emulator does not
   exercise the pad), then a console copy when the owner asks; verdict is the owner's.

## Review focus (inputs most likely to bite)
- D-pad held over the world with the pointer parked at a screen edge: the pan must not depend on the pointer position.
- Holding the D-pad while the left stick moves the pointer onto a list: the cache must re-ask (moved more than 0.02).
- A pan event arriving while a finger touches the screen or a modal is open: ignored.
- Switching Handheld/Docked while the D-pad is held: the ramp restarts.
- Right stick at a tiny deflection (inside the dead zone): no camera event at all.
