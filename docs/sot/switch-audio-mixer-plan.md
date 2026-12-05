# Switch M3 Audio Mixer Verification Plan

> **Status:** **UNVERIFIED** (code reading only; no M3 runtime audio capture run yet).

## Call Chain Feeding `audout` in M3 (`VERIFIED-SOURCE`)
1. `switch/audio/runtime_audio.c`: mixes `mixer.sources[0]` via `audio_mix(&mixer, device.samples, OUTPUT_FRAMES)` (`L46`) and submits to `audout_sink.c` (falling back to `null_sink.c` if `audout` open fails, `L80`).
2. `switch/audio/mixer.c`: `audio_mix` (`L76`) mixes active `mixer->sources[]` into `int16_t` stereo frames.
3. `switch/audio/audout_sink.c`: `audoutInitialize()` + `audoutStartAudioOut()` (`L5-14`, requiring `48000 Hz`, 2 ch, `PcmFormat_Int16`), `audoutGetReleasedAudioOutBuffer` (`L31`), and `audoutAppendAudioOutBuffer` (`L42`).

## Proposed 440 Hz / Gaps Test Plan for `sims2_m3.nro` (**UNVERIFIED**)
1. **Prerequisite:** `game.zip` available (USB drive plugged in) so `sims2_m3.nro` passes `launcher_startup` and reaches `void_game_main`.
2. **Test:** Run `sims2_m3.nro` in `sims2-switch-emulator-audio-test` (`--user $(id -u):$(id -g)`, `pulseaudio` `module-null-sink` + `parec`), and inspect `build/audio.raw` with `python3 -I tools/analyze_pcm.py build/audio.raw`.
3. **Pass Criteria:** `nonzero_pct > 0`, `bursts` has no unexpected `~85 ms` starvation gaps, and `audout` (not `null_sink`) is active in the log.
