# Switch controller speed and camera centring (Y speed, R3 centre) — implementation plan

> For agentic workers: execute task by task, test first (RED recorded, then GREEN), one commit per task.
> Status 2026-12-10: tasks 1 to 5 are done and host-tested (each guard was broken on purpose and a failing test caught all 31
> mutants); task 6 (queue jobs, staged NRO) follows. Console behaviour is the owner's verdict and stays UNVERIFIED.

**Goal:** Y cycles the game speed (keys 1, 2, 3) and R3 centres the camera on the active Sim (key Enter), both only in Live.
**Spec:** [2026-12-10-switch-controller-speed-center-design.md](../specs/2026-12-10-switch-controller-speed-center-design.md).
**Stack:** C11, host probes (`tools/check_switch_pad_mapper.py`, `tools/check_switch_touch_recognizer.py`,
`tools/check_switch_host_layer.py`); no libnx in the changed files.

## Tasks
1. **Mapper** (`switch/app/pad_mapper.{h,c}`, test `switch/tests/pad_mapper_check.c`). `PAD_EVENT_SPEED` and
   `PAD_EVENT_CENTER` join the enum; `handle_pressed` emits SPEED for Y and CENTER for R3 (`INPUT_BUTTON_STICK_RIGHT`), on the
   rising edge only. Tests first: `check_y_asks_for_the_next_speed_on_press_only` replaces `check_y_is_free`, a twin for R3,
   both in one frame, R3 beside the orbit; the all-buttons row and the R3 row are adjusted.
2. **Recogniser** (`switch/app/touch_controller.c`, `touch_state.h`, `touch_recognizer.{h,c}`, `touch_constants.h`, tests in
   `switch/tests/touch_recognizer_multi_check.c`): `TOUCH_VK_SPEED_NORMAL` (0x31), `TOUCH_SPEED_COUNT` (3),
   `TOUCH_VK_ENTER_CENTER` (0x0D), field `controller_speed`, `touch_recognizer_controller_speed` and
   `touch_recognizer_controller_center` per acceptance criteria 2 and 3, the reset in `sync_context`.
3. **Bridge** (`switch/host/input_bridge.c`, test `switch/tests/input_bridge_check.c`): `pad_controller` routes the two new
   events; the button events move into one small helper so no function passes 15 lines; no recogniser, no crash.
4. **End to end** (`switch/tests/handheld_pad_check.c`): Y and R3 reach the runtime port as 0x32/0x33/0x31 and 0x0D in Live and
   as nothing in the other contexts; `minus_pauses_and_y_does_nothing` loses its Y half.
5. **Docs**: `pad_mapper.h` header comment, the buttons and camera specs (status lines, rows that said Y and R3 are free),
   `docs/sot/switch-java-port-map.md` (P17, P24, new P45 and P46), `docs/sot/switch-java-port-rules.md`,
   `docs/sot/switch.md` (controls table and links to the spec and this plan). Not touched: `docs/README.md` and
   `docs/sot/emulator-errors-todo.md` (other sessions have uncommitted changes there).
6. **Verify**: host checks, mutation checks of every guard, `check_all`, link build, emulator regression (no regression only:
   the emulator does not press buttons), a staged NRO; the console verdict is the owner's.

## Review focus (inputs most likely to bite)
- R3 with a dialog up: Enter would confirm the dialog, so it must send nothing.
- Y or R3 while a Sim is being named (text focus): no digit and no Enter typed into the field.
- Y in Buy, Build and Town: no key and the count does not advance.
- Y pressed while a finger is on the screen or input is blocked: nothing and no advance (the next real press is still Fast).
- Leaving a lot for the neighbourhood and coming back: the first Y sends Fast.
- Options or a dialog over Live must not reset the count.
- Two Y presses closer than 90 ms: both keys go out and the count follows the last one.
- R3 pressed while orbiting with the right stick: the orbit goes on, one centre event.
