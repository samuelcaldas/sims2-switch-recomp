# Switch Emulator Audio Gaps Analysis

> **Status:** **UNVERIFIED** (hypothesis only; no code modified or re-run yet).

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
