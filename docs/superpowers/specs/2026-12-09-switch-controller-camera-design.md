# Switch controller camera mapping (right stick orbits, D-pad pans) — design

Status: **approved** by the owner on 2026-12-09 ("inplemente as melhorias sugeridas para o joy-con", after the
recommendation in the question "faz sentido o analogico direito controlar a camera e as setas cumprirem o papel que o
analogico direito executa hoje?"). Status of the implementation: **implemented, host-tested** (`pad_mapper`,
`touch_recognizer`, `handheld_pad` probes); **console and emulator behaviour UNVERIFIED**; the speeds below are the
builder's choice (INFERRED, tunable), not measured. Plan:
[2026-12-09-switch-controller-camera.md](../plans/2026-12-09-switch-controller-camera.md).
Amended the same day by the [buttons design](2026-12-09-switch-controller-buttons-design.md): L and R no longer turn the
camera (they change floors), which this document first left unchanged. Amended on 2026-12-10 by the
[speed and centre design](2026-12-10-switch-controller-speed-center-design.md): R3 now centres the camera on the active Sim
(its own event; it still has no part in the orbit), so "unused" below is the 2026-12-09 state.

## Intent
The pad is a pointer controller (left stick moves the pointer, A and X click). The camera had three different gestures
on the right stick (pan; R3 held: tilt) plus L/R and ZL/ZR, while the D-pad only sent one scroll notch per press and did
nothing over the world. The owner's idea, adopted: the right stick orbits the camera (yaw and tilt, no chord) and the
D-pad takes over the old right-stick job, panning the camera, without losing list scrolling.

## What changes (Handheld and Docked, Joy-Con or Pro Controller)
| Input | Before | After |
|---|---|---|
| Right stick X | camera pan, X axis | camera yaw (orbit), pushed right turns the same way as R |
| Right stick Y | camera pan, Y axis; with R3 held: tilt | camera tilt (pitch), same sign the R3 chord had, no chord |
| R3 | tilt modifier | unused (free for a later function) |
| D-pad, held | one scroll notch per press, nothing over the world | camera pan while held, 8 directions; the press still sends its scroll notch |
| L / R | yaw | no longer yaw: one floor down / up (see the buttons design) |
| ZL / ZR | zoom | unchanged |
Camera pan directions keep the meaning the right stick had: Up moves the camera like stick up did, Right like stick
right did. The squared stick response and the dead zone are unchanged.

## Acceptance criteria
1. Right stick X gives `radians = x * PAD_CAMERA_TURN_RATE * dt` (x after the dead zone and the squared response); right
   stick Y gives `pitch = y * PAD_CAMERA_TILT_RATE * dt` with the sign the R3 chord had (stick up = negative pitch). The
   stick adds no `dx`/`dy`. R3 changes nothing. (L/R first added to the stick yaw in the same `PAD_EVENT_CAMERA`; they
   no longer do, see the buttons design.)
2. While a D-pad direction is held the mapper emits one `PAD_EVENT_DPAD_PAN` per frame with `dx`, `dy`, and the pointer
   position `x`, `y`. Up = `dy > 0`, Down = `dy < 0`, Left = `dx > 0`, Right = `dx < 0`. Two non-opposite directions give a
   diagonal whose length equals one direction's (components times 1/sqrt 2). Opposite directions cancel (Up+Down,
   Left+Right) and emit nothing.
3. The pan speed is `PAD_DPAD_PAN_RATE` camera units per second times a hold-time ramp: 1 at the start, rising
   linearly to `PAD_ACCEL_MAX_MULTIPLIER` over `PAD_ACCEL_RAMP_MS`, scaled by the acceleration preference like the pointer
   (preference 0 = no ramp). Releasing every direction, a cancelled input (Up+Down alone), a mode change, a profile change
   or `pad_mapper_release` restart the ramp; rolling the thumb from one direction to another without letting go keeps it.
   `dt` is clamped to 50 ms like every other tick.
4. The D-pad press still emits exactly one `PAD_EVENT_SCROLL` with the existing 150 ms debounce (rows P29 to P31 keep
   their tests).
5. The recogniser ignores a pan while a modal overlay blocks input or a finger is down (as it does for the scroll). It
   drops the pan when the pointer is over a list, meaning anything a finger drag scrolls or the D-pad scrolls natively
   (`TOUCH_KIND_LIST_MASK` = `TOUCH_KIND_SCROLL_LIST`, `TOUCH_KIND_NATIVE_SCROLL`, `TOUCH_KIND_CATALOG_BIT`): there the D-pad
   keeps scrolling. The rule is "the D-pad pans where a finger drag would not scroll a list": anywhere else, including
   plain UI, the camera pans and the scroll notch keeps its present effect. The pan reaches the runtime as the existing camera event
   (`TOUCH_EVENT_CAMERA`, `dx`, `dy`), so the context filter of the runtime (TOWN, LIVE, BUY, BUILD) still applies.
6. The "what is under the pointer" answer costs a round trip to the game thread (the pick waits for a marker message), so
   it is asked once per gesture: the recogniser keeps the last answer and asks again only when the pointer moved more than
   `TOUCH_PAN_GATE_MOVE` (0.02 of the screen) or the pan events stopped for more than `TOUCH_PAN_GATE_GAP_MS` (100 ms).
7. The D-pad pan does not warp the pointer; the right stick still does (as before it was a camera input).

## Edge cases covered by tests
Dead zone and squared response on the new axes; stick diagonal (yaw and tilt in one event); R3 alone;
opposite directions; three directions held (the opposite pair cancels, the third pans); first frame (no `dt`); time going
backwards; ramp reset after release and kept when the direction changes; preference 0; pan over a drag-scroll list, a
native list, the catalog, plain UI (also with the draggable and pan-background bits) and the world; blocked and
finger-down recogniser; cache hit, moved pointer, onto and off a list, and gap. A mutation run (outputs of the work, not
versioned) breaking each of eight behaviours one at a time made the host checks fail every time.

## Out of scope
Touch gestures (unchanged), key remapping in the INI, gyro, a function for R3 (given on 2026-12-10, see the speed and centre
design), in-game help text (the Java port had none for these controls), measuring or tuning the speeds on the console.

## Deviations from the Java port (`docs/sot/switch-java-port-map.md`)
Rows P15 to P19 and P29 to P31 describe `GamepadLayer.java`, whose right stick pans and whose D-pad only scrolls. This
mapping is an owner decision (2026-12-09) and a deliberate DEVIATION; the map and `pad_mapper.h` say so.
