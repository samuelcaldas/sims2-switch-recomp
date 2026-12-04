# Nintendo Switch port: source of truth

Status: **M2 spike, not playable** (M0/M1 scaffolding plus the M2 window spike). The shipped NRO
prints a boot marker and, in the spike variant, a window self-test marker; nothing is playable.
Every emulator result is **EMULATOR-ONLY** (pinned third-party Ryujinx, `SoftwarePageTable`
mode, svc fidelity unverified) and is never a hardware result. The hardware gate is **PENDING
OWNER**. Nothing here claims gameplay, performance or compatibility. Design intent lives in the
[design spec](../superpowers/specs/2026-12-03-nintendo-switch-port-design.md) and the
[launcher spec](../superpowers/specs/2026-12-03-switch-launcher-design.md); the delivered scope is
in the [M0/M1 plan](../superpowers/plans/2026-12-03-nintendo-switch-m0-m1.md).

## Architecture summary
- **Platform macros** (`android/host/platform.h`): exactly one of `__ANDROID__`, `__SWITCH__`,
  `VOID_DESKTOP_TEST` must be defined (none or several is a compile error). It exposes
  `VOID_PLATFORM_IS_ANDROID`, `VOID_PLATFORM_IS_SWITCH`, `VOID_PLATFORM_IS_DESKTOP`; `host.h`
  includes it first and Android-only guards in the host sources use these macros.
- **Guest address space**: guest 32-bit addresses map into a 4 GiB window at `VOID_GUEST_BASE`
  (`ADDR(va) = (uint32_t)va + VOID_GUEST_BASE`). Android and desktop: the compile-time constant
  `0x2000000000`. Switch: a runtime value, `g_void_guest_base` (`-DVOID_GUEST_BASE_RUNTIME`, an `#error`
  off Switch), chosen by `svc_port_libnx.c` inside the ASLR region outside alias, heap and stack, and set
  by `guest_mem_reserve(NULL, span)` (ADR 0002, Task 15). The fixed `0x2000000000` is outside the
  emulator's 36-bit space. Backing pages use code memory (`svcCreateCodeMemory` +
  `svcControlCodeMemory(MapOwner)`, one handle per page); `svcMapPhysicalMemory` fails with
  InvalidState and `svcMapMemory` only reaches the 1.9 GiB stack region (emulator probe).
- **guest_mem** (`android/host/guest_mem.h`, POSIX implementation `guest_mem_posix.c`):
  `guest_mem_reserve/commit/decommit/release/map_file/page_size`; `memory.c` routes its raw
  `mmap`/`munmap`/`mprotect`/`madvise` calls through it on the 64-bit non-segmented path.
  Known gaps: no partial release (sub-range frees must decommit; release only for teardown);
  no per-page protection query (`memory.c` keeps its own page state); host pages larger than
  the 4 KiB guest page are not expressed; decommit zeroing holds at host-page granularity;
  the segmented ARM32 path is not covered (reserve rejects span 0); no Switch backend yet.
- **page_pool** (`switch/platform/page_pool.[ch]`): portable model of how Switch guest memory
  will be backed, mapping virtual pages inside the window to a bounded pool of backing pages
  (sorted array plus free-index stack, O(log n) range validation, all-or-nothing map/unmap,
  not thread-safe). It is host-testable and not yet wired to libnx.
- **Memory mode**: title-takeover (full memory) only; applet mode is out of scope.
- **Toolchain**: pinned devkitPro image `docker/switch/Dockerfile` (libnx 4.12.0, devkitA64),
  `tools/switch_toolchain.py`, libnx submodule `reference/libnx` at v4.12.0. Docker context
  `docker-dev` (override with `SIMS2_DOCKER_CONTEXT`).
- **Emulator**: `docker/switch/emulator/` runs a third-party Ryujinx 1.3.31 build under Xvfb
  with `--network none`, non-root, keys mounted read-only. Decision and security notes:
  [ADR 0001](../adr/0001-switch-emulator-acceptance.md).
- **M2 spike** (specs: [design](../superpowers/specs/2026-12-04-switch-m2-spike-design.md),
  [plan](../superpowers/plans/2026-12-04-switch-m2-spike.md)): `switch/platform/guest_mem_switch.[ch]`
  (guest_mem backend over a svc port), `svc_port_libnx.[ch]` (libnx adapter, compile-checked under
  devkitA64 only), `window_placement.[ch]` (pure placement validator), `switch/probe` (probe NRO
  reporting ASLR/Alias regions), `switch/src/window_selftest.[ch]` and `heartbeat.[ch]` (self-test
  marker `SIMS2_SWITCH_WINDOW_OK` printed only after the sequence, then a 1000 ms heartbeat),
  `tools/build_switch_generated.py` (real generated code compiled with devkitA64; generated files
  are never committed). Facts and evidence marks: [ADR 0002](../adr/0002-switch-m2-window-facts.md).
  Pass criteria and run-log template: [ADR 0003](../adr/0003-switch-m2-hardware-gate.md).
- **M2 gate status**: host checks and the devkitA64 compile/link checks are the only runnable
  gates here. The emulator gate (three runs and a 180 s soak) is NOT RUN (owner keys not supplied)
  and the hardware gate is PENDING OWNER; a NOT RUN or PENDING gate is not a pass and the M2
  verdict stays blocked. The linked `sims2_m2.nro` has host-runtime stubs and is not a runnable image.

## Commands
| Purpose | Command |
| --- | --- |
| Build NRO | `python3 tools/build_switch.py` |
| Emulator run | `python3 tools/run_switch_emulator.py --nro build/switch/sims2.nro --keys <DIR> --timeout 120` |
| Everything | `python3 tools/check_switch_all.py [--require-all]` |
| Toolchain image | `python3 tools/check_switch_toolchain.py` |
| libnx pin | `python3 tools/check_switch_dependencies.py` |
| NRO build and determinism (Docker) | `python3 tools/check_switch_nro.py` |
| Emulator runner input validation | `python3 tools/check_switch_emulator.py` |
| Platform header / guards | `python3 tools/check_platform_header.py`, `python3 tools/check_platform_guards.py` |
| guest_mem and routing | `python3 tools/check_guest_mem.py`, `python3 tools/check_guest_mem_routing.py` |
| page_pool | `python3 tools/check_page_pool.py` |
| M2 window facts vs pinned libnx | `python3 tools/check_switch_m2_facts.py` |
| M2 placement and Switch guest_mem (host) | `python3 tools/check_guest_mem_placement.py`, `python3 tools/check_guest_mem_switch.py` |
| M2 svc adapter and platform compile (Docker) | `python3 tools/check_switch_m2_compile.py` |
| M2 probe, self-test, heartbeat | `python3 tools/check_switch_m2_probe.py`, `check_switch_m2_selftest.py`, `check_switch_m2_heartbeat.py` |
| M2 real generated code and full link (Docker) | `python3 tools/check_switch_m2_generated.py`, `python3 tools/check_switch_m2_link.py` |
| M2 hardware gate pre-registration | `python3 tools/check_switch_m2_hardware_gate.py` |
| Java-layer port host checks | `python3 tools/check_switch_input_frame.py`, `check_switch_touch_recognizer.py`, `check_switch_pad_mapper.py`, `check_switch_target_menu.py`, `check_switch_cheat_commands.py`, `check_switch_preferences.py`, `check_switch_neighborhood_recovery.py` |
| swkbd adapter compile (Docker) | `python3 tools/check_switch_swkbd_compile.py` |
| These docs | `python3 tools/check_switch_docs.py` |

`check_switch_all.py` reports Docker-dependent checks as SKIPPED (with the reason) when the
Docker context is unusable; `--require-all` turns any skip into a failure. Any "SKIPPED" text a
check prints is surfaced in the table. The aggregate runs `check_platform_guards.py --base
<git merge-base HEAD main>`, so on plain Linux its row reads `PASS (7 identity checks SKIPPED,
not verified)` (the count is the number of Task 6 migrated host files changed since the base:
core.c, sims2_cheats.c, sims2_touch.c, sims2_settings.c, sims2_normalmap.c, sims2_shaderasm.c,
d3d9_shader.c; memory.c changes on purpose for guest_mem and is not identity-compared): the raw-guard scan
passes but the identity comparison could not preprocess the files, so identity coverage is NOT
verified. If no merge-base can be determined the check runs without `--base` and the row carries
`identity checks NOT run; not verified`. Files added after the base are not compared.

## GLES renderer spike

Status: **spike, not playable**. The standalone renderer NRO links the native GLES backend,
the D3D9 front end and the patched MojoShader sources against switch-mesa. It calls the
guest-facing COM methods using a bounded probe arena and thunk dispatcher. It uses a libnx
window and the inline renderer path, with the game's optional services disabled.

Build with `python3 tools/build_switch.py --source render --target sims2_switch_gles`.
Run the Dockerised emulator against the resulting NRO with `--marker SIMS2_SWITCH_GLES_FRAME_OK`.
The marker requires a successful EGL swap and an exact match of three samples from the D3D9
render target after presenting. The build, pixel verifier and evidence labels are covered by
`tools/check_switch_gles_*.py`. See [ADR 0005](../adr/0005-switch-gles-bringup-facts.md)
for **EMULATOR-ONLY** results and remaining gaps.

## Java layer port (input and in-game logic)

Status: **spike, not playable.** The Android Java in-game layer is being ported to pure C under
`switch/app/` (C only, rules in [switch-java-port-rules.md](switch-java-port-rules.md)). The
component-by-component parity tables, owner decisions and spec mismatches are in
[switch-java-port-map.md](switch-java-port-map.md).

Ported and host-tested (system `cc`, fake clocks, fake file system, scripted text input): input
frame model, touch recogniser (TouchLayer), pad mapper with docked pointer acceleration
(GamepadLayer), world target menu layout (WorldTargetMenu), cheat commands and text input
(CheatCommands), preferences with one profile per mode plus userProps.xml display settings
(GamePreferences), neighbourhood recovery (NeighborhoodRecovery).

Only compile-checked (devkitA64, Docker): the libnx swkbd adapter.

### Host layer and app-layer probe (`switch/host`, `switch/app.mk`, `switch/app_probe`)

`switch/host/` holds the adapters between `switch/app` and the runtime: HID snapshot to
`input_frame` (`hid_snapshot.c`, libnx reader `hid_libnx.c`), the input bridge that turns recogniser
and pad events into runtime calls with the same filters as the Android JNI entries
(`input_bridge.c`, `view_fit.c`), the real-runtime binding `runtime_input_port_host.c`
(`void_input_*`, `s2_touch_*`), and POSIX file system, SHA-256, UUID, clock and random adapters.
`switch/app.mk` (included by `switch/Makefile`) builds `switch/app` plus `switch/host` into the
app-layer probe NRO: `python3 tools/build_switch.py --source app_probe/src --target sims2_app_layer`.

Evidence (EMULATOR-ONLY, Ryujinx 1.3.31, not hardware, not the game): the probe NRO ran the real
libnx HID read, clock, random, SD-card file round trip, SHA-256 test vector and the scripted
touch/pad scenarios, and printed `SIMS2_SWITCH_APP_LAYER_OK ea178f82`. The first emulator run failed
at the file stage (`make_directories` did not create the root); that bug was reproduced by a host
test and fixed. Host checks: `python3 tools/check_switch_host_layer.py`.

NOT RUN: the game-level gate. `runtime_input_port_host.c` is only syntax-checked against the runtime
headers; it is not linked into the game NRO and the game does not run on the emulator yet, so the 60
JNI-equivalent entries are **not yet "used"** by gameplay. Real touch input, controller input and
swkbd were not exercised (the emulator injected no input: `touches=0 buttons=0x0`). UNVERIFIED:
swkbd inside the homebrew takeover, touch density, fling curve, acceleration and pointer constants,
and the neighbourhood-recovery adapters on the emulator (host-tested only).

## Known gaps (NOT verified)
- Behaviour change (Android/Linux 64-bit, 4 KiB host pages): MEM_DECOMMIT of a mapped file view
  (VirtualFree on a MapViewOfFile range) is now refused with ERROR_INVALID_ADDRESS. Before, it
  succeeded (MADV_DONTNEED + PROT_NONE, the view stayed attached and re-read the file on
  recommit). `guest_mem_decommit` remaps anonymous memory, which would detach the view, so the
  4 KiB path now matches the existing 16 KiB path and Win32 VirtualFree(MEM_DECOMMIT) on views.
  ARM32 is unchanged. The heap page release is unchanged: one MADV_DONTNEED via `guest_mem_reset`.
- M2 spike, not playable: the Switch NRO prints markers only; no gameplay, performance or
  compatibility claims. The window self-test reaches `SIMS2_SWITCH_WINDOW_OK` in the emulator
  (EMULATOR-ONLY; see the ADR 0002 emulator rows) and the hardware gate is PENDING OWNER (ADR 0003);
  window placement and code-memory availability on real firmware are NOT verified.
- The emulator run used a **third-party** Ryujinx build (pinned by SHA-256); the owner must vet
  its provenance. Eden was not evaluated; exit 4 (emulator exits without marker) was not
  reproduced; no firmware was installed; real Switch hardware was not tested.
- Device `adb` run of `check_heap_release` was NOT verified; real 16 KiB-page hardware was NOT
  verified (only simulated 4 KiB and 16 KiB fixtures).
- Android NDK and desktop builds were NOT verified in the Linux environment (missing NDK and
  `pefile`; `build_desktop.py` fails in an unrelated step).
- Platform-guard identity checks are skipped on plain Linux (host headers and `__aarch64__`
  model unavailable), including `d3d9_shader.c` which also lacks the mojoshader header.
- No game data, keys or firmware are shipped or referenced: they are user-supplied, mounted
  read-only and never committed.

## Audio spike

The Switch PCM mixer passes the host check. The audout probe returned 4,096 frames in each of three EMULATOR-ONLY runs. A second EMULATOR-ONLY probe exercised the Switch replacement for the guest audio ABI with a synthetic producer. Game audio and physical output are UNVERIFIED. [Audio facts](../adr/0006-switch-audio-facts.md)

## Runtime input spike

The input session processes libnx HID snapshots per frame and uses operation
mode to pick a control profile. The replay probe linked the JNI-equivalent
adapter against signature-checked counting fakes and produced the same result
in three EMULATOR-ONLY runs. The keyboard probe reached applet creation and
timed out waiting for completion. [Input integration and fixture format](switch-java-port-map.md#runtime-input-probe-and-replay)
