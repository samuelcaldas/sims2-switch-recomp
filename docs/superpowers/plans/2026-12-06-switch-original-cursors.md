# Switch original mouse cursors Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Show the game's own cursors on the Switch (they work but are invisible today) and hide the cursor while the player uses the touch screen.

**Architecture:** The host keeps the cursor images the game loads (decoded `.cur`/`.ani`), a pure visibility policy fed by `input_session` says when to show them, and a Switch-only overlay drawn in `gl_present` just before the buffer swap. Nothing from the game is embedded in the repository: the cursors are read from the owner's game data at run time.

**Tech Stack:** C (host layer, pure modules with host checks), OpenGL ES 3 overlay in `android/render/s2r_gles.c` behind `VOID_PLATFORM_IS_SWITCH`.

**Spec:** none yet. This plan came from an owner request of 2026-12-06 ("use the original pointers and make them disappear when touching the screen"); the facts below were read from the source and from the game archive in memory (nothing extracted). Every status is EMULATOR-ONLY or UNVERIFIED until the owner sees it on the console.

## Facts (read on 2026-12-06)

- Cause of the invisible pointer (VERIFIED-SRC): all cursor APIs are stubs. `android/host/user32.c:1190-1208` (`SetCursor` returns a constant, `LoadCursorA` an opaque handle), `:1553-1560` (`LoadImageA`, `CreateCursor`, `LoadCursorFromFileA`, `CreateIconIndirect` return new handles without an image, `GetIconInfo` returns zeroed bitmaps), `android/host/d3d9_device.c:449-451` (`SetCursorProperties`, `SetCursorPosition`, `ShowCursor` do nothing). No code stores or draws a cursor image and the renderer has no overlay layer.
- What the game uses (VERIFIED-DATA): the exe imports `LoadCursorA`, `LoadCursorFromFileA`, `LoadImageA`, `CreateCursor`, `CreateIconIndirect`, `GetIconInfo`, `SetCursor`, `DestroyCursor`, `ShowCursor`, `GetCursorInfo` and the gdi32 `GetObjectA`, `GetDIBits`, `SetDIBits`, `CreateDIBSection`. The archive holds 123 `.cur` and 1 `.ani` under `*/TSData/Res/UI/Cursors/`: mostly 32x32 with the hotspot in the header, 69 monochrome (1 bpp) and 54 at 8 bpp; only `edit.cur` has "invert the screen" pixels; `Hourglass_8.ani` is the only animated one.
- A GDI bitmap layer for cursor round trips already exists (`android/host/system.c:401-560`); the missing link is `GetIconInfo` / `CreateIconIndirect`.
- INFERRED, to confirm in Task 1: the game loads the `.cur`, reads the bitmap with `GetIconInfo`, composes a variant and creates the final cursor with `CreateIconIndirect`.
- Draw point (VERIFIED-SRC): `gl_present` in `android/render/s2r_gles.c:2448-2560`, after the blit/`shader_present` and before `eglSwapBuffers`; its `x,y,w,h` rectangle maps game pixels to the window. `shader_present` (`:2321-2376`) is the model for touching GL state without breaking the state cache.
- Touch must not drive the visibility (VERIFIED-SRC): a touch also raises `pointer_intent` through `TOUCH_EVENT_MOUSE_MOVE` in `switch/host/input_bridge.c:25-33`, so the decision has to come from `input_session`, which sees fingers, mouse and sticks.

## Global Constraints

- Never commit game data (cursors, archives) or keys; the images come from the mounted game at run time.
- Every change under `android/**` is guarded by `VOID_PLATFORM_IS_SWITCH` (`check_switch_m3_identity.py` must stay SAME).
- Pure modules in `switch/host`, host-tested first (RED then GREEN); functions of at most 15 lines, no `else`.
- Update `docs/sot/switch.md` and the claims matrix; status stays UNVERIFIED until the owner confirms on the console.
- Copying an NRO to the SD needs the owner's explicit OK each time (see the SD-copy rules in the project memory).

## Tasks

### Task 1: Discovery log (cheap, first)

- [ ] Log the first 64 calls of the cursor APIs (path, flags, handle) and of the D3D cursor methods, Switch only, through `void_log`.
- [ ] Run an `emulator` queue job with `log=true`; read which cursors the game sets at start and whether any goes through the D3D hardware-cursor path.
- Done when: the plan's INFERRED line above is confirmed or corrected in this file, and it is known whether the D3D path must also be implemented.

### Task 2: CUR/ANI decoder (pure)

- [ ] `switch/host/cursor_image.{c,h}` and `switch/tests/cursor_image_check.c`: decode a `.cur` (1 bpp and 8 bpp, AND/XOR masks) to RGBA32 plus hotspot, and a `.ani` (RIFF `ACON`, `anih`, `rate`, `seq`) to frames.
- Monochrome pixels with AND=1 and XOR=1 are flagged "invert"; the overlay draws them in a second pass with `GL_ONE_MINUS_DST_COLOR`, or approximates them with white plus an outline.
- Tests use tiny synthetic byte arrays built in the test, never game files; cover truncated headers, a zero frame count, a hotspot outside the image and a size above the supported maximum.

### Task 3: Cursor registry and the user32 links

- [ ] Pure `cursor_registry` (handle to image, hotspot, frames, version counter), host-tested.
- [ ] `LoadCursorFromFileA` and `LoadImageA` (with `LR_LOADFROMFILE`) read the file through the host file layer (which already reads from the zip), decode and register; `CreateCursor` and `CreateIconIndirect` read the existing GDI bitmaps; `GetIconInfo` returns real bitmaps plus the hotspot; `DestroyCursor` frees.
- [ ] `SetCursor` returns the previous cursor and marks the new one active only when `ShowCursor >= 0` and the handle is not NULL; `LoadCursorA(NULL, IDC_*)` uses a built-in arrow drawn by us (nothing from the game embedded); `GetCursorInfo` keeps reflecting only what the game asked.

### Task 4: Visibility policy (pure) and its feed

- [ ] `cursor_visibility` state machine with `switch/tests/cursor_visibility_check.c`: a finger on the screen hides the cursor; mouse delta, mouse button or wheel, a stick moving the pointer, or A/X of the pad show it; it starts hidden and the first real pointer shows it; the keyboard does not show it.
- [ ] `input_session` feeds it every tick and publishes one atomic boolean the renderer reads.

### Task 5: GL overlay

- [ ] Weak hook `switch_cursor_draw` (like `switch_frame_stats_capture`) called inside `gl_present`, Switch only: own program (quad from `gl_VertexID`), premultiplied blend, texture unit 31; window position `x + cx*w/game_w - hot*scale`, scale equal to the fit scale, nearest sampling at 1:1.
- [ ] Restore the cached state like `shader_present` (`G.cur_program`, `G.sampler_unit[31]`, `G.raster_valid = 0`); upload the texture only on the render thread when the cursor version changes.
- [ ] `[debug] cursor_test` draws one fixed cursor so the GL path can be proved by an emulator screenshot without the game choosing a cursor. The size in docked mode (1080p) needs a scale rule, still to define.

### Task 6: Close

- [ ] `docs/sot/switch.md` section, claims-matrix row (UNVERIFIED), `check_all`, `build_runtime link`, kit; copy to the SD only with the owner's OK.

## Risks

- The cursor may leave through the D3D hardware-cursor methods; Task 1 decides this before any other code.
- The cached GL state in `s2r_gles.c` can produce artefacts; mitigation: follow `shader_present` exactly and check by emulator screenshot.
- Docked scale is undefined; nothing here claims anything about the console.
