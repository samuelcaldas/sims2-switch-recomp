# Switch controller: Y changes the game speed, R3 centres the camera — design

Status: **approved** by the owner on 2026-12-10. The owner asked "qual a melhor funcionalidade para o Y?"; the builder
recommended the game speed for Y and, as a second pick, centring the camera on the active Sim for R3; the owner answered "y
deve controlar speed e r3 deve centralizar a camera". Status of the implementation: **implemented and host-tested** on
2026-12-10 (the three host checks pass); console and emulator behaviour stay **UNVERIFIED** (the emulator never presses a
button), and the keys are INFERRED. Plan:
[2026-12-10-switch-controller-speed-center.md](../plans/2026-12-10-switch-controller-speed-center.md). Fills the two buttons the
approved [buttons design](2026-12-09-switch-controller-buttons-design.md) left free (Y and R3).

## Intent
After the buttons change Y and R3 had no job. Two things a pad player needs most often are still behind the pointer: the
game speed (small buttons in a corner of the screen) and getting the camera back to the active Sim after orbiting and
panning away (there is no button for it). Y takes the speed, R3 takes the camera centring.

## What changes (Handheld and Docked, Joy-Con or Pro Controller)
| Input | Before | After |
|---|---|---|
| Y | free | cycles the game speed Normal → Fast → Ultra → Normal (keys 1, 2, 3), in Live only |
| R3 (right stick click) | free | centres the camera on the active Sim (key Enter), in Live only |
| everything else | | unchanged (Plus Options, Minus pause, L/R floors, sticks, A, X, B, L3, ZL/ZR, D-pad) |

## How the game is driven
* Speed: the keys 1, 2 and 3 (virtual keys 0x31 to 0x33) set Regular, Fast and Ultra. Centring: Enter (0x0D). Evidence:
  INFERRED. A web search summarised EA's Legacy Collection control guide as listing P or ~ for pause, 1/2/3 for the speeds,
  Page Up/Down for the floors (the keys the port already sends and the console has not yet confirmed) and Enter for "centres
  the camera on the active Sim"; the page itself was not opened, and the summary warned that the EA pages sometimes mix in
  The Sims 1 content. No emulator or console run has pressed 1, 2, 3 or Enter; the console is the test.
* The pad cannot ask the game for its current speed. The Java port found it only when a finger touched the game's time
  widget (`TouchLayer.java:716`, bits 11 and 12 of the touched widget's kind; row L10, the overlay is not ported). So the
  cycle is the recogniser's own count of the speed the pad set last (`controller_speed`: 0 Normal, 1 Fast, 2 Ultra, 0 at start).
  A press advances the count and taps the key of the new speed. The count advances only when the key was actually sent.
  If the player also clicks the game's speed buttons, one press may repeat or skip a speed (harmless).
* The count returns to Normal when the recogniser's tick sees the neighbourhood (Town) or Create-a-Sim: the cycle restarts when
  the player leaves a lot. INFERRED that a lot starts at Normal speed; if the game keeps the speed across lots the first
  press after a visit sets Fast, which is still a visible change.
* The pause (Minus, key P) is not tracked. A speed key pressed while paused is assumed to resume the game at that speed
  (INFERRED).
* Both work only when the game context is exactly Live (no other flag). Speed keys have no known meaning in Buy and Build,
  Town has no Sim to centre on, and Enter confirms the default button of a dialog, so the exact-context test keeps both out of
  every dialog, text field, Options panel, Create-a-Sim screen, chooser and loading screen.

## Acceptance criteria
1. Pressing Y (rising edge only) emits one `PAD_EVENT_SPEED`; pressing R3 (rising edge only) emits one `PAD_EVENT_CENTER`.
   Neither repeats while held, both fire again after release and a new press, and Y and R3 in the same frame give both events.
   Neither adds a key, a pointer warp or a camera event of its own; the right stick orbit, L3 slow pointer and everything
   else of the camera and buttons designs are unchanged, also with R3 held.
2. `touch_recognizer_controller_speed`: while the recogniser is blocked or a finger is down it does nothing and the count does
   not advance. When the context is exactly Live it advances the count (Normal → Fast → Ultra → Normal) and taps the key of
   the new speed: starting from a fresh recogniser the calls send 0x32, 0x33, 0x31, 0x32. In any other context (Town, Buy,
   Build, or Live with a modal, text focus, Options, chooser, loading, lot info or Create-a-Sim flag, or no mode at all) it
   sends nothing and the count does not advance. When the tick sees the context with the Town or Create-a-Sim flag the count
   goes back to Normal, so the next call after the player returns to a lot sends 0x32; Options or a dialog over Live do not
   reset it.
3. `touch_recognizer_controller_center`: while blocked or a finger is down it does nothing. When the context is exactly Live it
   taps Enter (0x0D); in any other context it does nothing.
4. `input_bridge` routes `PAD_EVENT_SPEED` and `PAD_EVENT_CENTER` to those two functions; with no recogniser attached it drops
   them without a crash.
5. End to end (the `handheld_pad` probe, Handheld frames with no finger on the screen): Y in Live reaches the runtime port as
   key 0x32 down and, 90 ms later, up; the next press sends 0x33; R3 in Live sends 0x0D; Y and R3 held for 160 ms send one key
   each; in Town, with a dialog up and with a text field in focus neither sends anything.
6. Key taps last as long as every other key tap (`TOUCH_KEY_RELEASE_MS`, 90 ms).

## Edge cases covered by tests
Hold without repeat; release and press again; Y and R3 in one frame; two Y presses closer than 90 ms (two keys in the table, the
count follows the last); every context flag over Live and over Buy, Build and Town; blocked; a finger down; the reset on Town
and on Create-a-Sim and none on Options or a dialog; R3 pressed while the right stick orbits (the orbit continues, one centre
event); R3 pressed with L3 held.

## Out of scope
Reading the game's real speed; speed keys in Buy and Build; the wall modes (Home and End in the same guide); locking the camera
to a Sim (right-click on the portrait); help text on screen; the object tool; measuring anything on the console. What the
console run must answer: whether 1, 2, 3 and Enter are accepted, whether a lot starts at Normal, whether a speed key resumes a
paused game.

## Deviations from the Java port (`docs/sot/switch-java-port-map.md`)
`GamepadLayer.java` used Y for the pause key and R3 as a tilt modifier. Y as speed and R3 as centring have no Java counterpart:
owner decisions of 2026-12-10, recorded in rows P24, P17, P45 and P46.
