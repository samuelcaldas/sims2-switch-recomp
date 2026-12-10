# Switch controller buttons (Plus Options, Minus pause, L/R floors) — implementation plan

> For agentic workers: execute task by task, test first (RED recorded, then GREEN), one commit per task.
> Status 2026-12-09: written with the spec; console behaviour is the owner's verdict and stays UNVERIFIED.

**Goal:** Plus opens (and closes) the game's Options, Minus pauses, L/R change the floor, Y goes free.
**Spec:** [2026-12-09-switch-controller-buttons-design.md](../specs/2026-12-09-switch-controller-buttons-design.md).
**Stack:** C11, host probes (`tools/check_switch_pad_mapper.py`, `tools/check_switch_touch_recognizer.py`,
`tools/check_switch_host_layer.py`); no libnx in the changed files.

## Tasks
1. **Mapper** (`switch/app/pad_mapper.{h,c}`, test `switch/tests/pad_mapper_check.c`). `PAD_EVENT_OPTIONS` and
   `PAD_EVENT_FLOOR` (`amount` +1 up for R, -1 down for L) replace `PAD_EVENT_SETTINGS_REQUESTED` and
   `PAD_EVENT_HELP_NOTICE`; `handle_pressed`: Plus emits OPTIONS, Minus emits the P key, L and R emit FLOOR, Y emits
   nothing; `move_camera` and `anything_moving` stop using L and R. Tests: the L/R yaw rows are rewritten (L/R no longer yaw,
   no pointer warp), the all-buttons row is rewritten, new tests for hold and re-press, L and R together, Y free.
2. **Recogniser** (`switch/app/touch_back.c`, `touch_recognizer.h`, `touch_constants.h`, tests in
   `switch/tests/touch_recognizer_multi_check.c`): `TOUCH_VK_F5_OPTIONS` (0x74),
   `touch_recognizer_controller_options` and `touch_recognizer_controller_floor` per acceptance criteria 4 and 5;
   `touch_recognizer_controller_key` also ignores a pause while a text field has focus (criterion 6).
3. **Bridge** (`switch/host/input_bridge.{h,c}`, test `switch/tests/input_bridge_check.c`): `pad_controller` routes
   `PAD_EVENT_OPTIONS` and `PAD_EVENT_FLOOR`; the `settings_requested` and `help_notice` callbacks and `pad_ui` go; with no
   recogniser attached the new events are dropped without a crash.
4. **End to end** (`switch/tests/handheld_pad_check.c`): the fake game gets a settable context; Plus, Minus, L and R reach the
   runtime port as F5, P, PageDown and PageUp in the right contexts and as nothing in the others.
5. **Docs**: `pad_mapper.h` header comment, the camera spec (amended), `docs/sot/switch-java-port-map.md` (rows P18, P21 to
   P27, X7), `docs/sot/switch-java-port-rules.md`, `docs/sot/switch.md` (controls and links to the spec and this plan). Not
   touched: `docs/README.md` and `docs/sot/emulator-errors-todo.md` (other sessions have uncommitted changes there).
6. **Verify**: host checks, `check_all`, link build, emulator regression (no regression only: the emulator does not
   exercise the pad), a staged NRO; the console verdict is the owner's.

## Review focus (inputs most likely to bite)
- Plus pressed while a dialog, a text field or Create-a-Sim is up: F5 must not be sent.
- Plus pressed with Options open from Buy: it must send F2 (the remembered mode), not F5 again.
- L or R held for a second: exactly one floor per press.
- L/R in Town and in Options: nothing, and no pointer warp from the buttons alone.
- Minus while a Sim is being named: no "p" typed.
- A finger on the touch screen while a button is pressed: the key is not sent.
