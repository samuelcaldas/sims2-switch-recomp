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

**UNVERIFIED.** Physical output, takeover on hardware, latency, and game audio.
The probe does not replace the guest's `void_audio_*` runtime backend.
