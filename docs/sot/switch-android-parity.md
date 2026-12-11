# Switch parity with Android: resolution, scaling, filters and audio

The Switch port reuses the Android host (`android/host`, `android/render`). This page maps each display
and audio option Android supports to how the Switch feeds it, and records what is still missing. Every
Switch result here is EMULATOR-ONLY or UNVERIFIED unless a console run says otherwise.

## Resolution and widescreen

Android does not stretch a 4:3 image. The game runs at the phone's own aspect ratio, because The Sims 2
accepts arbitrary resolutions:

- `s2_game_resolution` (`android/host/sims2_settings.c`) takes the physical screen size from
  `void_android_screen_size`. It keeps the aspect ratio and enforces a minimum of 800x600.
- The interface is magnified by `ui_scale` (100..300%) through the game's own layout transform, without a
  D3D Reset. The factor is bounded so the UI fits an 800x600 floor (800x360 with adaptive UI).
- Letterbox or pillarbox bars appear only when the presented image has a different aspect. `s2r_fit`
  (`android/render/s2r_present.c`) centres it. An example is the EA intro's fixed 800x600 device shown in
  1280x720.

On Switch, the screen is the active profile's `render_width` x `render_height`:

| | Handheld default | Docked default | INI range |
|---|---|---|---|
| Screen | 1280x720 | 1920x1080 | 320x240..1280x720 handheld, ..1920x1080 docked |

How the size reaches the game:

1. The launcher exports the size as `S2_SCREEN_WIDTH`/`S2_SCREEN_HEIGHT` (`switch/launcher/apply_settings_libnx.c`).
2. `switch_screen_size_from_env` parses it (`switch/runtime/switch_screen_size.c`). If the values are
   absent or malformed, it falls back to 1280x720. It clamps to 320x240..1920x1080.
3. `void_android_screen_size` returns that size.
4. `void_android_window_acquire` resizes the default nwindow with `nwindowSetDimensions` before EGL
   allocates buffers.
5. EGL reports 0x0 for the nwindow, so `gl_present` falls back to the same size (`android/render/s2r_gles.c`).

The size is read once, at startup: a dock change mid-run keeps the starting size, and VI scales it to the
output. Before this, the host kept the Android phone default of 2780x1264 (hw-run-20261205-172437).

## Render scale and filters

| Android option | Source | Switch INI key (per mode) | Environment |
|---|---|---|---|
| Render scale 25..200% (Android launcher: 33..100%) | `render_scale` | `render_scale` | `S2_RENDER_SCALE` |
| UI scale 100..300% | `ui_scale` | `ui_scale` | `S2_UI_SCALE` |
| Frame-rate limit 0/15..240 | `fps_limit` | `fps_limit` | `S2_FPS_LIMIT` |
| FSR 1 upscaler (EASU + RCAS 0.7578) | `render_upscaler` | `upscaler` | `PORT_OPTION_RENDER_UPSCALER` |
| UI FSR 1 (interface through EASU) | `ui_fsr` | `ui_fsr` | `PORT_OPTION_UI_FSR` |
| FXAA | `render_aa` | `aa` | `PORT_OPTION_RENDER_AA` |
| MSAA 2x/4x | `render_msaa` | `msaa` | `PORT_OPTION_RENDER_MSAA` |
| Adaptive UI | `adaptive_ui` | `adaptive_ui` | `PORT_OPTION_ADAPTIVE_UI` |
| Minimal graphics preset | `minimal_startup` | `minimal_graphics` | `PORT_OPTION_MINIMAL_GRAPHICS` |

Notes:

- FSR 3.1 was removed on Android because it was too slow on phones. A profile that chose it keeps FSR 1.
- For a console, the natural setting is `render_scale` below 100 with `upscaler = 1`. It renders fewer
  3D pixels, and FSR 1 restores sharpness. Performance on the console is UNVERIFIED.
- The applet event updates UI scale, frame cap and render scale live. The other options apply at startup.

Two `[game]` keys are not per mode and have no Android launcher twin (they are upstream 0.5.1-dev QA switches the owner
decided to expose on 2026-12-11): `audio_cubic` (default `false`, exports `PORT_OPTION_AUDIO_CUBIC`; `true` selects the cubic
mixing kernel instead of the game's linear one) and `cas_layout` (default `true`, exports `PORT_OPTION_CAS_LAYOUT`; `false`
keeps the Create-a-Sim panes where the game placed them). The effect of both on the console is UNVERIFIED.

Each mode's profile IDs use a stride of 24; the two `[game]` keys take the last free IDs, 61 and 62. A static assert keeps every assignment inside the parser's
64-bit duplicate set. The earlier bug, where `input_script` and `tone` shared ID 4, produced a false
`duplicates=1`.

## Audio

Android (`android/host/audio.c`, `android/host/sims2_audio.c`) works like this:

- The game mixes everything with EA's SND library, which is inside the EXE. Its DirectSound driver is
  replaced by native code. SND renders stereo PCM16 into a FIFO, and an AAudio low-latency callback drains it.
- The game's audio clock advances only while the FIFO is consumed. SND, and anything synchronised to
  audio, waits on it.
- When there is no output, a null sink consumes the FIFO at the output rate. This covers builds without a
  device (`VOID_DESKTOP_TEST`, any build without `VOID_ANDROID_APP`), the reopen backoff after a failed
  stream (20 ms to 2 s), and route loss. The sound is silent, but the clock keeps running. While the
  activity is paused, nothing is consumed, on purpose.
- `<userdata>/audio_fault` injects `disconnect`, `unavailable` or `stall` for testing.

The Switch (`switch/audio/runtime_audio.c`) mixes into an audout device and falls back to the null sink when
audout returns an error **or holds its buffer**: `switch/audio/stall_watchdog.c` arms on each submit, and after
200 ms without a release `service()` falls back with `LibnxError_Timeout` (`SIMS2_SWITCH_AUDIO sink=null
result=0x6359`), as Android's watchdog reopens a stalled stream. `SIMS2_SWITCH_AUDIO sink=audout` also reports
progress every ~5 s of output (first 12 reports).

`[debug] audio = false` (launcher exports `S2_AUDIO_OUTPUT=0`) never opens audout: the null sink alone paces SND
(`sink=null-forced`), silent, like the Android builds without a device.

Evidence (EMULATOR-ONLY, Ryujinx in the queue, 2026-12-05/06):

| Run | Audio | Result |
|---|---|---|
| 20261205-221613-da5a05 | audout, no watchdog | EA GAMES logo forever; one audout report, then only waits |
| 20261205-235449-2cbb56 | `audio = false` | passes the intro, SND reopens, Sims 2 loading screen |
| 20261205-235449-bcc4c0 | audout + watchdog | audout consumes ~50x faster than real time, then holds its buffer at 0:42; watchdog falls back (0x6359); SND reopens at 1:28; Sims 2 loading screen |

Unpaced, then stalled, audout looks like Ryujinx's headless audio backend. The console has not been
measured: watch for `sink=null result=0x6359` in the console logs.

## Other findings carried over

- **0x0 surface:** Switch EGL reports a 0x0 surface. `gl_present` falls back to `void_android_screen_size`
  so the present blit is not empty. Without the fallback, the screen was black and FRAME_STATS never fired.
- **EA intro:** the stalled screen is the EA GAMES logo (owner, 2026-12-05). The game reaches the intro
  video, not the loading screen.
- **"Stretched" image is not a geometry bug** (emulator job 20261205-221613-da5a05, docked 1920x1080). The game
  creates two devices. The first requests an 800x600 backbuffer and presents at `(240,0,1440,1080)`, a correct
  4:3 pillarbox from `s2r_fit`. The second requests 0x0 and gets the full 1920x1080. The pillarboxed frame
  comes from the first device: the EA intro's streak frame, not a scaled-up UI texture. FRAME_STATS reports
  w=1920 h=1080 with the same hash at frames 30, 120 and 600, so the intro does not advance (see Audio).
- **Desktop comparison NOT RUN** (2026-12-05). The plan was to check whether the Linux desktop test build
  (`-DVOID_DESKTOP_TEST`) gets past the EA intro with the same data. It cannot run here yet:
  - `tools/build_desktop.py` needs `libgles2-mesa-dev` and `libegl1-mesa-dev`, which are not installed and
    need root.
  - `tools/run_desktop.py --game` takes a loose game folder, while the data is the 13 GB `tmp/game.zip`, and
    an extracted copy is not allowed.
  - Desktop builds have no audio device and always use the null sink, so their audio clock never stalls. A
    desktop run that passes the intro would not separate the audio-clock hypothesis from other causes. The
    Switch-side null-sink fallback test is the direct check.
- **File handles** (`SIMS2_SWITCH_FS open=<live> peak=<peak>`, printed with the backing heartbeat). This
  counts every real file descriptor the host file layer holds: guest files, lazy opens, renamed reopens,
  file mappings and neighborhood views. In the emulator (job 20261205-231003-07e152, zip data) it settles at
  open=21 peak=22, with no growth, so there is no evidence of a leak. The console's `open 249 ... close 1`
  iostat counts guest opens, most of which are served from the zip without their own descriptor. The
  ams.mitm abort is not explained by an FS build-up; the working cause is file I/O into the code-memory window
  (see [IPC buffer guard](switch.md#ipc-buffer-guard), INFERRED, UNVERIFIED on hardware).
- **Memory:** console code memory is capped at 10 live objects (Atmosphère `SlabCountKCodeMemory=10`), so
  the pool is 8 x 128 MiB.
