# Nintendo Switch launcher and mode profiles — design

Status: **v1 scope revised by the owner on 2026-12-04: a `.ini` file replaces the launcher UI** (see "Revision 2026-12-04"). Date: 2026-12-03.
Parent spec: `2026-12-03-nintendo-switch-port-design.md` (this is its M4/M5 front end).
Do not implement before the parent's M2 spike (guest memory) and M3 (EGL/GLES first frame) have results.

## Revision 2026-12-04 (owner decision): `sims2.ini` replaces the launcher UI in v1
Owner: "Altere para .ini" (to reduce friction). The screens, the GLES immediate-mode UI, the UI languages work
and the UI probe NRO below are **deferred to a future goal** (a graphical launcher may come later and would sit on
top of the same `.ini`). Everything else in this spec (validation, profiles, handheld/docked behaviour, backup rules)
stays, driven by the file instead of screens. Android is unchanged.

### File and location
`sdmc:/switch/sims2/sims2.ini`, next to the game files and the `.nro`. UTF-8, `;` comments, `[section]` / `key = value`.
```ini
[game]
edition = EP9            ; Base | EP1..EP9 | SP*  (validated against the known list)
language = pt-BR         ; game language; default: system language, fallback en
data = zip               ; zip | folder
[handheld]
touch = true
ui_scale = 100           ; 100..300
fps_limit = 30
[docked]
pointer = sticks         ; sticks only, no gyro
pointer_accel = 1.0
fps_limit = 60
[debug]
log = true               ; SIMS2_SWITCH_* lines and sdmc log file
input_script = false     ; frame-indexed input.txt on sdmc (emulator tests)
```
### Behaviour
- No file: the app writes a commented default `sims2.ini`, then continues with those defaults (never stops for this).
- Parsing is **untrusted input**: size cap (16 KiB), line cap, known keys only, range-clamped values, unknown keys and bad
  values reported once and ignored, no path traversal (`..`, absolute paths) in any value, never crashes.
- Validation (SHA-256 of `Sims2EP9.exe` and `ijl15.dll` from `README.md`, zip/folder presence) runs at start. Failure: the game
  does not start; the app writes `sdmc:/switch/sims2/sims2-status.txt` naming each missing/mismatched file, prints the same
  text on the libnx console for a few seconds, then exits. Success: the game starts directly, with no screen in between.
- One profile per mode, applied live on operation-mode change (unchanged from "Handheld vs docked").
- Messages: the status/validation texts are short, English plus pt-BR only in v1 (the 7-language UI table is deferred).
- Backup/restore and cleanup keep their rules but have no screen: `[maintenance]` keys (`backup_now`, `restore`, `cleanup`)
  are one-shot requests that the app clears after acting and reports in `sims2-status.txt`. These are designed here and built
  after the validation and profile slices.

### Architecture change
`switch/launcher/` keeps `files_check`, `mode_profile` and `backup_gen` and gains `ini_parse.[ch]` (pure, host-tested: 0/1/many
keys, oversize, binary garbage, duplicate keys, BOM, CRLF, whitespace-only, max line length, traversal strings, out-of-range
values) and `status_report.[ch]` (pure text generation). `ui_*.c` is not built in v1. JSON profile persistence is replaced by
the `.ini` (the `settings.json` schema is dropped for v1; no migration needed because nothing shipped).

### Testing change
Host checks for ini parsing, defaults writing, validation reporting and profile clamping; one emulator proof: a run with a
valid ini reaches the game start marker, a run with a wrong-hash file prints the status text and exits without starting
(both EMULATOR-ONLY). The UI probe and `SIMS2_SWITCH_LAUNCHER_OK` marker are dropped.

### Open item (UNVERIFIED)
How the game receives its language on the Switch path (Android passes it through the JNI settings contract): read
`android/host/sims2_settings.c` and `android_main.c` before wiring `language`.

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
| Languages | Default from `setGetSystemLanguage`; manual override; the 21 game languages stay, launcher UI languages: en, pt-BR, es, fr, de, ru, pl. |
| Performance HUD | Kept, off by default, toggle in settings and a controller shortcut. |
| Theme | Reuse the `android/port.json` tokens via a generated constants header; see Visual identity. |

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

## Screens (text sketch) — DEFERRED, superseded by the Revision 2026-12-04
```
 [ The Sims 2 ]                     handheld | docked (live)
  Game files   OK  (Sims2EP9.exe sha ok, 3 data packages)
  Neighborhood backup: 2 generations, last 2026-12-03 20:10
  [ Play ]   [ Settings ]   [ Backup / Restore ]   [ Cleanup ]   [ About ]
  A select   B back   Y switch language   + exit
```
Settings: profile tabs Handheld / Docked, each with the profile fields above and a live preview.

## Approaches considered (for the deferred UI)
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

## Decisions by the owner
1. Launcher UI languages v1: **en, pt-BR, es, fr, de, ru, pl** (proposal approved). The game keeps its 21 languages.
2. **One profile sheet per mode is enough**; no "same for both" option.
3. Docked pointer mode: **no gyro**; analog sticks only, with **acceleration** (speed ramps with stick deflection and hold time; curve and constants are the builder's, tuned in M5, covered by host tests).
4. Visual identity **follows The Sims 2's look**.

## Visual identity (research and calls)
Research summary: web sources are thin. They agree the TS2 interface is a deep blue scheme (shared by The Sims 1-3,
dropped in The Sims 4), with the green plumbob diamond as the brand mark; no reliable source names the UI font, and the
original assets are proprietary. The port's own `android/port.json` theme already encodes this identity:
background gradient `#102544` -> `#07172E`, accent `#74D84F`, accent dark `#327F29`, primary fill `#173923`.
- Reuse those exact tokens (generated into a constants header from `android/port.json`, single source of truth).
- Draw the plumbob as a procedural vector (faceted diamond, green); do **not** ship or extract EA artwork, logos or the
  game's font; no assets from the user's game files are read by the launcher.
- Typeface: an open-licensed sans (e.g. Noto Sans / Open Sans, license recorded in `dependencies.json` and notices) with
  CJK/Thai coverage deferred to the languages actually shipped; claim no equivalence to the original font.
- Controller focus uses the green accent; large hit targets for handheld touch; legible at 720p handheld and 1080p docked.
- Honest limit: this is "TS2-inspired", not a pixel match; a closer match needs owner-supplied reference screenshots.

Sources: [TS2 UI Mock-Ups](https://direct.modthesims.info/d/666110/ts2-ui-mock-ups.html),
[Wood UserInterface mod page](https://modthesims.info/d/221492/),
[Sims 2 logo notes](https://www.designyourway.net/blog/sims-logo/),
[EA forum: TS2 loading screen aesthetics](https://forums.ea.com/discussions/the-sims-2-en/suggestion-for-improving-the-aesthetics-of-the-loadingstartup-screen-in-ts2/11907569).

## Left to the builder
UI library choice (own widgets vs vendored), JSON parser, exact widget layout, controller shortcut map,
stick acceleration curve, and the numeric defaults of each profile after M5 measurements.
