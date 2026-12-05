# Architecture decision records

- [0001 Switch emulator acceptance](0001-switch-emulator-acceptance.md): accepted, local only.
- [0002 Switch M2 window facts](0002-switch-m2-window-facts.md): spike record, EMULATOR-ONLY results, not playable.
- [0003 Switch M2 hardware gate](0003-switch-m2-hardware-gate.md): pre-registered, PENDING OWNER.
- [0004 Switch M3 host runtime facts](0004-switch-m3-host-runtime-facts.md): spike record, facts and gate rows, NOT RUN until measured, not playable.
- [0005 Switch GLES bring-up facts](0005-switch-gles-bringup-facts.md) · spike record, EMULATOR-ONLY.

- [0006 Switch audio facts](0006-switch-audio-facts.md) · host mixer and EMULATOR-ONLY audout probe.
- [0007 Switch link headroom](0007-switch-link-headroom.md) · `.text` size report and regression guard; the 128 MiB distance is informational, the true limit is unknown.
- [0008 Switch real-game input and audio integration](0008-switch-real-game-input-audio.md) · M3 game-thread input, audio call counters, and emulator-only gate.
