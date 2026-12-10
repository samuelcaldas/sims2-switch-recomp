# Switch controller buttons (Plus opens Options, Minus pauses, L/R change floors) — design

Status: **approved** by the owner on 2026-12-09. Plus and Minus: "vamos alterar + e - para opcoes e pause, na ordem que
fizer mais sentido" (the order is the builder's call, reasoned below). L/R: the owner asked "é possivel usar l/r para girar
objeto e alterar o andar da casa que eu estou vendo? ou voce tem sugestao melhor?"; floors are possible now, rotating an
object is not (see Deferred), so L/R change floors and the rotation waits for the object tool. Status of the
implementation: **implemented, host-tested** (`pad_mapper`, `touch_recognizer_multi`, `input_bridge`, `handheld_pad`
probes); **console and emulator behaviour UNVERIFIED**. Plan:
[2026-12-09-switch-controller-buttons.md](../plans/2026-12-09-switch-controller-buttons.md). Amends the approved
[camera design](2026-12-09-switch-controller-camera-design.md), whose "L / R unchanged" row no longer holds. Amended on
2026-12-10 by the [speed and centre design](2026-12-10-switch-controller-speed-center-design.md): Y now cycles the game speed
and R3 centres the camera, so every "Y is free" and "R3 stays free" below is the 2026-12-09 state.

## Intent
Before this change Plus and Minus raised "settings" and "help" events that nothing handled on the Switch (the input session
is built without UI callbacks, so they were dropped), Y paused, and L/R turned the camera in the same way as the right
stick X now does. The owner wants Plus and Minus to do something useful: open the game's Options and pause. L/R duplicate
the right stick, so they take a job the pad had no button for: changing the floor that is on screen.

## What changes (Handheld and Docked, Joy-Con or Pro Controller)
| Input | Before | After |
|---|---|---|
| Plus | "settings" event, dropped | opens the game's Options panel; pressed again while Options is open it closes it like B |
| Minus | "help" event, dropped | pause: taps the key P |
| Y | pause (key P) | free |
| L | camera yaw, one way | one floor down (PageDown) in Live, Buy and Build |
| R | camera yaw, the other way | one floor up (PageUp) in Live, Buy and Build |
| everything else | | unchanged (left stick, A, X, B, L3, right stick, ZL/ZR, D-pad) |

Order: Plus is the menu button on the Switch and `Start` opened the settings in the Java port, so Plus takes Options (the
game's Options panel holds the port's own settings, `tools/build_overlay.py`); Minus takes the pause. Y goes free; R3 stays
free.

## How the game is driven
* Options: the key F5. `TouchLayer.java:266` says "F5 only opens Options; return with the original world-mode shortcut",
  and the return shortcuts are the ones `touch_recognizer_back` already sends (F1 Live, F2 Buy, F3 Build, Escape in Town).
  Evidence: INFERRED. The Java comment is the only source in this repository (nothing in it sends F5), and a web search
  reported EA's Legacy Collection control guide as listing F5 for the Options panel (the page itself was not opened, its fetch
  timed out). No emulator or console run has pressed F5; the console is the test.
* Pause: the key P (0x50), as Y sent it (`GamepadLayer.java:54`).
* Floors: PageUp (0x21) goes up a floor, PageDown (0x22) goes down: the keys the three-finger floor swipe sends
  (`TouchLayer.java:801`, `touch_chord.c`), which the swipe allows in Live, Buy and Build only.

## Acceptance criteria
1. Pressing Plus (rising edge only) emits one `PAD_EVENT_OPTIONS`; holding it repeats nothing; releasing and pressing again
   emits another. `PAD_EVENT_SETTINGS_REQUESTED`, `PAD_EVENT_HELP_NOTICE` and the `bridge_ui` callbacks `settings_requested`
   and `help_notice` no longer exist (nothing raised or handled them on the Switch).
2. Pressing Minus (rising edge only) emits one `PAD_EVENT_KEY` with `vk = PAD_VK_PAUSE_KEY` (0x50). Pressing Y emits nothing.
3. Pressing L (rising edge only) emits one `PAD_EVENT_FLOOR` with `amount = -1`, pressing R one with `amount = +1`;
   holding either repeats nothing. L and R add nothing to the camera yaw and, alone, no longer emit a pointer warp. The
   right stick yaw and tilt, ZL/ZR zoom and everything else of the camera design are unchanged.
4. `touch_recognizer_controller_options`: while the recogniser is blocked or a finger is down it does nothing. When the
   context is exactly one world mode (Town, Live, Buy or Build, no other flag) it taps F5. When Options is open (the
   Options flag set, the modal and text-focus flags clear) it does what `touch_recognizer_back` does. In any other
   context (modal dialog, text focus, Create-a-Sim, chooser, loading, lot info) it does nothing.
5. `touch_recognizer_controller_floor(direction)`: while blocked or a finger is down it does nothing. When the context is
   exactly Live, Buy or Build it taps PageUp for `direction > 0` and PageDown for `direction < 0`. In any other context,
   Town included, it does nothing (the right stick yaws everywhere).
6. `touch_recognizer_controller_key` (the pause) does nothing while a text field has focus, in addition to the blocked
   check the Java port has: a pause pressed while a Sim is being named must not type a "p".
7. Key taps last as long as every other key tap (`TOUCH_KEY_RELEASE_MS`, 90 ms).

## Edge cases covered by tests
Hold without repeat; release and press again; L and R in the same frame (two events: the game gets PageDown and PageUp in the
same instant and applies them in order);
Plus and Minus in the same frame; floors and options in every context flag (Town, Live, Buy, Build, each with a modal,
text focus, Options, chooser, loading, lot info and Create-a-Sim), blocked, finger down; Options closed with the remembered
mode when the context lost it; pause with text focus.

## Deferred: rotating the object being placed
The Java port rotates the object preview with L1/R1 when one is active (`GamepadLayer.java:57-59`, row X7). That needs the
object tool, which the Switch port does not have (rows S27 and X1 are NOT PORTED): a tap on the world while the object
tool is selected is not treated as a click (`tap_qualifies`, `object_world`) and a drag does nothing, so a catalog item
cannot be dropped with the pad today (read from the code, VERIFIED-SRC; not tested on a console). The runtime already
exports `s2_touch_object_preview` and `s2_touch_rotate_object`. When the object tool is ported, L/R rotate the preview
while one is active and change floors otherwise, as in the Java port.

## Deviations from the Java port (`docs/sot/switch-java-port-map.md`)
Rows P21 to P27 (Y pause, Plus settings, Minus help), P18 (L/R yaw) and X7 (L1/R1 rotate the preview) describe
`GamepadLayer.java`. This mapping is an owner decision (2026-12-09) and a deliberate DEVIATION; the map and
`pad_mapper.h` say so.

## Out of scope
A function for Y and R3 (given on 2026-12-10, see the speed and centre design), help text on screen, the object tool,
touch gestures, measuring anything on the console.
