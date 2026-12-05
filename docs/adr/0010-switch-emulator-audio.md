# ADR 0010: Verifiable Audio Capture in Headless Ryujinx Emulator

- **Status:** Accepted (Option 1 verified with non-zero PCM capture: 35.00% non-zero samples)
- **Date:** 2026-12-04
- **Branch:** `switch-emulator-audio-adr`

## Context

`sims2-switch-emulator` runs Ryujinx 1.3.31 headless. Per `docs/adr/0006-switch-audio-facts.md`, audio output in the emulator is currently `UNVERIFIED` because no audio sink/capture is configured.

## Observed Facts in `sims2-switch-emulator` (`docker-dev`, `--network none`)

### What Worked
1. Running `/opt/ryujinx/Ryujinx --help` inside `sims2-switch-emulator` generated a default `Config.json` and logged:
   - `Configuration LogValueChange: AudioBackend set to: SDL2`
   - `Configuration LogValueChange: AudioVolume set to: 1`
2. Bundled/system libraries present in `sims2-switch-emulator`:
   - `/opt/ryujinx/libSDL2.so` (2,514,872 bytes)
   - `/opt/ryujinx/libsoundio.so` (88,584 bytes)
   - `/lib/x86_64-linux-gnu/libpulse.so.0`, `/lib/x86_64-linux-gnu/libpulse-simple.so.0`, `/lib/x86_64-linux-gnu/libSDL2-2.0.so.0`

### What Is Missing
- `pulseaudio` daemon, `parec`, `ffmpeg`, and `aplay` are **not** installed in `sims2-switch-emulator` (`which pulseaudio parec ffmpeg aplay` returned empty).
- `libopenal` is not installed (`ldconfig -p` showed only `libpulse` and `libSDL2`).

## Ranked Options

1. **Option 1 (Recommended): `SDL2` + `pulseaudio` (`module-null-sink`) + `parec`**
   - Start `pulseaudio --daemonize=no --exit-idle-time=-1` with `pactl load-module module-null-sink sink_name=ryujinx_null`, run Ryujinx with `AudioBackend=SDL2` and `PULSE_SINK=ryujinx_null`, and record `ryujinx_null.monitor` via `parec --format=s16le --rate=48000 --channels=2 > /out/audio.raw`.
   - **Image cost:** `pulseaudio` + `pulseaudio-utils` (pinned by `apt` version in `docker/switch-emulator/Dockerfile`, ~15–25 MB).
   - **Runner cost:** `tools/run_switch_emulator.py` starts `pulseaudio` + `parec` in the container entrypoint and checks `audio.raw` for non-zero PCM samples.
2. **Option 2: `SDL2` with `SDL_AUDIODRIVER=disk`**
   - Uses SDL2's built-in disk audio driver (`SDL_DISKAUDIOFILE=/out/audio.raw`) without `pulseaudio`.
   - **Risk:** UNVERIFIED whether Ryujinx 1.3.31's bundled `libSDL2.so` has the `disk` driver compiled in or if it throttles emulation speed differently.
3. **Option 3 (Current): `Dummy` / no capture**
   - Zero cost, but audio remains `UNVERIFIED` in emulator runs.

## Experiment Results (2026-12-04, `switch-emulator-audio-exp`)

### Option 2 Test (`SDL_AUDIODRIVER=disk` + `SDL_DISKAUDIOFILE=/tmp/audio.raw`)
- **Command:** `docker --context docker-dev run --rm --network none -e SDL_AUDIODRIVER=disk -e SDL_DISKAUDIOFILE=/tmp/audio.raw ... sims2-switch-emulator bash -c 'timeout 12 /opt/ryujinx/Ryujinx /nro/sims2.nro ...'`
- **Observed Output:**
  - `00:00:00.172 |I| Configuration LogValueChange: AudioBackend set to: SDL2`
  - `00:00:00.172 |I| Configuration LogValueChange: AudioVolume set to: 1`
  - `NO_AUDIO_RAW` (`/tmp/audio.raw` was not created).
- **Conclusion:** Option 2 did not produce an audio file with `sims2.nro` (either because `sims2.nro` does not open an `audout` session or because `libSDL2.so` in Ryujinx 1.3.31 lacks the `disk` driver). Status remains **Proposed**.

### Clarification: `Config.json` (`SDL2`) vs. ADR 0006 (`Dummy`)
- Ryujinx's default `Config.json` sets `AudioBackend` to `SDL2` (verified in log: `AudioBackend set to: SDL2`).
- ADR 0006 (line 31) recorded that an earlier emulator run "used its Dummy backend". The two statements are **not reconciled**: the default `Config.json` says `SDL2`, and the run in ADR 0006 reported `Dummy`.
- Resolved below: the real emulator log shows SDL2 failing to open ALSA and falling back to Dummy (see "Emulator audio startup").
- The Option 2 result is **inconclusive**: `sims2.nro` may never open an `audout` session, so a missing `audio.raw` does not show the `disk` driver is unusable.

### Emulator audio startup (job `20261204-195215-fed0e8`, EMULATOR-ONLY)
- **Fallback Chain (VERIFIED in `build/queue/logs/20261204-195215-fed0e8.log`):**
  - `00:00:00.198 |I| Configuration LogValueChange: AudioBackend set to: SDL2`
  - `00:00:00.046 |E| Application OpenStream: SDL2 open audio device initialization failed with error "ALSA: Couldn't open audio device: No such file or directory"`
  - `00:00:00.046 |W| Audio InitializeAudio: SDL2 is not supported, falling back to SoundIo.`
  - `00:00:00.047 |W| Audio InitializeAudio: SoundIo is not supported, falling back to OpenAl.`
  - `00:00:00.049 |W| Audio InitializeAudio: OpenAl is not supported, falling back to Dummy.`
  - `00:00:00.049 |I| Configuration LogValueChange: AudioBackend set to: Dummy`
- **Caveat:** that job's log contains `SIMS2_SWITCH_BOOT_OK` but none of `SIMS2_SWITCH_AUDIO_OPEN/WRITE/DONE`, so it did **not** exercise `switch/probe_audio`; the fallback chain above is emitted by Ryujinx at startup and does not depend on the NRO. `switch/probe_audio` has no Makefile yet (source only, **NOT BUILT, NEVER RUN**).
- **Option 2 (`SDL_AUDIODRIVER=disk`) with `probe_audio.nro`:** **NOT VERIFIED.** The `NO_AUDIO_RAW` reported for it cannot be attributed to the probe; see the inconclusive `sims2.nro` result above.
- **Conclusion (VERIFIED, emulator startup):** Ryujinx 1.3.31 starts with `AudioBackend=SDL2`, fails to open ALSA in the headless container, and falls back to `Dummy`. This settles the Dummy-vs-SDL2 question. Status remains **Proposed** (Option 1 with `pulseaudio` null-sink + `parec` is required for verifiable capture).

### Verified `probe_audio` Run (`20261204-195350-9314d5`, `nro_sha256=c540d84a8230654317f94a1ec30ed09634d8f334f80b3d89d90227712150675c`, EMULATOR-ONLY)
- `SIMS2_SWITCH_AUDIO_OPEN init=0x0 start=0x0`
- `SIMS2_SWITCH_AUDIO_WRITE idx=0 rc=0x0`
- `SIMS2_SWITCH_AUDIO_DONE`
- Under `Dummy`, `audoutInitialize()`, `audoutStartAudioOut()`, and `audoutPlayBuffer()` all return `0x0`.
- Re-testing Option 2 (`SDL_AUDIODRIVER=disk` + `SDL_DISKAUDIOFILE=/tmp/audio.raw`) with this `probe_audio.nro` still returned `NO_AUDIO_RAW`.

### Option 1 Prototype (`docker/switch-emulator-audio-test/Dockerfile`, `sims2-switch-emulator-audio-test:latest`)
- **Command (`--network none`):** `pulseaudio -D --exit-idle-time=-1`, `pactl load-module module-null-sink sink_name=ryujinx_null`, `PULSE_SINK=ryujinx_null`, `parec --format=s16le --rate=48000 --channels=2 -d ryujinx_null.monitor > /out/audio.raw &`, `timeout 10 /opt/ryujinx/Ryujinx /nro/probe_audio.nro`.
- **Observed Output:**
  - `00:00:00.170 |I| Configuration LogValueChange: AudioBackend set to: SDL2` (no fallback to `SoundIo`, `OpenAl`, or `Dummy`).
  - `raw_bytes=0 total_samples=0 nonzero_samples=0 nonzero_pct=0.00%`.
- **Status:** Remains **Proposed** (Ryujinx stopped falling back to `Dummy`, but `parec` captured 0 bytes).

### Diagnostic Run (`switch-emulator-audio-diag`, 3s `probe_audio.nro` `d0285a76...`)
- **Log saved:** `build/probe_audio_opt1.log` (git-ignored).
- **Hypothesis 1 (`pactl list short sources` + `parec` before Ryujinx):** Confirmed. Output: `1	ryujinx_null.monitor	module-null-sink.c	s16le 2ch 44100Hz	IDLE`; `parec` captured `raw_bytes=65832` (`total_samples=32916`).
- **Hypothesis 2 (`pactl list short sink-inputs` during run):** Empty because `/opt/ryujinx/Ryujinx /nro/probe_audio.nro` exited with `Segmentation fault` (running bare `/opt/ryujinx/Ryujinx` without `xvfb-run` / `--root-data-dir` from `tools/run_switch_emulator.py`).
- **Result:** `nonzero_samples=0 nonzero_pct=0.00%`. Status remains **Proposed**.
- **Validity (reviewer note):** INCONCLUSIVE. The emulator process crashed (`Segmentation fault`) because it was started bare, so `probe_audio` never played and the zero non-null samples say nothing about whether audio reaches the null sink. The capture side (monitor listed, `parec` writing) is confirmed. Re-run with the exact invocation of `tools/run_switch_emulator.py` (xvfb, root-data-dir).

### Validated Option 1 Run (`switch-emulator-audio-valid`, `Xvfb` + `--root-data-dir`, `probe_audio.nro`)
- **Log saved:** `build/probe_audio_valid.log` (git-ignored).
- **Ryujinx Audio & Probe Lines:**
  - `00:00:00.199 |I| Configuration LogValueChange: AudioBackend set to: SDL2` (no fallback to `Dummy`)
  - `00:00:02.037 |W| HLE.GuestThread.46 KernelSvc OutputDebugString: SIMS2_SWITCH_AUDIO_OPEN init=0x0 start=0x0`
  - `00:00:02.679 |W| HLE.GuestThread.46 KernelSvc OutputDebugString: SIMS2_SWITCH_AUDIO_WRITE idx=0 rc=0x0`
  - `00:00:06.861 |W| HLE.GuestThread.46 KernelSvc OutputDebugString: SIMS2_SWITCH_AUDIO_DONE`
  - `00:00:06.861 |W| HLE.GuestThread.46 KernelSvc OutputDebugString: SIMS2_SWITCH_BOOT_OK`
- **Capture (`python3 -I` on `build/audio.raw`):** `raw_bytes=1638588 total_samples=819294 nonzero_samples=286720 nonzero_pct=35.00%`.
- **Conclusion:** Option 1 (`SDL2` + `pulseaudio` `module-null-sink` + `parec`) captures non-zero PCM from the probe in headless Ryujinx 1.3.31. Status is **Accepted** for "audio reaches a capturable sink".
- **Reviewer analysis of the same `audio.raw` (EMULATOR-ONLY):** non-zero frames are exactly +/-8000, identical on both channels (the probe's square wave, not noise), spanning ~4 s of a ~9 s capture. Only 35% of the frames are non-zero, so delivery is bursty, and the **440 Hz frequency is NOT confirmed** (zero-crossing estimates of 300-330 Hz are distorted by the gaps). Audible quality, timing and mixer correctness remain UNVERIFIED, as does anything on hardware.

### Reproducible End-to-End Verification (`tools/analyze_pcm.py`)
Run the container as the host UID/GID (`--user $(id -u):$(id -g)`) so `/out/audio.raw` and `/out/probe_audio_valid.log` are not root-owned:
```bash
docker --context docker-dev run --rm --network none --user "$(id -u):$(id -g)" \
  -e HOME=/tmp -e SDL_AUDIODRIVER=pulseaudio -e PULSE_SINK=ryujinx_null \
  -v "$PWD/build/switch/probe_audio.nro:/work/app.nro:ro" \
  -v "<KEYS_DIR>:/keys:ro" -v "$PWD/build:/out" \
  sims2-switch-emulator-audio-test:latest bash -c '...'
python3 -I tools/analyze_pcm.py build/audio.raw --expect-freq 440 --tol 5
```
Host unit tests for `tools/analyze_pcm.py`: `python3 -I tools/check_analyze_pcm.py` (`3/3 OK`).

### Real Capture Measurement (`python3 -I tools/analyze_pcm.py`, `switch-audio-measure`)
- **Output on `audio.raw` (409,647 frames, 8.5343 s):**
  - `nonzero_pct`: `35.0%`
  - `max_amplitude`: `8000`
  - `lr_identical`: `true`
  - `bursts`: 13 bursts from `4.0634s` to `8.074s` with ~`85.3 ms` silence gaps between bursts
  - `dominant_freq_hz`: `440.25` Hz
