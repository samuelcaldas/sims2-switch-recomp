# Documentation index

- [README of this fork](../.github/README.md): what the Switch port is, its status, how to build and install it. GitHub shows this one.
- [readme.md](../readme.md): upstream's README, for Android. Never edit it, so that merges of upstream stay free of conflicts.
- [Nintendo Switch source of truth](sot/switch.md): architecture summary, how to run each check, known gaps.
- [Rules for porting the Android Java layer to Switch](sot/switch-java-port-rules.md): scope, hard rules, input model, adb-free debugging, deliverables.
- [Test queue (tools/tq.py)](sot/test-queue.md): one worker runs builds, emulator runs and check suites and returns pre-processed results; the protocol for Claude Code, Codex and Antigravity.
- [ncat chat hooks](sot/ncat-chat-hooks.md): persistent inbox, CLI hook behavior, Codex wakeups and conversation-history reader.
- [Switch port map (Java layer to C)](sot/switch-java-port-map.md): JNI contract, characterization tables, parity and test coverage per component.
- [Switch port design spec](superpowers/specs/2026-12-03-nintendo-switch-port-design.md)
- [Switch INI startup and deferred launcher design spec](superpowers/specs/2026-12-03-switch-launcher-design.md)
- [Switch M2 spike design spec](superpowers/specs/2026-12-04-switch-m2-spike-design.md)
- [Switch M2 spike implementation plan](superpowers/plans/2026-12-04-switch-m2-spike.md)
- [Switch M3 host runtime design spec](superpowers/specs/2026-12-04-switch-m3-host-runtime-design.md)
- [Switch M3 host runtime implementation plan](superpowers/plans/2026-12-04-switch-m3-host-runtime.md)
- [M0 + M1 implementation plan](superpowers/plans/2026-12-03-nintendo-switch-m0-m1.md)
- [Switch FS IPC buffer guard design spec](superpowers/specs/2026-12-06-fs-ipc-buffer-guard-design.md)
- [Switch FS IPC buffer guard implementation plan](superpowers/plans/2026-12-06-fs-ipc-buffer-guard.md)
- [Switch original mouse cursors implementation plan](superpowers/plans/2026-12-06-switch-original-cursors.md)
- [Switch IPC buffer guard (ams.mitm abort)](sot/switch.md#ipc-buffer-guard)
- [ADR index](adr/README.md)
  - [ADR 0001: Switch emulator acceptance](adr/0001-switch-emulator-acceptance.md)
  - [ADR 0005: Switch GLES bring-up facts](adr/0005-switch-gles-bringup-facts.md)
  - [ADR 0008: Switch real-game input and audio integration](adr/0008-switch-real-game-input-audio.md)
  - [ADR 0012: Switch guest backing pool (E16)](adr/0012-switch-guest-backing-pool.md)

- [Switch audio spike](adr/0006-switch-audio-facts.md)
- [Switch link headroom](adr/0007-switch-link-headroom.md)
- [Switch runtime input spike](sot/switch-java-port-map.md#runtime-input-probe-and-replay)
- [Switch INI startup gate](sot/switch.md#ini-startup-gate)
- [Switch parity with Android](sot/switch-android-parity.md): screen size, render/UI scale, FSR 1, FXAA, MSAA, audio clock and null sink.
- [Docker Configuration (SoT)](sot/docker.md)
- [Determinism and Test Queue Guarantees (SoT)](sot/determinism-and-queue.md)
- [Owner-only pending items (Switch)](sot/owner-pending.md)
- [Ponteiro de mouse nativo (Windows) e adaptação](sot/native-mouse-cursor.md)
- [Switch CPU cores and threads (requirement)](sot/switch-cpu-cores.md): use all application cores efficiently; thread inventory, constraints, acceptance and open questions.
- [Emulator error to-do list](sot/emulator-errors-todo.md): every error seen in the emulator log with severity, status and next step.
- [Console runs 2026-12-06](sot/switch-hw-run-20261206.md): the IPC-guard NRO on the console, E10 confirmed, neighbourhood screen reached, input failure and its cause.
- [Switch CPU cores and threads](sot/switch-cpu-cores.md): the requirement to use every core and thread of the console efficiently, thread inventory, rules, candidate work ([ADR 0011](adr/0011-switch-use-all-cores.md)).

## Switch Agent / Owner Quickstart

1. **Seed a new worktree:**
   `python3 tools/prepare_worktree.py --main-root <main_checkout> --worktree .`
2. **Test queue (`tq`):**
   `python3 tools/tq.py ensure-daemon`, then `python3 tools/tq.py submit <kind> --worktree $PWD --wait 300`.
3. **Hardware gate kit & logs:**
   `python3 tools/package_switch_sdcard.py --nro build/switch/m3/sims2_m3.nro --out <staging_dir>`
   and `python3 tools/collect_hw_logs.py --help` (see [switch-hardware-gate.md](sot/switch-hardware-gate.md)).
4. **Merge rules:** Work in `.worktrees/<name>`, run `python3 tools/check_switch_all.py`, merge locally into `main` only after coordinator/owner OK, never push or open PRs.
