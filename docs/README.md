# Documentation index

- [Nintendo Switch source of truth](sot/switch.md): architecture summary, how to run each check, known gaps.
- [Rules for porting the Android Java layer to Switch](sot/switch-java-port-rules.md): scope, hard rules, input model, adb-free debugging, deliverables.
- [Test queue (tools/tq.py)](sot/test-queue.md): one worker runs builds, emulator runs and check suites and returns pre-processed results; the protocol for Claude Code, Codex and Antigravity.
- [Switch port map (Java layer to C)](sot/switch-java-port-map.md): JNI contract, characterization tables, parity and test coverage per component.
- [Switch port design spec](superpowers/specs/2026-12-03-nintendo-switch-port-design.md)
- [Switch INI startup and deferred launcher design spec](superpowers/specs/2026-12-03-switch-launcher-design.md)
- [Switch M2 spike design spec](superpowers/specs/2026-12-04-switch-m2-spike-design.md)
- [Switch M2 spike implementation plan](superpowers/plans/2026-12-04-switch-m2-spike.md)
- [Switch M3 host runtime design spec](superpowers/specs/2026-12-04-switch-m3-host-runtime-design.md)
- [Switch M3 host runtime implementation plan](superpowers/plans/2026-12-04-switch-m3-host-runtime.md)
- [M0 + M1 implementation plan](superpowers/plans/2026-12-03-nintendo-switch-m0-m1.md)
- [ADR index](adr/README.md)
  - [ADR 0001: Switch emulator acceptance](adr/0001-switch-emulator-acceptance.md)
  - [ADR 0005: Switch GLES bring-up facts](adr/0005-switch-gles-bringup-facts.md)
  - [ADR 0008: Switch real-game input and audio integration](adr/0008-switch-real-game-input-audio.md)

- [Switch audio spike](adr/0006-switch-audio-facts.md)
- [Switch link headroom](adr/0007-switch-link-headroom.md)
- [Switch runtime input spike](sot/switch-java-port-map.md#runtime-input-probe-and-replay)
- [Switch INI startup gate](sot/switch.md#ini-startup-gate)
- [Docker Configuration (SoT)](sot/docker.md)
- [Determinism and Test Queue Guarantees (SoT)](sot/determinism-and-queue.md)
