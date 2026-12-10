# Rules for porting the Android Java layer to Switch

Binding for every agent or person who rewrites Android Java code for the Nintendo Switch target.
Status of everything produced under these rules: **spike, not playable** until a gate in
`docs/sot/switch.md` says otherwise. Emulator results are **EMULATOR-ONLY**, never hardware results.

## 1. Scope

In scope for the first pass (the in-game layer, `android/app/src/org/sims2/port/`):

| Java source | Switch treatment | Destination (new, under `switch/app/`) |
|---|---|---|
| `TouchLayer.java` (gesture recogniser, 927 lines) | Rewrite as pure C state machine. Handheld: HID touch. Docked: pointer driven by analog sticks (see 3). | `touch_recognizer.[ch]`, `input_frame.h` |
| `GamepadLayer.java` | Rewrite as pure C. Reuse its stick speed, slow-modifier and button mapping as documented defaults. | `pad_mapper.[ch]` |
| `StylusInput.java` | **Drop** (no stylus on Switch). Record the removal in the port ledger. | none |
| `WorldTargetMenu.java` | Rewrite as a native overlay model (layout and hit-testing in pure C, drawing through the game's GLES context later). | `target_menu.[ch]` |
| `CheatCommands.java` | Rewrite the command model in pure C; text entry through the native Switch keyboard (`swkbd`). | `cheat_commands.[ch]` |
| `GamePreferences.java`, `ExtenderSettings.java` | Rewrite as C settings backed by the existing `sims2_settings.c` format; files on `sdmc:`. One profile per mode (handheld, docked). | `preferences.[ch]` |
| `NeighborhoodRecovery.java` | Rewrite as C on top of the existing backup logic. | `neighborhood_recovery.[ch]` |
| `GameActivity.java`, `NativeLibrary.java`, `SessionLog.java`, `GameAssets.java`, `TextureCache.java` | Replace by the Switch entry (`switch/src/main.c` and the host glue); no Activity concept. Log through section 5. | `switch/src/`, `switch/app/session_log.[ch]` |
| `ExtenderAssets.java`, `CastawayActivity.java`, `launcher/PortOptions.java` | Out of scope for v1 (TS2 Extender and Castaway are excluded; launcher is a separate effort). | none |

Out of scope here: `android/launcher/**` (the launcher has its own design,
`docs/superpowers/specs/2026-12-03-switch-launcher-design.md`), the Vulkan renderer, audio, and any
change to Android behaviour.

## 2. Hard rules

1. **Android must not change.** Do not edit any file under `android/` unless a task explicitly
   allows it; if it does, the preprocessed or built Android output must be byte-identical before and
   after, and the task must show that comparison. New Switch code lives under `switch/`.
2. **No JNI, no Java, no Android headers** in Switch code. JNI entry points in
   `android/host/android_main.c` are the *contract to reproduce* (names and semantics), not code to
   copy: map each one to a plain C function and list the mapping in `docs/sot/switch-java-port-map.md`.
3. **Pure core, thin seam.** Logic (gesture recognition, mapping, layout, parsing) is pure C with no
   libnx include and no globals, driven by explicit input frames and an injected clock, so it runs in
   host tests. Everything that touches libnx (HID, swkbd, fs, applet) sits behind a small interface
   in one adapter file per service, in the style of `switch/platform/svc_port.h`.
4. **Behaviour parity first.** For each ported class, extract the thresholds, timings and state
   transitions from the Java (constants, `if` ladders), write them into a characterization table in
   the port map, and give the C version host tests that pin each row. Where Switch needs a different
   behaviour, say so in the table, with the reason.
5. **Test first.** Write the failing host check (RED), then implement (GREEN); record both excerpts
   in the task report. Host checks live in `tools/check_switch_*.py` with C probes under
   `android/tools/` only if the existing convention requires it, otherwise under `switch/tests/`.
   Cover 0, 1 and many (touch points, menu entries, profiles), boundaries, empty input, and
   overflow. A check that cannot fail is not a check.
6. **Fail fast and loud.** Validate at the boundary; specific error codes through return values with
   an explicit enum (C has no exceptions); never swallow a failure; log context and inputs through
   the debug channel (section 5) before returning an error.
7. **Code style** (CLAUDE.md): functions of at most 15 lines, one level of indentation where
   practical, no `else` after a return, no abbreviations, `snake_case`, `UPPER_CASE` constants,
   modules under 200 lines, one responsibility per file, selectors and magic numbers in named
   constants or a config header.
8. **Secrets and private data.** Never commit keys, firmware, `.nro`, game data, EXE/DLL or generated
   sources. Never read or print key file contents. Game data and the EXE are read at runtime from
   the SD card path inside the emulator; nothing is baked into the NRO.
9. **Publication allowlist.** Every new tracked path must pass `git check-ignore -v <path>`; extend
   `.gitignore` only with an explicit allowlist line and say so in the commit. Never `git add -f`.
10. **Honesty.** Mark each statement VERIFIED (ran or read the source), INFERRED, or UNVERIFIED. A gate
    that was not run is NOT RUN and never a pass. Do not claim gameplay, performance, hardware or
    compatibility results.

## 2a. Language (owner decision, 2026-12-04)

Switch code is written in **C** (`-std=gnu11`), matching `android/host`, `android/render` and the
generated code. C++ is not used for the port's own logic; it appears only where a third-party
dependency requires it (as in the Android build's `glslang` and texture converter). Object-style
design (SOLID, small interfaces, dependency injection) is expressed with structs and function-pointer
tables, as in `switch/platform/svc_port.h`. Revisit only on a new owner decision.

## 3. Switch input model (owner decisions)

- Handheld: the built-in touch screen is the primary pointer; Joy-Con buttons map as in
  `GamepadLayer`.
- Docked: no touch; a software pointer driven by the left analog stick with acceleration and a slow
  modifier (L3 in the Android mapping), right stick orbits the camera (X turns, Y tilts), the held D-pad pans it (over a
  list the D-pad scrolls instead), ZL/ZR zoom (owner decision 2026-12-09,
  [spec](../superpowers/specs/2026-12-09-switch-controller-camera-design.md)); Plus opens the game's Options (closes them
  when open), Minus pauses, L/R change the floor (owner decision 2026-12-09,
  [spec](../superpowers/specs/2026-12-09-switch-controller-buttons-design.md)); Y cycles the game speed and R3 centres the
  camera on the active Sim, both in a lot only (owner decision 2026-12-10,
  [spec](../superpowers/specs/2026-12-10-switch-controller-speed-center-design.md)). **No gyro.**
- One saved profile per mode, switched on the applet operation-mode change.
- Text entry uses the **native Switch keyboard** (`swkbd` library applet). Whether `swkbd` works in
  title takeover and in the pinned headless emulator is UNVERIFIED until a probe NRO shows it; until
  then the scripted text path in section 5 is the only tested route.
- The recogniser's input is an `input_frame` (timestamp, up to 10 touch points, button mask, stick
  vectors, mode); the same frames feed host tests and the scripted emulator tests.

## 4. Deliverables per ported component

1. Source and header under `switch/app/` with the interface documented in the header (purpose,
   parameters, return, failure).
2. Rows in `docs/sot/switch-java-port-map.md`: Java member, Android JNI entry (if any), C function,
   parity rows or the stated deviation, test names.
3. Host tests wired into `tools/check_switch_all.py` and passing; Android identity checks
   (`check_platform_guards.py`, `check_platform_header.py`) still passing.
4. One atomic commit per component, message ending after a blank line with the Co-Authored-By and
   Claude-Session trailers required by the repository.

## 5. Debugging without adb

adb, logcat, `run-as`, `screencap` and tombstones do not exist for Switch. Use only:

- `svcOutputDebugString` lines (the channel the emulator runner already reads), formatted
  `SIMS2_SWITCH_<TAG> key=value ...`; milestones and errors share this channel.
- A log file on `sdmc:` under `switch/sims2/` for longer traces, read back by the runner through an
  explicit output mount (never through keys or game-data mounts).
- Scripted, frame-indexed input (`input.txt`: frame number, touch/button/stick/text events) so
  emulator runs are deterministic.
- Fault dumps (registers, guest address) printed through the same channel.
Screenshots and a GDB stub are UNVERIFIED for the pinned Ryujinx until probed; do not rely on them.

## 6. Stop conditions

Stop and report (do not guess) when: a Java behaviour cannot be reproduced without changing the
Android code; a libnx call or `swkbd` behaviour needed is unverified and blocks the next step; a
test cannot be written to fail; or any rule above conflicts with a task. Report what was tried and
what evidence exists.
