# 0006 Switch audio spike

**VERIFIED — host.** The PCM core mixes four bounded stereo s16 queues at 48 kHz.
It uses nearest-neighbor resampling, saturating addition, per-source volume and mute,
and zero-filled underruns. `python3 tools/check_switch_audio.py` covers wraparound,
partial writes, clipping, rate conversion, and empty and muted sources. The check
first failed on the missing mixer and passed after implementation.

**VERIFIED — EMULATOR-ONLY.** The audio probe mixed a synthetic sine into a counting
sink, then submitted four 1,024-frame buffers to libnx audout. Three runs returned
each buffer through the release API and emitted
`SIMS2_SWITCH_AUDIO_OK 544e41c5 frames=4096`. Build with
`python3 tools/build_switch.py --source audio_probe --target audio_probe`.

**INFERRED.** Audout is sufficient for the probe's buffer lifecycle. Latency
requirements for the guest mixer remain unmeasured.

**VERIFIED — EMULATOR-ONLY.** The runtime ABI probe uses the Switch
`void_audio_*` replacement and a signature-compatible guest allocator.
It requested 44.1 kHz, wrote PCM through the guest region, waited for the
audout queue to drain, and emitted `SIMS2_SWITCH_AUDIO_RUNTIME_OK`.

For the M3 runtime, include `switch/audio/runtime.mk` and omit
`android/host/audio.c` from the Switch link. The implementation consumes a
single guest stereo stream and resamples it to 48 kHz. The paced null fallback
takes nanoseconds from the runtime clock and logs its submitted frame count.
The runtime probe builds with
`python3 tools/build_switch.py --source audio_runtime_probe --target audio_runtime_probe`.

**UNVERIFIED.** Physical output, takeover on hardware, latency, and game audio.
The emulator used its Dummy backend. The runtime ABI probe used a synthetic
producer and did not exercise game pause/resume or Android audio telemetry.
