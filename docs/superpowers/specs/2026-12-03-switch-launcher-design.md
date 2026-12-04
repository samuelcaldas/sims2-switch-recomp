# Nintendo Switch launcher and mode profiles — design

Status: **draft, awaiting approval**. Date: 2026-12-03.
Parent spec: `2026-12-03-nintendo-switch-port-design.md` (this is its M4/M5 front end).
Do not implement before the parent's M2 spike (guest memory) and M3 (EGL/GLES first frame) have results.

## Intent
Replace the Android Java launcher (`android/launcher`, `android/port.json`) with a pre-game screen inside
the `.nro`, and make the game aware of Switch handheld and docked modes, so a player can start, configure
and recover the game with a controller or the touchscreen and no PC.

## What the Android launcher does today (source of requirements)
Editions as cards with readiness and Play; game files from folder or ZIP (`zipmount.c`, unpack);
renderer choice (GLES, system Vulkan, Turnip, PanVK, downloadable drivers); texture conversion
(`android/texconv`, `d3d9_texcache.c`); GitHub update check; performance HUD (`hud.c`, `port.json`
`performanceHud`); 21 languages; cleanup of unused files; neighborhood backup and restore with two
generations and a clean-session guard; settings read by the game through `sims2_settings.c`
(`s2_ui_scale` 100-300, `s2_fps_limit`, `s2_render_scale`, FSR/AA/MSAA/upscaler); theme colours.

## Goals
- Start from hbmenu, validate game files on `sdmc:/switch/sims2/`, show a clear status, then Play.
- Handheld (touch, 1280x720 panel) and docked (1920x1080 output, no touch) each get their own profile,
  applied live when the operation mode changes, without restarting the game.
- Everything operable with Joy-Con/Pro Controller; touch also works in handheld.
- Reuse existing C code: `sims2_settings.c`, `zipmount.c`, backup logic, `hud.c`; no Java.
- Spec-driven and test-first; pure logic (profiles, validation, backup generations) runs on the host.

## Non-goals
- Vulkan, Turnip/PanVK, driver downloads, GitHub update checks, Castaway card (Legacy only).
- Applet mode, NSP/title install, online features, a PC-side companion app.
- Rebuilding the Android launcher's animation polish (shimmer, particles) in v1.

## Anti-goals
- Hidden state: the launcher must never leave the user unsure whether files are valid or a backup exists.
- Any change that alters Android launcher behaviour or its `port.json` contract.
- Settings that only apply after a restart when the live path exists.

## Mapping: Android feature -> Switch
| Android | Switch decision |
|---|---|
| Folder/ZIP picker, unpack | Fixed root `sdmc:/switch/sims2/`; stored-ZIP via existing `zipmount.c`; no picker. Validation (`SHA-256` of `Sims2EP9.exe`, `ijl15.dll` from `README.md`) reports missing/mismatched files by name. |
| Renderer choice | Removed. EGL/GLES (switch-mesa nouveau) only. |
| Texture conversion/cache | Skipped when the device decodes BC1-5 natively (hypothesis to verify in M3; Tegra X1 does). Otherwise reuse `s2texconv` statically linked. |
| Update check | Removed; updates ship as a new `.nro`. |
| Cleanup | Kept: lists cache/backups sizes with a confirm step. |
| Backup/restore | Kept: SD file copy, two generations, clean-session guard, same rules as Android. |
| Languages | Default from `setGetSystemLanguage`; manual override; the 21 game languages stay, launcher UI starts with en, pt-BR and the game's most-used set (open question). |
| Performance HUD | Kept, off by default, toggle in settings and a controller shortcut. |
| Theme | Reuse accent/background colours from `android/port.json` via a generated constants header. |

## Handheld vs docked
- Detect with `appletGetOperationMode()` at start and `AppletHookType_OnOperationMode` while running.
- A `mode_profile` per mode, persisted in `sdmc:/config/sims2/settings.json`:
  `render_width/height`, `render_scale`, `ui_scale`, `fps_limit`, `upscaler`, `aa/msaa`, `cpu_clock`,
  `gpu_clock`, `input_mode` (`touch` | `pointer`). Defaults: handheld 720p/30 fps cap tuned for battery,
  docked 1080p/60; real numbers come from M5 measurements, not this spec.
- On a mode change: compute the new profile, call into `s2_settings_*` (`s2_ui_scale_requested`,
  `s2_ui_resized`, `s2_game_resolution`) and recreate the EGL surface; the sim keeps running.
- Input: handheld keeps `sims2_touch.c` gestures. Docked uses `pointer` mode: right stick moves a
  cursor, ZR/ZL click, left stick pans camera, d-pad cycles speed. Docked USB mouse/keyboard is a bonus.
  If a Joy-Con is detached or the controller applet is needed, pause and show the applet.
- Sleep/Home/HOME-menu and dock events via `appletHook`: pause, resume, never corrupt a save.

## Screens (text sketch)
```
 [ The Sims 2 ]                     handheld | docked (live)
  Game files   OK  (Sims2EP9.exe sha ok, 3 data packages)
  Neighborhood backup: 2 generations, last 2026-12-03 20:10
  [ Play ]   [ Settings ]   [ Backup / Restore ]   [ Cleanup ]   [ About ]
  A select   B back   Y switch language   + exit
```
Settings: profile tabs Handheld / Docked, each with the profile fields above and a live preview.

## Approaches considered
1. **Draw the launcher with the game's GLES context and a tiny immediate-mode UI (chosen):** one context,
   no extra dependency beyond a vendored UI lib or a few hundred lines of own widgets; works in both modes;
   testable layout logic on the host.
2. libnx console / `consoleInit` text UI: fastest, no touch, no theme; fine as a debug fallback only.
3. SDL2 + a widget toolkit: more features, adds a dependency and a second windowing path next to EGL.

## Architecture
```
switch/launcher/
  files_check.[ch]     pure: hash/size checks against expected table -> status list
  mode_profile.[ch]    pure: profile struct, defaults, JSON read/write, clamp/validate
  backup_gen.[ch]      pure: two-generation backup rotation + clean-session guard
  ui_*.c               screens, input to action mapping (host-testable layout)
  applet_hook.c        libnx glue: operation mode, sleep, controller applet
```
Pure modules have no libnx include so they build and test with host `cc`.

## Constraints
- Memory: title-takeover only; launcher must release its own buffers before the game starts.
- SD paths and JSON schema versioned (`schema: 1`) with a migration function.
- No secrets, keys or firmware handled here; settings JSON is plain.
- Corrupt/missing settings: fall back to defaults, report once, never crash.

## Testing (TDD)
Host checks (`tools/check_launcher_*.py` + C probes): profile defaults/clamping (0/1/many fields,
out-of-range `ui_scale` 100..300), JSON round trip and corrupt input, files_check with missing/extra/
wrong-hash files, backup rotation with a failed session, mode-change transition table
(handheld->docked->handheld, repeated events idempotent). Emulator smoke (per parent ADR) checks the
boot marker and a mode-switch script if the emulator can fake docked mode (unverified).

## Open questions for the owner
- Which launcher UI languages for v1 (the game has 21; proposal: en, pt-BR, es, fr, de, ru, pl)?
- Is a settings sheet per mode enough, or should "same for both" be an option?
- Should the docked pointer mode support gyro or touch-pad-style stick acceleration?
- Launcher visuals: match Android's green theme, or a plainer Switch-style look for v1?

## Left to the builder
UI library choice (own widgets vs vendored), JSON parser, exact widget layout, controller shortcut map,
and the numeric defaults of each profile after M5 measurements.
