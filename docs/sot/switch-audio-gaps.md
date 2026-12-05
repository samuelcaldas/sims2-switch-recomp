# Switch Emulator Audio Gaps Analysis

> **Status:** **VERIFIED in Ryujinx (Dummy/pulse null-sink capture) only; NOT verified on hardware** (ping-pong pre-queuing without `svcSleepThread` eliminated all 85.3 ms gaps).

## Observed Data (`docs/adr/0010-switch-emulator-audio.md`)
- `analyze_pcm.py` on `audio.raw` (409,647 frames, 8.5343 s) measured:
  - `nonzero_pct`: `35.0%`
  - `13` bursts between `4.0634s` and `8.074s`
  - Silence gaps of `~85.3 ms` between bursts.

## Verifiable Hypothesis (**UNVERIFIED**)
- In `switch/probe_audio/src/probe_audio.c`, `BUFFER_FRAMES = 4096` at `48000 Hz` equals `4096 / 48000 = 85.33 ms` per buffer.
- The loop calls `audoutPlayBuffer(&bufs[idx], &released)` (which already blocks until `audout` releases a buffer) **and** then calls `svcSleepThread(85000000)` (`85 ms`) before queuing the next buffer.
- That extra `85 ms` sleep starves the `audout` queue between buffers, causing `~85.3 ms` silence gaps in Ryujinx's `SDL2`/`PulseAudio` output.

## Proposed Experiment (to verify)
1. Pre-queue both ping-pong buffers (`audoutAppendAudioOutBuffer`) before the loop and remove `svcSleepThread(85000000)` from `probe_audio.c`.
2. Re-run `probe_audio.nro` in `sims2-switch-emulator-audio-test` and run `python3 -I tools/analyze_pcm.py`.
3. **Expected if hypothesis holds:** `len(bursts) == 1` (no `~85.3 ms` gaps) and continuous non-zero playback across the ~3 s window.

## Verified Measurement (`switch-audio-gaps-exp`, `python3 -I tools/analyze_pcm.py`)
- **BEFORE (`svcSleepThread(85000000)`):** `13` bursts (`4.0634s..8.074s`, `~85.3 ms` gaps), `nonzero_pct=35.0%`, `dominant_freq_hz=440.25 Hz`.
- **AFTER (ping-pong `audoutAppendAudioOutBuffer` + `audoutWaitPlayFinish`, no sleep):** `1` continuous burst (`4.0624s..6.8116s`, **0 gaps**), `frames=444566` (`9.2618s`), `nonzero_pct=29.68%`, `dominant_freq_hz=440.25 Hz`.
