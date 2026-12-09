# Architecture decision records

- [0001 Switch emulator acceptance](0001-switch-emulator-acceptance.md): accepted, local only.
- [0002 Switch M2 window facts](0002-switch-m2-window-facts.md): spike record, EMULATOR-ONLY results, not playable.
- [0003 Switch M2 hardware gate](0003-switch-m2-hardware-gate.md): pre-registered, PENDING OWNER.
- [0004 Switch M3 host runtime facts](0004-switch-m3-host-runtime-facts.md): spike record, facts and gate rows, NOT RUN until measured, not playable.
- [0005 Switch GLES bring-up facts](0005-switch-gles-bringup-facts.md) · spike record, EMULATOR-ONLY.

- [0006 Switch audio facts](0006-switch-audio-facts.md) · host mixer and EMULATOR-ONLY audout probe.
- [0007 Switch link headroom](0007-switch-link-headroom.md) · `.text` size report and regression guard; the 128 MiB distance is informational, the true limit is unknown.
- [0008 Switch real-game input and audio integration](0008-switch-real-game-input-audio.md) · M3 game-thread input, audio call counters, and emulator-only gate.
- [0008 Switch emulator debug](0008-switch-emulator-debug.md) · host tooling for emulator debugging (accepted for host tooling). Note: two ADR files carry the number 0008 (this one and the real-game input one above); keep both names, they are cited by path.
- [0009 Android verification environment](0009-android-verification-env.md) · Android verification environment on Linux (host-runnable subset verified; full NDK Docker build pending).
- [0010 Switch emulator audio](0010-switch-emulator-audio.md) · verifiable audio capture in the headless Ryujinx emulator (Option 1 verified with non-zero PCM capture), EMULATOR-ONLY.
- [0011 Switch: use every application core and thread, efficiently](0011-switch-use-all-cores.md) · standing owner requirement; thread inventory and rules in `docs/sot/switch-cpu-cores.md`.
- [0012 Switch guest backing pool](0012-switch-guest-backing-pool.md) · E16: 256 MiB chunks, backed-first address placement, pool sized at boot; EMULATOR-ONLY, the owner reports a normal console run (log pending).
