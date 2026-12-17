# Plan: the game's original mouse cursors on the Switch, hidden while touching

## Context

The Switch port shows no mouse pointer even though pointer input works (stick, mouse, A/X clicks reach the game). The original PC game already supports a mouse natively; the Switch host just never gives it a cursor to show. The goal: show the game's own cursors (arrow, finger, tool cursors, hourglass) and hide them while the player uses the touch screen. Statuses stay EMULATOR-ONLY/UNVERIFIED until the owner confirms on the console.

## What the research settled (read from the lifted code and the host, no run)

**The everyday cursors are Windows OS cursors, not in-engine sprites** (VERIFIED, lifted code):
- `sub_A073FFAE` registers about 60 cursors by id (1 arrow, 0xF hourglass, 3 edit, 0x12 finger, 0x15-0x1F tools, 0x20-0x27 scroll arrows, bulldoze, roof_cursor 0x3D ...) from the resource directories bound to the string `Cursors/`. A boolean option "Cursor" (default true) picks the file suffix `_8` (8 bpp) over `_1`.
- `sub_A09D04F2` (cRZCursor loader) calls `LoadCursorFromFileA(real path)` (IAT `0xA0D9A4CC`, call site `A09D0559`) and keeps the handle at `[+0x38]`. `SetCurrentById` (`sub_A09D0AC4`) then `Activate` -> `SetCursor(handle)` (`A09D0A9F`). The software-bitmap fallback (`LoadImageA` + `GetIconInfo` + `GetDIBits`) is dead code: the flag is always true (`sub_A0144910` is `mov al,1; ret`).
- So the invisible pointer is just the stubs: `android/host/user32.c:1190` (`SetCursor` returns a constant), `:1207` (`LoadCursorA`), `:1555-1560` (`LoadImageA`, `CreateCursor`, `LoadCursorFromFileA`, `CreateIconIndirect`, `DestroyCursor`), `:1183` (`ShowCursor` only counts), `:1568` (`GetCursorInfo` always "showing").
- The "game draws `cursor_paint.tex` in-engine" claim (`docs/sot/native-mouse-cursor.md` §1.1/§2.2, antigravity) is wrong for The Sims 2: `Sims2EP9.exe` has no `cursor_paint` or `Textures.vfs`, `HUD_CURSOR` only ORs a diagnostic tag (`android/host/hud.c`, read by `script.c:167` and `android_main.c:921`). The D3D hardware cursor methods are no-ops (`d3d9_device.c:449-451`, vtable offsets 0x28/0x2C/0x30) and no call to them was found (INFERRED unused).
- Other producers: `cTSCursorDynamicW32` builds a 32x32 1 bpp cursor with `CreateDIBSection` + `CreateIconIndirect` + `SetCursor` (`A0683FFF`, redrawn by `sub_A0684020`; use not traced); `cRZCursorResource::Read` (`A09C4AF0`) feeds `CreateCursor` (`A09C4F67`, use unverified).
- The game ships 123 `.cur` and 1 `.ani` (`Hourglass_8.ani`) under `*/TSData/Res/UI/Cursors/`: mostly 32x32, 69 are 1 bpp, 54 are 8 bpp; only `edit.cur` has "invert the screen" pixels.

**Existing pieces to reuse** (VERIFIED):
- Reading a file from the game zip: `void_path_to_host` (`android/host/files.c:437`) then `s2_read_file` (`android/host/zip_files.c:184-198`), as in `d3dx9.c:1035-1046`; do it in the `LoadCursorFromFileA` export on the game thread (the host marks the call blocking).
- Cursor position in input space: `void_input_cursor` / `void_input_screen_size` (`android/host/input.c:45-72`, leaf mutex, already called from the pump and game threads), so the render thread may call them.
- Draw point: `gl_present` in `android/render/s2r_gles.c` (about 2448-2580), after `switch_frame_stats_capture` (2544-2546) and before the swap; `s2r_fit` gives the window rectangle `x,y,w,h`; `shader_present` (2321-2376) is the pattern for program/VAO/state-cache handling (`G.cur_program`, `G.sampler_unit`, `G.raster_valid = 0`).
- Input policy hook: `input_session_update` (`switch/host/input_session.c:30-42`) and `input_session_update_desktop` (`:44-47`, the returned source mask is currently dropped by `desktop_feed.c:20`).
- Android mirror: `GamepadLayer.java` draws its own ring pointer, starts hidden, shows on pad movement; `GameActivity.dispatchTouchEvent` hides it on every touch (`GameActivity.java:1389`).

**Corrections to the existing plan `docs/superpowers/plans/2026-12-06-switch-original-cursors.md`** (to be applied in the first commit): the overlay is drawn inside `s2r_gles.c` under `VOID_PLATFORM_IS_SWITCH` with a weak data hook (a weak draw hook outside the file cannot update the cache `G`); the window GL origin is bottom-left so the quad needs a Y flip (`y_gl = y + h - (cy - hot_y)*h/game_h - img_h*scale`); use texture unit 24 (unit 31 is the upload scratch cache); draw after the frame-stats hook; D3D vtable offsets are 0x28/0x2C/0x30; the `LoadImageA`/`GetIconInfo` path is dead code so it moves to a later optional task.

## Approach (recommended)

Implement the cursor APIs the game really calls, keep the images in a pure registry, decide visibility in `input_session`, draw one textured quad in `gl_present`.

### Task 1: Discovery log (first, cheap)
Switch-only `void_log` of the first 64 calls of `LoadCursorFromFileA` (path, result), `SetCursor` (handle), `ShowCursor`, `CreateCursor`, `CreateIconIndirect`, `LoadImageA`, and of the three D3D cursor methods. Run it in the emulator (`emulator` queue job, `log=true`, owner's zip). Confirms: file name/suffix order, that paths resolve from the zip, which cursors the game sets at start, and whether `cTSCursorDynamicW32`/`CreateCursor` fire at all. Folds into the next NRO so the console run reports it too.

### Task 2: `.cur`/`.ani` decoder (pure)
`switch/host/cursor_image.{c,h}` + `switch/tests/cursor_image_check.c`, host test first (RED then GREEN) with tiny synthetic byte arrays built in the test (never game files). Output RGBA32, hotspot, frames. Handles 1 bpp and 8 bpp with AND/XOR masks; XOR-on-AND pixels ("invert", only `edit.cur`) drawn as white with a black outline; `.ani` as RIFF `ACON` (`anih`, `rate` in 1/60 s, `seq`). Failure cases tested: truncated header, zero frames, hotspot outside image, oversize.

### Task 3: Registry and the user32 links
`switch/host/cursor_registry.{c,h}` (pure, mutex-free API; the caller serialises): handle -> image/frames/hotspot, a version counter, current handle, previous handle, `ShowCursor` counter, built-in arrow for `LoadCursorA(NULL, IDC_*)` (own art, nothing from the game). In `android/host/user32.c`, behind `VOID_PLATFORM_IS_SWITCH`: `LoadCursorFromFileA` reads and decodes; `SetCursor` returns the previous handle and sets the current one; `ShowCursor` keeps its count; `DestroyCursor` frees; `GetCursorInfo` reports `CURSOR_SHOWING` from the real state. Later optional (only if Task 1 shows they fire): `CreateIconIndirect`/`GetIconInfo`/`CreateCursor` using the existing GDI bitmap layer (`android/host/system.c:401-600`).

### Task 4: Visibility policy
`switch/host/cursor_visibility.{c,h}` (pure) fed by `input_session` every 8 ms tick: a finger on the screen hides; left stick outside the dead zone, a rising A/X edge, or the mouse source bit shows; the keyboard changes nothing; starts hidden. Do not use `pointer_intent` or `PAD_EVENT_POINTER_WARP` (touch also raises the first; the second also fires for the right stick and triggers). `desktop_feed` returns the mask instead of dropping it. Published as a `static _Atomic bool` beside `pump_running` in `switch/host/game_input.c` with an accessor in `game_input.h` (the renderer references it weakly, since `game_input.c` links only with `VOID_SWITCH_M3_GAME_INPUT`). Final visibility = game wants it (`SetCursor` handle non-null and `ShowCursor >= 0`) AND last input was not touch.

### Task 5: GL overlay
In `android/render/s2r_gles.c`, under `VOID_PLATFORM_IS_SWITCH`, after `switch_frame_stats_capture`: a small own program (quad from `gl_VertexID`, premultiplied blend), VAO and texture unit 24 through `bind_unit_texture`, then restore the cached state like `shader_present`. A weak function supplies only data (visible, RGBA frame, hotspot, version); texture upload only on the render thread when the version or the `.ani` frame changes. Position in input space (`void_input_cursor`, `void_input_screen_size`) mapped through the `s2r_fit` rectangle with the Y flip; size = native cursor size times a scale of window height / 720 (so 1.0 handheld, 1.5 at 1080p docked; my call, nearest sampling at integer scales). `[debug] cursor_test = true` draws one fixed cursor so the emulator screenshot proves the GL path without the game.

### Task 6: Close
Update `docs/sot/switch.md`, the claims matrix (UNVERIFIED), correct `docs/sot/native-mouse-cursor.md` §1.1/§2.2 (coordinate with antigravity, who holds it uncommitted; it must say OS cursor), update the older cursor plan as above; `check_all`, `build_runtime link`, kit; copy to the SD only with the owner's explicit OK per build (NRO-only, delete-then-copy needs the OK each time).

## Critical files
`android/host/user32.c`, `android/render/s2r_gles.c`, `switch/host/{cursor_image,cursor_registry,cursor_visibility}.{c,h}` (new), `switch/host/input_session.{c,h}`, `switch/host/desktop_feed.c`, `switch/host/game_input.{c,h}`, `switch/Makefile`, `tools/check_switch_host_layer.py`, `switch/tests/*_check.c` (new), `docs/sot/*`. Every `android/**` change guarded by `VOID_PLATFORM_IS_SWITCH`; `check_switch_m3_identity.py` must stay SAME.

## Verification
1. RED then GREEN host checks: `python3 tools/check_switch_host_layer.py` (cursor_image, cursor_registry, cursor_visibility probes), including touch-hides / pad-shows / mouse-shows / keyboard-ignored and the decoder failure cases.
2. `python3 tools/check_switch_m3_identity.py` (SAME), `check_all` and `build_runtime target=link` through the test queue.
3. Emulator job with `[debug] cursor_test = true` and `log=true`: screenshot shows the cursor quad at the expected position and Y orientation (EMULATOR-ONLY); the log lists the cursor files the game loads and shows they resolve from the zip.
4. Console (owner): move the cursor with the left stick/mouse, see the original arrow; tap the screen and see it disappear; move the stick and see it return. Verdict is the owner's; until then UNVERIFIED.

## Risks
- Task 1 may show cursors set through a path not covered (D3D hardware cursor, `CreateIconIndirect`); the plan adds those tasks only then.
- GL state-cache artefacts: follow `shader_present` and check by screenshot.
- Cursor size on the TV and the `edit.cur` invert approximation are judgement calls; both are easy to tune.
