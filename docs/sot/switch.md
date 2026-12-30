# Nintendo Switch port: source of truth

Status: **experimental** (owner's wording, 2026-12-30). The M3 NRO runs the game on the one console it was tested on: logs of
December 2026 show play inside a lot (61 active minutes in the longest run) and a clean exit, with crashes still
open ([errors](emulator-errors-todo.md)). The build with upstream 0.7-dev has not run on a console. The sections below that say
"spike, not playable" record the milestone they describe (M0/M1 scaffolding, M2 window spike, M3 host runtime spike).
Every emulator result is **EMULATOR-ONLY** (pinned third-party Ryujinx, `SoftwarePageTable`
mode, svc fidelity unverified) and is never a hardware result. The hardware gate is **PENDING
OWNER**. Nothing here claims gameplay, performance or compatibility. Design intent lives in the
[design spec](../superpowers/specs/2026-12-03-nintendo-switch-port-design.md) and the
[launcher spec](../superpowers/specs/2026-12-03-switch-launcher-design.md); the delivered scope is
in the [M0/M1 plan](../superpowers/plans/2026-12-03-nintendo-switch-m0-m1.md).

## Architecture summary
- **Cores and threads (requirement)**: the console gives an application 3 cores; the guest runs one thread
  at a time under the machine lock, so every other duty (render, file write-back, input, linking) must run
  on host threads, and no host thread may wait on the guest thread from the guest thread. Using every core
  efficiently is a standing owner requirement: [switch-cpu-cores.md](switch-cpu-cores.md), ADR 0011.
- **Platform macros** (`android/host/platform.h`): exactly one of `__ANDROID__`, `__SWITCH__`,
  `VOID_DESKTOP_TEST` must be defined (none or several is a compile error). It exposes
  `VOID_PLATFORM_IS_ANDROID`, `VOID_PLATFORM_IS_SWITCH`, `VOID_PLATFORM_IS_DESKTOP`; `host.h`
  includes it first and Android-only guards in the host sources use these macros.
- **Guest address space**: guest 32-bit addresses map into a 4 GiB window at `VOID_GUEST_BASE`
  (`ADDR(va) = (uint32_t)va + VOID_GUEST_BASE`). Android and desktop: the compile-time constant
  `0x2000000000`. Switch: a runtime value, `g_void_guest_base` (`-DVOID_GUEST_BASE_RUNTIME`, an `#error`
  off Switch), chosen by `svc_port_libnx.c` inside the ASLR region outside alias, heap and stack, and set
  by `guest_mem_reserve(NULL, span)` (ADR 0002, Task 15). The fixed `0x2000000000` is outside the
  emulator's 36-bit space. Backing uses code memory (`svcCreateCodeMemory` +
  `svcControlCodeMemory(MapOwner)`): one code-memory object per page in the M2 backend, per 2 MiB
  chunk after M3 Task 5 (chunk-granular reset, a contract deviation, owner approval recorded in ADR 0004); `svcMapPhysicalMemory` fails with
  InvalidState and `svcMapMemory` only reaches the 1.9 GiB stack region (emulator probe).
- **guest_mem** (`android/host/guest_mem.h`, POSIX implementation `guest_mem_posix.c`):
  `guest_mem_reserve/commit/decommit/release/map_file/page_size`; `memory.c` routes its raw
  `mmap`/`munmap`/`mprotect`/`madvise` calls through it on the 64-bit non-segmented path.
  Known gaps: no partial release (sub-range frees must decommit; release only for teardown);
  no per-page protection query (`memory.c` keeps its own page state); host pages larger than
  the 4 KiB guest page are not expressed; decommit zeroing holds at host-page granularity;
  the segmented ARM32 path is not covered (reserve rejects span 0). The Switch backend is
  `switch/platform/guest_mem_switch.c` (see the M2 and M3 entries below).
  If a chunk unmap fails, its pool slot and live-handle accounting stay allocated so a later
  decommit can retry; failed rollback unmaps are logged and retained. Host tests inject EIO;
  this does not establish the behavior of a console SVC failure.
- **page_pool** (`switch/platform/page_pool.[ch]`): portable model of how Switch guest memory
  will be backed, mapping virtual pages inside the window to a bounded pool of backing pages
  (sorted array plus free-index stack, O(log n) range validation, all-or-nothing map/unmap,
  not thread-safe). It is host-testable; `guest_mem_switch.c` drives it through the `svc_port`
  seam implemented by `svc_port_libnx.c` (libnx, compile-checked under devkitA64).
- **Memory mode**: target is title-takeover (full memory; `hipotese, nao medido` — Applet vs Title Takeover RAM limits have not been measured on hardware).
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
- **M2 gate status**: the M2 emulator gate ran and passed in the emulator only (three runs, a
  180 s soak, and one run of the linked 131 MB NRO; ADR 0002 "Emulator results (EMULATOR-ONLY)").
  The hardware gate stays PENDING OWNER. The linked `sims2_m2.nro` has host-runtime stubs, the
  generated code is linked but never executed, and the real game does not run.
- **M3 spike, not playable** (specs: [design](../superpowers/specs/2026-12-04-switch-m3-host-runtime-design.md),
  [plan](../superpowers/plans/2026-12-04-switch-m3-host-runtime.md), facts and gate rows:
  [ADR 0004](../adr/0004-switch-m3-host-runtime-facts.md)):
  - `switch/compat` (shim layer): headers first on the include path fill POSIX gaps (`include/`),
    portable shims (`compat_mman.c`, `compat_uio.c`, `compat_process.c`, `compat_posix_gaps.c`,
    `compat_wrappers.c`) are host-tested with `cc`; only `compat_nx.c` touches libnx.
  - `switch/runtime`: `void_log` sink and milestone markers via `svcOutputDebugString`
    (`switch_milestone.c`), exception hook, platform and zip-mount stubs.
  - `switch/m3/src`: the NRO entry; it binds the backend (4 to 8 code-memory chunks of 256 MiB, sized at boot from the free heap, 1024 to 2048 MiB; `switch/platform/backing_config.h`, ADR 0012), reports the default 1280x720 nwindow as the screen size (`void_android_screen_size` in `switch/runtime/switch_platform.c`; before, the host kept its 2780x1264 Android default), starts a 64 MiB game thread and calls
    `void_game_main` with `sdmc:/switch/sims2/...` paths. `android/` has only
    `VOID_PLATFORM_IS_SWITCH` guarded edits, covered by `tools/check_switch_m3_identity.py`.
  - Chunked backing: 256 MiB code-memory chunks (4 to 8 per boot, `pool_plan.h`), one kernel object per mapped
    chunk, a handle budget equal to the pool's chunk count (at most 8: Atmosphere 1.12.2 keeps 10 `KCodeMemory`
    objects), contents kept on re-commit. New guest address ranges are placed inside chunks that are already mapped
    before a new one is opened, and below 0x80000000 before above it (`va_policy.h`, `android/host/memory.c`, Switch
    only; E17 below). Decommit and reset return
    memory only at chunk granularity (contract deviation; owner approval APPROVED 2026-12-04, ADR 0004; sizes:
    ADR 0012).
  - The physical-console run failed to commit the 18.99 MiB `Sims2EP9.exe` image. Host reproduction
    showed that `guest_mem_switch` masked provider errors as `ENOMEM`; it now preserves the errno and
    sends the raw libnx SVC result plus chunk/budget counters to the marker/file-log sink. The range
    itself needs 10 chunks, below the configured 384-handle limit, but the old log has no live/free
    counts; the actual hardware cause remains UNVERIFIED pending a current-NRO console rerun. See
    [hardware gate results](switch-hardware-gate-results.md).
  - `generated` objects come from the same patched sources as Android (`build_android.override_source()`).
  - sdmc workflow: the owner supplies a directory laid out as `EP9/TSBin/Sims2EP9.exe` and `ijl15.dll`;
    the runner mounts it read-only with `--sdmc` (stat-only validation, never read or printed). The
    PE images are read from `sdmc:` at run time and never baked into the NRO. Keys only via `--keys`.
  - UTC offset 0: `switch_utc_offset_seconds` returns 0; owner acknowledgement still PENDING OWNER.
  - M3 gate rows (all EMULATOR-ONLY, pinned third-party Ryujinx): probes measured (ADR 0004 "Probe
    results"); the emulator gate reached the guest entry point `0xA08248A3` in three identical runs
    (13 peak chunks, `stack_sz=67108816`) but printed **no** `SIMS2_SWITCH_STOP` line before the
    600 s timeout (exit 3), last `HOST_STAGE` `machine_enter`, last import `MapViewOfFile` (Task 15,
    kept as history). Gate ruling 2026-12-04: the M3 end point is the first present. At `b526f5d` the
    game prints `SIMS2_SWITCH_FIRST_PRESENT frame=1` in three of three fresh runs (exit 0, NRO
    `18ae5f08...`), with the stored game ZIP mounted read-only (`--zip`, index from
    `tools/build_switch_zip_index.py`, never extracted). EMULATOR-ONLY; frame content and anything after
    the first frame are not verified. **Present honesty caveat (`android/render/s2r_core.c:788-794`,
    `android/render/s2r_gles.c:2321-2405`):** `s2r_present()` calls `be->present()` (`gl_present`,
    which returns `void`) and then calls `void_android_frame_presented()` unconditionally—even if
    `gl_present()` returned early (`EGL_NO_SURFACE` / missing backbuffer at `s2r_gles.c:2321-2329`)
    or `eglSwapBuffers()` failed (`s2r_gles.c:2392-2402`). Thus `SIMS2_SWITCH_FIRST_PRESENT` and
    `SIMS2_SWITCH_PRESENT frame=N` only prove `s2r_present()` was called, NOT that `eglSwapBuffers`
    succeeded or a visible frame was produced. No hardware run exists (ADR 0003 PENDING OWNER).
  The present hook emits `SIMS2_SWITCH_PRESENT frame=N` at 2, 10, 30, 60, 120 and each
  multiple of 300. The runner accepts `--hold-after-marker SECONDS` to keep collecting
  emulator output after the marker; its default remains zero. These markers do not validate pixels
  or swap success (proposed fix: return swap status from `be->present()` and emit
  `SIMS2_SWITCH_PRESENT_FAIL` on early return or `eglSwapBuffers`/`glGetError` failure).
  Opt-in `[debug] frame_stats = true` samples the window framebuffer at presents 30, 120, 600,
  1800 and 3600: it scales to at most 64×36 pixels and reports nonblack and distinct RGB counts and an FNV-1a
  hash over RGBA bytes. `w` and `h` describe the window, not the sample. The default is false;
  a GL readback failure is reported as `error=gl`. If EGL reports zero surface dimensions, the
  GLES presenter falls back to the Switch window seam dimensions before drawing and capture.
  Opt-in `[debug] async_link = true` (default false; the launcher exports `S2_ASYNC_LINK=1`, which the compat
  `__system_property_get` turns into `debug.s2.asynclink` unset) lets the renderer link GL programs on up to
  three background threads. Switch-mesa's EGL config has no pbuffer, so those contexts are surfaceless
  (`EGL_KHR_surfaceless_context`), and the first linker makes a probe shader whose source text the render thread must read back
  (an id match is not enough: unshared namespaces collide) before any job is queued; otherwise the linkers are stopped and programs link on the
  render thread (one log line says why). Emulator-only evidence; the console effect is UNVERIFIED and the
  option stays off while the ams.mitm abort is being isolated.
  Opt-in `[debug] frame_profile = true` (default false; the launcher exports `S2_FRAME_PROFILE=1`) turns on the
  port's own slow-frame logs, which otherwise need an Android `userdata-qa-*` folder: `[s2r-frame]` (game cpu,
  machine wait, render cpu, waits, draws, uploads, programs linked, shaders translated) and `[s2r-gl-time]` (wall
  time of the GL backend's uploads, draws and previous present against the rest of the frame), for every frame
  over 100 ms. Use wall time: in the emulator the thread CPU clock can exceed the frame itself. It is the way to
  say what the port costs per frame on the console; the owner turns it on in `sims2.ini` for a hardware run.
  Opt-in `[debug] calib_marks = true` (default false; `S2_CALIB_MARKS=1`) draws, over every frame, an 8x8 square in each
  window corner (top-left red = the origin), orange 4x24 px ticks every 120 window pixels on the top and left edges, a
  magenta frame on the window edge and a cyan frame on the fit rectangle. `tools/calib_marks.py SCREENSHOT.png --game X Y`
  reads origin and scale from the ticks (the emulator window is larger than the 1280x720 Xvfb, so corners alone are not
  enough) and prints the panel pixel an input-script touch needs. Measured in the emulator (job 9fc4bc): window 1305x734
  px on the screenshot, origin (14,35), scale 0.6797, so the neighbourhood Play button is panel (611,514). EMULATOR-ONLY.
  This diagnostic is not evidence of a menu
  or of console behavior until an actual run is recorded.
  Opt-in `[debug] thread_profile = true` (default false; the launcher exports `S2_THREAD_PROFILE=1`; R1 of
  [switch-cpu-cores.md](switch-cpu-cores.md)) logs one `[thread-profile]` line every 2 s (more lines when the threads
  are many) with each thread's name, the cores it ran on and its share of one core, for example
  `[thread-profile] 2.0 s | game: core0 61% core1 3% | t+0x1234#3: core1 38% | idle 5`; threads under 1% are only
  counted. It reads `svcGetInfo(InfoType_ThreadTickCount)` (firmware 13.0.0+, the deprecated id before that) for every
  thread, per core and in total, against `armGetSystemTick`; `other 12%` is what the total counted beyond the cores.
  A kernel that does not count ticks per core shows only `other`: the Ryujinx emulator does (job
  `20261206-154722-ea0656`, EMULATOR-ONLY), and Atmosphere's mesosphere returns 0 from `KThread::GetCpuTime(core)` with
  the note that only debug kernels track per-core ticks (VERIFIED-SRC, `libmesosphere/include/mesosphere/kern_k_thread.hpp`),
  so the retail console is expected to do the same (INFERRED): there the per-thread total is the measure and the core split
  probably will not appear. The first `[thread-profile] start | ...` line gives the thread count, the info id
  that worked, the firmware and the offset of one known function, to check the `t+0x...` names against
  `sims2_m3.map`; if the first read fails the log says `[thread-profile] unavailable (rc=0x...)` once and the profile
  stops. Threads are found by `-Wl,--wrap=pthread_create` in the M3 link (a direct call of the real function while the
  key is off) plus `main`, `game` and `input`, named in `main.c`; a thread made straight with `threadCreate` is not
  listed. It stops after 900 windows (at most about 1 MiB of lines) so that the profile cannot take over the
  rolling file log. The pure core is host-tested
  (`switch/tests/thread_profile_check.c`) and so is the glue against a libnx stand-in
  (`switch/tests/thread_profile_glue_check.c`, via `python3 tools/check_switch_thread_profile.py`); what the console
  accepts (the info ids, the tick unit, `_start` as the image base) is UNVERIFIED.
  - M3 bring-up iterations (EMULATOR-ONLY, ADR 0004 "M3 bring-up iterations"):

    | iteration | last import / stage | cause | fix commit |
    |---|---|---|---|
    | 1 | `MapViewOfFile` (blocked, progress frozen) | private view `pread` straight into code-memory window pages (type 0x15); fs IPC rejects it (`InvalidCurrentMemory`) and the read never returns | `bb68058` heap bounce buffer in `guest_mem_map_file` |
    | 2 | `IDirect3D9::CreateDevice` (3 identical runs, exit 4) | `s2r_init`: no RGBA8888 OpenGL ES 3 window config; `_exit(1)` without a STOP line | none: first D3D9 device creation reached, renderer work is elsewhere |
    | 3 | renderer start | merged main's GLES renderer, window seam on the default NWindow; silent guest fatal | `aad2faf`, `6432b45`, `120cdd5` |
    | 4 | renderer start | `STOP fatal` Libnx NotInitialized made visible (`--wrap=fatalThrow`) | `e478aec`, `0738f27` |
    | 5 | renderer start | `consoleInit` held the default NWindow; mesa's `nwindowConfigureBuffer` failed | `101c989` |
    | 6 | `STOP guest-exit -1` after `MessageBox("")` | renderer up; no game data on sdmc | `bf2240d`, `7c776ef`, `e685c0a`, `b526f5d` (stored ZIP via zipmount.c) |
    | 7 | `SIMS2_SWITCH_FIRST_PRESENT frame=1`, 3/3 runs | - | - |

    Bring-up diagnostics stay in the NRO: `SIMS2_SWITCH_TRACE` lines and a heartbeat
    `SIMS2_SWITCH_PROGRESS` line (`switch/runtime/switch_trace.[ch]`, `tools/check_switch_m3_trace.py`).
  - Android NDK identity: NOT RUN. `tools/check_switch_m3_identity.py` is a desktop-stand-in
    preprocessed identity check only; it is not an NDK build and not a pass for Android.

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
| Test queue worker (host) | `python3 tools/check_tq.py` |
| M2 window facts vs pinned libnx | `python3 tools/check_switch_m2_facts.py` |
| M2 placement and Switch guest_mem (host) | `python3 tools/check_guest_mem_placement.py`, `python3 tools/check_guest_mem_switch.py` |
| M2 svc adapter and platform compile (Docker) | `python3 tools/check_switch_m2_compile.py` |
| M2 probe, self-test, heartbeat | `python3 tools/check_switch_m2_probe.py`, `check_switch_m2_selftest.py`, `check_switch_m2_heartbeat.py` |
| M2 real generated code and full link (Docker) | `python3 tools/check_switch_m2_generated.py`, `python3 tools/check_switch_m2_link.py` |
| M2 hardware gate pre-registration | `python3 tools/check_switch_m2_hardware_gate.py` |
| M3 compat shims, paths, memory paths (host) | `python3 tools/check_switch_compat_mman.py`, `check_switch_compat_process.py`, `check_switch_compat_wrappers.py`, `check_switch_m3_paths.py`, `check_switch_m3_memory_paths.py` |
| M3 identity (desktop stand-in), sweep, milestones, boot | `python3 tools/check_switch_m3_identity.py`, `check_switch_m3_sweep.py`, `check_switch_sweep_header_digest.py` (the sweep's object cache key covers every file a runtime source includes), `check_switch_m3_milestones.py`, `check_switch_m3_boot.py` |
| M3 patched generated build and link (Docker) | `python3 tools/check_switch_m3_generated.py`, `python3 tools/check_switch_m3_link.py` |
| M3 probes and facts | `python3 tools/check_switch_m3_probe.py`, `python3 tools/check_switch_m3_facts.py` (RED until the emulator rows are real), `check_switch_m3_emulator_rows.py` |
| M3 emulator run (needs `--keys`, `--sdmc` with `game.zmi`, `--zip`) | `python3 -I tools/build_switch_zip_index.py --zip <ZIP> --out <DIR>/game.zmi`, then `python3 tools/run_switch_emulator.py --nro build/switch/m3/sims2_m3.nro --keys <DIR> --sdmc <DIR> --zip <ZIP> --timeout 180 --marker SIMS2_SWITCH_FIRST_PRESENT`; `check_switch_zip_index.py`, `check_switch_m3_zip.py` |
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

**Compile sweep object cache key** (found on 2026-12-11, while merging upstream 0.5.1-dev; the holes are older than that merge).
`header_digest()` of `tools/build_switch_runtime.py` is part of the cache key of every object the sweep compiles. It used to hash
only six of the nine include folders (`switch/platform`, `switch/render` and `switch/runtime` were missing) and only `*.h`, so
an edit to a header in those folders, to one of the eight `.inc` fragments in `android/host` or to the patched dlmalloc source
(all `#include`d by runtime sources) kept returning the cached result of the unedited file: a sweep of 114 sources that ends in
about a second is a cached result, not a compile. `HEADER_FOLDERS` now lists all nine folders and `digest_paths()` also lists
the `.inc` fragments and that source. `tools/check_switch_sweep_header_digest.py` fails when an include folder is missing
from the digest and when a file a runtime source can include (a textual scan of the quoted `#include` lines, every `#if` branch
taken) is not hashed. The one stale result seen was a cached failure on the merge branch; whether an earlier sweep on `main`
was ever served a stale object is not known (the objects of earlier runs are gone).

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

NOT RUN: the three-run game-level emulator gate. `runtime_input_port_host.c` and the M3 game input
session now compile and link into the game NRO, but the owner unplugged the private game ZIP before
the emulator jobs could run; those runs are **NOT RUN**, not passes. Real touch input, controller
input and swkbd were not exercised. UNVERIFIED: swkbd inside the homebrew takeover, touch density,
fling curve, acceleration and pointer constants, and the neighbourhood-recovery adapters on the
emulator (host-tested only).

### Controller camera: right stick orbits, D-pad pans (owner decision 2026-12-09) — host-tested, device UNVERIFIED

Same mapping in Handheld and Docked, Joy-Con or Pro Controller (spec:
[2026-12-09-switch-controller-camera-design.md](../superpowers/specs/2026-12-09-switch-controller-camera-design.md), plan:
[2026-12-09-switch-controller-camera.md](../superpowers/plans/2026-12-09-switch-controller-camera.md)). It is a deliberate
deviation from `GamepadLayer.java` (rows P15 to P19 and P38 to P41 of [switch-java-port-map.md](switch-java-port-map.md)).

| Input | Does |
|---|---|
| Right stick X / Y | orbit: X turns the camera (yaw), Y tilts it (pitch); clicking the stick (R3) centres the camera on the active Sim, see the speed and centring section below |
| D-pad held | pans the camera in 8 directions, speed ramps like the pointer; over a list the D-pad keeps scrolling |
| D-pad press | still one scroll notch (150 ms debounce) |
| ZL / ZR | zoom (unchanged). L / R no longer turn the camera: they change floors (next section) |

`pad_mapper` emits `PAD_EVENT_DPAD_PAN` (pointer position and the pan step); `touch_recognizer_controller_pan` drops it when a
finger is down, when input is blocked or when the pointer is over a list (`TOUCH_KIND_LIST_MASK`: drag-scroll list, native
scroll list, catalog), and otherwise emits the same `TOUCH_EVENT_CAMERA` the old right-stick pan used, so the runtime's context
filter (TOWN, LIVE, BUY, BUILD) still applies. The "over a list?" answer is a round trip to the game thread, so it is cached
while the pointer stays within 0.02 of the view and the pan goes on (gap under 100 ms). Checks: `check_switch_pad_mapper.py`,
`check_switch_touch_recognizer.py`, `check_switch_host_layer.py` (the `handheld_pad` probe drives the whole path with the fake
runtime port). The speeds (`PAD_CAMERA_TILT_RATE`, `PAD_DPAD_PAN_RATE`) are INFERRED and need tuning on the console.

Console: build `35f01cc` (NRO sha256 `419e77fd...`, merged into `main` as `89ea70f`) was copied to the SD on 2026-12-09 at the
owner's request, with a byte-identical readback; the owner's verdict on the controls is pending (UNVERIFIED).

### Controller buttons: Plus Options, Minus pause, L/R floors (owner decision 2026-12-09) — host-tested, device UNVERIFIED

Same buttons in Handheld and Docked, Joy-Con or Pro Controller (spec:
[2026-12-09-switch-controller-buttons-design.md](../superpowers/specs/2026-12-09-switch-controller-buttons-design.md), plan:
[2026-12-09-switch-controller-buttons.md](../superpowers/plans/2026-12-09-switch-controller-buttons.md)). A deliberate deviation
from `GamepadLayer.java` (rows P18, P24 to P27 and P42 to P44 of [switch-java-port-map.md](switch-java-port-map.md)).

| Input | Does |
|---|---|
| Plus | opens the game's Options (key F5) from Town, Live, Buy or Build; with Options open it closes them like B (F1, F2, F3 or Escape by the mode it was opened from) |
| Minus | pause (key P); not sent while a text field has focus |
| L / R | one floor down / up (PageDown / PageUp, the keys of the three-finger swipe), only in Live, Buy or Build |
| Y, R3 | game speed and camera centring, added on 2026-12-10 (next section) |

Each press is one event (no repeat while held). `pad_mapper` emits `PAD_EVENT_OPTIONS` and `PAD_EVENT_FLOOR`;
`touch_recognizer_controller_options` and `touch_recognizer_controller_floor` (`switch/app/touch_controller.c`) tap the key
only when the game context is exactly the allowed one, and never while input is blocked or a finger is down, so a dialog, a
text field, Create-a-Sim, a chooser or a loading screen never receives a stray F5 or PageUp. The settings and help events
that nothing handled on the Switch are gone (`bridge_ui` lost `settings_requested` and `help_notice`). Checks:
`check_switch_pad_mapper.py`, `check_switch_touch_recognizer.py`, `check_switch_host_layer.py` (the `handheld_pad` probe drives
the whole path).

UNVERIFIED and INFERRED: that F5 opens the Options panel comes from the comment at `TouchLayer.java:266` and from a web search
that reports EA's Legacy Collection control guide listing F5 for the Options panel (that page was not opened, its fetch timed
out); no emulator or console run has pressed it. Not done: rotating the object being placed with L/R (the Java does it with
L1/R1); it needs the object tool, which is not ported (rows S27, X1, X7), so for now a catalog item probably cannot be
dropped with the pad at all (read from `tap_qualifies`, not tested).

### Controller buttons: Y game speed, R3 centres the camera (owner decision 2026-12-10) — host-tested, device UNVERIFIED

Same buttons in Handheld and Docked, Joy-Con or Pro Controller (spec:
[2026-12-10-switch-controller-speed-center-design.md](../superpowers/specs/2026-12-10-switch-controller-speed-center-design.md),
plan: [2026-12-10-switch-controller-speed-center.md](../superpowers/plans/2026-12-10-switch-controller-speed-center.md)). A
deliberate deviation from `GamepadLayer.java`, where Y paused and R3 was a tilt modifier (rows P17, P24, P45 and P46 of
[switch-java-port-map.md](switch-java-port-map.md)).

| Input | Does |
|---|---|
| Y | cycles the game speed Normal, Fast, Ultra, Normal (keys 1, 2, 3), only in Live |
| R3 (right stick click) | centres the camera on the active Sim (key Enter), only in Live |

Each press is one event (no repeat while held). `pad_mapper` emits `PAD_EVENT_SPEED` and `PAD_EVENT_CENTER`; the bridge hands
them to `touch_recognizer_controller_speed` and `touch_recognizer_controller_center` (`switch/app/touch_controller.c`), which
tap the key only when the game context is exactly Live and never while input is blocked or a finger is down, so a dialog, a
text field, Options, Create-a-Sim, a chooser or a loading screen never receives a stray 1, 2, 3 or Enter. The game cannot be
asked for its speed (the Java port read it only when a finger touched the time widget, row L10, whose overlay is not ported),
so the recogniser keeps the speed Y set last: the count starts at Normal, advances only when a key was really sent and goes
back to Normal when the tick sees Town or Create-a-Sim. Clicking the game's own speed buttons is not seen, so a press may
then repeat or skip a speed. Checks: `check_switch_pad_mapper.py`, `check_switch_touch_recognizer.py`,
`check_switch_host_layer.py` (the `handheld_pad` probe drives the whole path).

UNVERIFIED and INFERRED: the keys 1, 2, 3 and Enter come from a web search that summarises EA's Legacy Collection control
guide (the page was not opened, and the summary warned that EA's pages sometimes mix in The Sims 1 content); no emulator or
console run has pressed them, and the emulator never presses a button. Also INFERRED: that a lot starts at Normal speed and
that a speed key resumes a paused game. The console run has to answer those three; the verdict is the owner's.

Console: build `49924f8` (NRO sha256 `744fb544...`, merged into `main` as `5059621`) was copied to the SD on 2026-12-10 at about
19:27 at the owner's request: copy in 13 s, readback byte-identical, folder listing unchanged; the NRO it replaced (`419e77fd...`)
is backed up on the host (`tmp/switch-nro-backup/20261210-192746/`, log `outputs/switch_sd_copy/20261210-192746-speedcenter.log`).
That NRO does not contain the E19 exit fix below. The owner's verdict on Y and R3 is pending (UNVERIFIED).

## IPC buffer guard

Console runs end with the Atmosphère fatal `ams.mitm`, `std::abort() called (0xffe)`. Working cause (INFERRED,
**UNVERIFIED on hardware**; evidence in [ADR 0004](../adr/0004-switch-m3-host-runtime-facts.md#ipc-buffer-rule-and-the-amsmitm-abort-2026-12-06)):
the guest window is code memory (state CodeOut), which the kernel cannot map into a server for an IPC A/B/W buffer.
libnx puts `fsp-srv` in a domain, so every file read and write of the NRO is received by fs_mitm (ams.mitm). There a
failed receive makes the request vanish, and a pending cancel flag turns the next wait into the `Cancelled` that
`R_ABORT_UNLESS` aborts on. The fix lives in the port, not in ams.mitm
([spec](../superpowers/specs/2026-12-06-fs-ipc-buffer-guard-design.md),
[plan](../superpowers/plans/2026-12-06-fs-ipc-buffer-guard.md)):

- `switch/runtime/switch_ipc_guard.[ch]` (pure, host-tested by `python3 tools/check_switch_ipc_guard.py`): window
  predicate, chunked bounce read/write, thread-safe counters.
- `switch/runtime/switch_ipc_guard_libnx.c`: with `-Wl,--wrap=fsFileRead -Wl,--wrap=fsFileWrite
  -Wl,--wrap=svcSendSyncRequest` (M3 link only) data that touches the window goes through one 64 KiB bounce, and any
  other request that names the window in an A/B/W buffer is answered `0xD401` without being sent. Shared Android
  host code is untouched.
- Heartbeat line `SIMS2_SWITCH_IPC_GUARD tick=T bounced=N bytes=B refused=R first_cmd=0x.. first_addr=0x.. first_size=0x..`:
  `bounced>0` shows the file path ran; `refused>0` means another request still named the window (`first_cmd` is its
  CMIF command id); `tick` is `armGetSystemTick()` (19.2 MHz).
- Emulator proxy (EMULATOR-ONLY): the `SendSyncRequest() = InvalidCurrentMemory` lines of the Ryujinx log must drop
  to 0 for the same run that logged 253 008 of them (the job log holds the run twice: count one part, see test-queue.md).
- Console round (the verdict is the owner's): (1) move the old `atmosphere/fatal_errors/*` (and `atmosphere/fatal_reports/*`)
  aside so an old report cannot pass for a new one; (2) launch the kit NRO as before (title replacement, R held);
  (3) afterwards run `python3 tools/collect_hw_logs.py --sd <mounted_sd_root>`: it copies the logs and any Atmosphere fatal
  report and prints `GUARD:` (last `SIMS2_SWITCH_IPC_GUARD` line of `sims2-log.txt`), `FATAL:` (each report with its
  mtime and tick) and `READING:` (the row of this table that applies; it is a reading, not a console verdict):

  | last `bounced` | ams.mitm fatal | meaning |
  |---|---|---|
  | > 0 | none | supports the cause: the guard ran and nothing aborted |
  | > 0 | yes | refuted as the (only) trigger: the guard ran and the abort remains; next is the staged bisect |
  | 0 | yes | refuted for that run: the process died before any window I/O |
  | 0 | none | inconclusive: no window I/O happened yet |

  `refused>0` means another service still named the window: record `first_cmd`. The fatal report file name
  `report_<hex>.bin` is the system tick at the abort (VERIFIED-SRC: `ams_environment.os.horizon.cpp` sets
  `report_identifier = armGetSystemTick()` on the userland abort path, the same 19.2 MHz counter as `tick`), so
  `FATAL:` prints the seconds between our last guard line and the abort. Ticks restart at every boot: a report that is
  older than the last guard line (or more than 10 minutes later) is flagged as another boot, probably not this run,
  and, like a text report without a tick, it is listed but ignored by `READING:`.
- Timeline check (INFERRED, event order, not timestamps): in the emulator baseline the first window failure comes
  right after `SIMS2_SWITCH_HEARTBEAT 2` and 655 of them precede the line where the console log of run `005609`
  ends (`0 background program linkers`), so the console had already done window I/O before it died.

## Test queue
Slow jobs (Docker builds, emulator runs, check suites) are meant to go through the test queue
([test-queue.md](test-queue.md)) so they run one at a time, identical runs are cached and agents read a
pre-processed JSON result instead of raw logs. Start the worker with
`python3 tools/tq.py ensure-daemon`, then `python3 tools/tq.py submit KIND --arg KEY=VALUE --wait 300`.
Emulator results stay EMULATOR-ONLY and a job that did not run is NOT RUN, never a pass.
Claude Code, Codex and agy use it differently; the worker runs outside agent sandboxes. See
[Running under each CLI](test-queue.md#10-running-under-each-cli).

## Known gaps (NOT verified)
- Behaviour change (Android/Linux 64-bit, 4 KiB host pages): MEM_DECOMMIT of a mapped file view
  (VirtualFree on a MapViewOfFile range) is now refused with ERROR_INVALID_ADDRESS. Before, it
  succeeded (MADV_DONTNEED + PROT_NONE, the view stayed attached and re-read the file on
  recommit). `guest_mem_decommit` remaps anonymous memory, which would detach the view, so the
  4 KiB path now matches the existing 16 KiB path and Win32 VirtualFree(MEM_DECOMMIT) on views.
  ARM32 is unchanged. The heap page release is unchanged: one MADV_DONTNEED via `guest_mem_reset`.
- Identity checks: `tools/check_switch_m3_identity.py` is a separate desktop-stand-in check of the
  `android/` files M3 touched; Android NDK identity: NOT RUN (no NDK here), never a pass.
- M3 spike, not playable: in the emulator the game presents its first frame through the Switch GLES
  renderer (three runs, EMULATOR-ONLY); frame content, audio, input, gameplay, performance and
  compatibility are not claimed. On the console the owner's 2026-12-06 runs reached the neighbourhood
  selection screen without an Atmosphere fatal screen, but no control worked there and nothing past
  that screen is known ([switch-hw-run-20261206.md](switch-hw-run-20261206.md)); the hardware verdict is the owner's.
- Input on the console: the touch recogniser ran inside `d3d_present` on the game thread and waited for
  itself (`[touch-query] zero ... ms=500 done=0`); the fix (input pump thread, pad pointer in handheld)
  is merged in `main` (`a240372`), as is the USB mouse and keyboard feed (`85d50ca`); both are UNVERIFIED on the
  console. Run `hw-run-20261206-165800` (NRO `85d50ca`) showed touch reaching the game (8 touch events, one
  `[touch-query] zero`) while the owner reported the Joy-Cons dead; no log line said what the pad delivered. The
  next NRO logs it (`switch/host/pad_trace.{c,h}`): `SIMS2_SWITCH_INPUT pad state mode=... style=0x... attributes=0x...`
  (style 0 = libnx sees no controller for this process), the first non-zero button mask, the first stick push, and
  `SIMS2_SWITCH_INPUT error=frame status=N` for a rejected frame (up to 4). The host check `handheld_pad_check.c`
  drives a pad frame through `input_session` in handheld and docked mode (stick warp, A left click, X right click).
- Guest trap / E12 facts: the Switch-only state dump now includes the one-slot icall record, guest words at [0],
  [4], [0x23], [0x24], the page-table view of page 0, words around EBP, and the vtable slot `+0x14` of the
  object at `[ebp+0x0C]`. A Switch-only `A09B4D20` probe logs E12 resource-key dwords, RIID, temporary object/vtable,
  QueryInterface target, and AL on entry/return, with in-flight facts on trap; its QueryInterface observer checks
  RIID at `esp+0`, `esp+4`, and `esp+8`, and logs the matching slot; iotrace is flushed on trap.
  Implementation: `android/host/core.c`, `switch/host/trap_facts.{c,h}`, host check `trap_facts_check.c`.
  This is diagnostic instrumentation for the M2 spike and does not change guest behavior. The first console run
  with trap facts (`hw-run-20261206-184614`) showed `[ebp+0x5C]=0` and `FFFFFFFF` in guest page 0
  (`vm_readable_page0=0`); the new GetResource probe is still UNVERIFIED on console hardware. The 2026-12-07
  emulator run is EMULATOR-ONLY and is tracked in `emulator-errors-todo.md`.
- Failing opens: the same run spent 509 s on the intro-town loading screen with about 10 000 `open` per 2 s and no
  `close` or `read` (E13). CREATE_NEW failures (E13 lead, branch `create-new-diag`): each failing `CreateFile(CREATE_NEW)`
  for `Neighborhoods/E001/TempDBSegmentPackedFile_<n>.tmp` logs `[files] CREATE_NEW failed errno=... raw_result=0x...`
  (the Horizon Result from libnx `fsdevGetLastResult`, `switch/host/fs_probe_libnx.c`); the first failure also logs two
  control creates (`CREATE_NEW control ...`) and removes them again. Diagnostics only; UNVERIFIED on console.
  Run `hw-run-20261208` (NRO `1cd51a44`): every CREATE_NEW failed with `raw_result=0x00274002` (module 2 = FS,
  description 5024), the same-folder and `userdata/Temp` controls too. Atmosphere's `fs_results.hpp` has no name for
  5024; it falls in the FS `Unexpected` range 5000-5999, so Horizon reported an unexpected storage error, not a path
  or name error. Next NRO (this build): `[files] CREATE probe boot ...` (once, before the first guest create: a new
  name, an existing name with create only, a missing parent), `[files] CREATE tick probe ...` (every iostat tick, a
  create in `userdata/Temp`, logged only when its Result changes; removed 2026-12-08, see below) and `[files] reopen
  probe ...` (the Result of a failed block-cache reopen). Diagnostics only.
  Run `hw-run-20261208-124428` (NRO `c53dc5c2`): the boot probes worked (new name `0x0`; existing name `PathAlreadyExists`,
  FS 2; missing parent `PathNotFound`, FS 1), and the tick probe worked until the native descriptor count
  (`SIMS2_SWITCH_FS open=`, the M3 heartbeat in `sims2-log.txt`) reached 502. Then every create failed with `0x00274002`
  (FS 5024). The count was 21 until about 300 and rose through about 500 lazy opens (`M` lines, 499 distinct game
  `.package` files, flags `0x40002`) that the game keeps open. The `settings.dat` reopen error is `TargetLocked` (FS 7).
  The SD had 9.8 GB free. Candidate fix (`tools/check_switch_fd_cap.py` checks the wiring): `SWITCH_FD_CAP = 128`;
  `files_trim_descriptors` closes idle `.package` descriptors above the cap (no operation in flight, no duplicate, nothing
  buffered, never a readcache-backed path). A handle written since its last sync is synced before it closes, because the
  save, pause and exit syncs skip a handle with no descriptor. The next use reopens it through the lazy path without
  `O_TRUNC`, `O_CREAT` or `O_EXCL`. A release that fails leaves the handle open and it is not retried (`[files] handle cap kept <path> open`).
  `[files] handle cap live=… released=… reopened=…` is logged every 15 ticks. Run `hw-run-20261208-172641` (build `b0bfac1`, NRO `663b1953`; logs `tmp/switch-logs-after-run/20261208-172641/`) did not engage the cap. Every release failed with `I/O error` (480 attempts, `released=0` in every heartbeat), the count stayed at 502, the tick probe flipped to `0x00274002` at `live=502`, and `CREATE_NEW` failed to the end of the log. The release called `stat()` on the path first. libnx's `fsdev_stat` opens a regular file with `FsOpenMode_Read` (VERIFIED-SRC: `nx/source/runtime/devices/fs_dev.c`, read 2026-12-08), and every victim was a `.package` opened `RDWR` (481 lazy opens, flags `0x40002`). That the read-mode open is refused while the handle is open for writing is INFERRED: the logs show a refusal only for a write-mode reopen (`settings.dat`, TargetLocked, I/O error). Built as `4aef781` (NRO `d59f4afd…`, copied to the SD 2026-12-08 with a matching readback; the previous NRO `663b1953` is in `tmp/switch-nro-backup/20261208-173656/`). The release never touches the path now. A failed release logs its step (`flush`, `sync` or `seek`) and the raw Horizon Result: `[files] handle cap kept <path> open: release failed at <step> (…, raw_result=0x…)`. Console run `hw-run-20261208-184150` (build `4aef781`, NRO `d59f4afd…`; logs `tmp/switch-logs-after-run/20261208-184150/`) shows the cap working (VERIFIED-LOG). `open` stayed between 127 and 129 for all 949 heartbeats, the cap released 687 handles and reopened 243, and no release failed. The tick probe stayed at `0x0` to the end: it logs only on a change, and the cap line, written by the same tick, appears to the end. The only failed creates are 10 `CREATE_NEW failed errno=17` with `PathAlreadyExists` (FS 2). These are the game's own retries: it asks for a second temporary name within the same second, the time-based name `TempDBSegmentPackedFile_<t>.tmp` it has just created exists, and its next try, `<t-1>`, succeeds (`iotrace.log` lines 161260-161265). The intro-town screen closed after 179.6 s, where `hw-run-20261208-172641` failed creates until the log ended. A second loading screen followed and was still open when the log ended (E14 in [emulator-errors-todo.md](emulator-errors-todo.md)). `tools/iotrace_rename_handles.py` lists handles used after the game renames their file. It found none in this run (20 renames), so no released handle reopened a renamed path. After this run the owner asked to remove the tick probe: it created and deleted `userdata/Temp/void_probe_tick.txt` every 2 s. The iostat tick now only writes the handle cap line every 15 ticks (`void_files_switch_tick`). `tools/check_switch_create_new.py` fails if the probe comes back. The boot probes and the `CREATE_NEW` failure log stay.
  Earlier, `hw-run-20261206-191946` (before these lines) said: the next NRO logs `[files] hot open failure xN: win32=... path=...` once a path has failed
  50 and 5000 times (`switch/host/open_failures.{c,h}`, host check `open_failures_check.c`, call site in
  `create_file` behind `VOID_PLATFORM_IS_SWITCH`, 24 lines at most). Console run `hw-run-20261206-191946` printed none of these lines: the opens did not fail, so the
  cause of the 1.7 M opens (about 180 us each) is still unknown; the next diagnostic counts every open per path.
- Saves that rename over an existing file (E15 in [emulator-errors-todo.md](emulator-errors-todo.md)): libnx's `rename`
  passes the call to the FS service and never removes the target (VERIFIED-SRC: `nx/source/runtime/devices/fs_dev.c`
  `fsdev_rename`, read 2026-12-08); the service answers `PathAlreadyExists` (errno `EEXIST`). The port saves by writing
  a `.tmp` and renaming it over the old file, so on the console (`hw-run-20261208-184150`) and in every emulator SD card
  `registry.txt` stayed at its first save (274 B), each later save stayed in `registry.txt.tmp` (4143 B), and
  `sims2-log.prev.txt` kept the first rotated log. `switch/host/rename_replace.h` (header-only; host check
  `rename_replace_check.c` on a fake Horizon file system) renames the old file aside (`<name>.replace-old`), renames the
  new one in, then deletes the copy set aside. If the new one cannot take the name, the old one is renamed back, so a
  caller that deletes its `.tmp` after a failed rename loses nothing. Only a file replaces a file; names that differ only
  in case are refused. `host.h` maps `void_rename_replace` to `void_switch_rename_replace` on Switch (`files.c`; logs the
  first 8 `[files] rename replaced an existing file: …` and the first 16 failures with the Horizon result) and to `rename`
  elsewhere, so desktop and Android compile the same tokens (`check_switch_m3_identity.py`). Users: the registry (its load
  also restores a replace cut short: `[files] rename recovery …`), the program cache and its marker, the UI scale and
  minimal-options files, zip entry copies, the neighbourhood session marker, `MoveFileEx`/`ReplaceFile` with replace, the
  launcher's `write_atomic` and the file log rotation. On Switch a `MoveFileEx(MOVEFILE_REPLACE_EXISTING)` over a file
  the game holds open answers `ERROR_ACCESS_DENIED`, as Windows does. When `userdata/rename_selftest` exists (emulator SD
  card only, never on the console), three `MoveFileEx` cases run through `move_file_ex` before the first guest create
  (`[files] rename selftest …`). `tools/check_switch_rename_replace.py` fails on a bare `rename(` in any Switch source, and since 0.5.2-dev on a bare `chmod(` or
  `fchmod(` too (libnx answers `fchmod` with ENOSYS; section "Upstream 0.5.2-dev merged into main").
  `tools/rename_replace_run_report.py --label <run> --log <log> --userdata <dir> [--prev-log <sims2-log.prev.txt>]` gives a
  run's verdict (report in `tmp/rename_replace_run_report/<run>.txt`); on main's emulator SD card (old build) it says FAIL:
  `registry.txt` 274 B, `registry.txt.tmp` left, no replacement logged. Emulator run `20261208-205128-729f12`
  (EMULATOR-ONLY; NRO `71ca53a8…` built at `f66d29d`; the job's HEAD `6b0f595` differs only in
  `switch/render/probe_services.c` and a check, neither in the M3 NRO; SD card seeded with main's stale pair and
  `userdata/rename_selftest`) says PASS: the three self-test cases passed (replace a closed target `ok=1`; no replace
  flag `183`; target held open `5`), `registry.txt` was replaced at least 8 times (the log stops at 8) with no failure
  and ended at 4143 B, byte-identical to the stale `.tmp` (the game writes the same 27 keys at every boot), with no
  `.tmp` or `.replace-old` left. The log rotation cannot be seen in the emulator (the runner clears the logs before a
  run). The console build is NRO `e5d5a041…` (built at `ff9388e`, which also restores the game's last error after the
  self-test; staged in `tmp/switch-nro-staging/20261208-ff9388e-e5d5a041/`): emulator run `20261208-205921-2dad16` with
  that exact file says PASS again (3 of 3 cases, 5 replacements, no failure, nothing left behind; EMULATOR-ONLY).
  2026-12-09: that NRO was copied to the console SD over MTP (`gio copy`, 10.6 s) and read back byte-identical
  (sha `e5d5a041…`, 147018287 B); the NRO it replaced (`d59f4afd…`, build `4aef781`) is saved in
  `tmp/switch-nro-backup/20261209-115816/`. The SD still held the logs and the 274 B `registry.txt` plus 4143 B
  `registry.txt.tmp` of run `20261208-184150`, and has no `rename_selftest` flag. Console run
  `20261209-123838` (the owner's first run with that NRO, about 25 min, VERIFIED-LOG, `tools/rename_replace_run_report.py`
  says PASS): `registry.txt` 274 B -> 4143 B, no `registry.txt.tmp` or `.replace-old`, 8 replacements logged per log and no
  failure, `sims2-log.prev.txt` starts with `sha=4aef781` (rotation works); `[void] registry: 5 keys` was loaded, as
  expected for a first run (27 keys expected from the next run). The same run reached the neighborhood and a lot (in-game
  at about 1373 s) and ended with the out-of-memory abort recorded as E16 in `docs/sot/emulator-errors-todo.md`.
- E17, the mid-game crash that came back (`docs/sot/emulator-errors-todo.md`): a heap block above 2 GiB. What the evidence shows:
  the crash of 2026-12-10 21:31:52 (Atmosphere report `01796949115_010089a0197e4000`, build `49924f8`) logged
  `SIMS2_SWITCH_EXCEPTION desc=0x101 esr=0x92000005 ... far=0x277e860678 guest=0x5e860678` (a read of an unmapped guest address, VERIFIED-LOG),
  and the chunk map of that run shows the EXE chunk growing from 18.7 MB to 38.2 MB just before it (`c0=253380K c6=190268K
  c10=38176K`, VERIFIED-LOG): the guest heap had filled chunk 0, was in chunk 6 (`ijl15.dll`) and had started on the EXE's chunk
  (`0xA0000000`), whose image ends at `0xA120F000`. The faulting instruction is the `movsx` that reads the first byte of a
  name in `sub_A005F578` (VERIFIED-SRC, disassembly of the crashing NRO), which belongs to a D3DX constant table that is linked into the
  EXE (a function table at `0xA0E21638` whose slots 5, 6 and 8 are laid out like `ID3DXConstantTable::GetDesc`, `GetConstantDesc` and `GetConstant`; INFERRED from the layout). Its `GetConstant`
  returns the record pointer negated and its resolver takes a negative handle as a record and a non-negative one as a name
  (VERIFIED-SRC, lifted code). `0x5E860678` is `-0xA179F988` (mod 2^32), an address in the EXE's chunk 5.6 MiB past the end of the
  image: a record allocated above 2 GiB gave a positive handle, which was read as a string. The EXE is flagged large-address-aware, but this code
  was not written for pointers with the top bit set, and on Windows a heap grows from low addresses. INFERRED: the record came from
  the guest heap through `find_free`, which since E16 prefers mapped chunks, the EXE's among them (no log shows an allocation
  above 2 GiB; the new `[va] pick above 2 GiB` line will, if one ever happens). The same call chain was seen in the crash of
  2026-12-09 (E17, build `687caf3`, no exception line then). Fix (branch `e17-va-below-2gib`; host checks pass, the NRO and the
  device are UNVERIFIED): `va_policy_pick` tries below 0x80000000 first, mapped runs then runs the chunk budget can still map
  (`guest_mem_switch_range_fits_budget`), and goes above only when nothing fits there, so the EXE chunk is a last resort and the
  guest capacity is the pool minus the chunks the EXE, the DLL and the thunks pin, as before the E16 fix reached them. Top-down
  reservations are unchanged. Limit: the other code of the game that assumes pointers below 2 GiB, if any, is not known.
  Emulator runs of the fix (EMULATOR-ONLY, owner's zip, NRO `d41cc3c3…` of the integration branch `console-candidate`, build `4312ba8`, which
  holds this change; `userdata/mem_stress` placed in the emulator SD card of the worktree, removed afterwards). Stress of 1500 MiB, job
  `20261211-194038-bdf87e`: `reached=1500 failed=0`, mapped chunks at the peak `c0` to `c4` and `c6` full and `c10=18492K` (the EXE chunk
  untouched), no `[va]` line. The build before the fix (`b97fd63`, job `20261211-194038-aadb30`) in the same run filled `c10=260156K`, so the
  EXE chunk was in use by the heap, which is the placement E17 needs. Stress of 4096 MiB, job `20261211-194214-3c9c1e`: `reached=2020 steps=505
  failed=1` (`SVC_FAIL handle budget live=8`, the same 2020 MiB as the E16 run, so no capacity lost); the chunks `c0` to `c5`, `c6` and `c10` end full
  and the first eight `[va] pick above 2 GiB: base=A1210000 ...` lines (4 MiB steps from the first free address after the image) show the
  fallback firing only once nothing fit below (INFERRED from the chunk sizes: about 59 of the 505 steps, the 236 MiB free in the EXE chunk).
  A normal run without stress (job `20261211-193127-26c5c6`, frame 300) kept `c10=18492K` and logged no `[va]` line; its `sims2.ini` was a test file
  with three keys this build does not know (`SIMS2_SWITCH_INI ... unknown=3`, the graphics keys of a later branch), which does not touch memory placement.
  Console check still open:
  the `SIMS2_SWITCH_CHUNKS` lines of a long run must keep `c10` near 18.6 MB (the EXE alone) and show no `[va]` line, or one only late.
- E16, the first in-game console crash (`hw-run-20261209-123838`, VERIFIED-LOG, `docs/sot/emulator-errors-todo.md`): the
  8 x 128 MiB backing ran out (`SVC_FAIL handle budget live=8 need=1 budget=8`), the 4 MiB `HeapAlloc` failed and the
  game threw `std::bad_alloc`. The fix (merged as `9670db3`) changes three things: (1) `va_policy` picks guest address
  ranges inside already mapped chunks first (`tools/check_guest_mem_va_policy.py`); (2) chunks are 256 MiB, 4 to 8 of
  them, one `aligned_alloc` block each, the count chosen at boot so the host keeps 1024 MiB
  (`tools/check_guest_mem_pool_plan.py`); (3) the log shows what happened. EMULATOR-ONLY for the emulator runs below; on the console the owner
  reports (2026-12-09, OWNER-REPORTED, no log read yet) that build `687caf3` ran normally, somewhat slow. Reading the console log: `SIMS2_SWITCH_POOL chunks=N ... result=0`
  (N is the pool this console got; a retry line with a smaller N means the heap was fragmented), `SIMS2_SWITCH_HEAP
  heap_mib= total_mib= used_mib= arena_mib= in_use_mib= largest_block_mib= largest_pieces_mib=` (printed just before it: how
  much the heap can really give, which decides N), `SIMS2_SWITCH_CHUNKS
  c<window chunk>=<KiB committed> ...` (printed when the live chunk count changes, once a minute, and with every capacity
  failure), `[mem] ... host malloc` (includes the pool). Emulator (EMULATOR-ONLY): 8 chunks, 2020 MiB reached by the memory stress. A 256 MiB
  `svcCreateCodeMemory`/`MapOwner` object had not been measured on the console; the NRO of build `687caf3` (sha `7ba689ae…`) has been on the console SD since 2026-12-09 and the owner reports a normal run, so the console accepts it (INFERRED: the EXE chunk is a 256 MiB object; confirm with the log).
- Emulator memory stress (E16 check, EMULATOR-ONLY): with `userdata/mem_stress` on the emulator SD card (a MiB count,
  default 1536, at most 4096; never put it on the console) the host asks the guest allocator for that much in 4 MiB
  steps right after the modules load (so the chunks holding the EXE and the DLL are mapped as in the real game), logs
  `SIMS2_SWITCH_MEM_STRESS target= reached= steps= failed=` and `[mem-stress] peak ... mapped chunks: ...`, and frees it
  all before the game starts. `reached` tells how much guest memory the pool really gives (`switch/host/mem_stress.h`,
  `switch/runtime/switch_mem_stress.c`).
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

## CPU cores and threads (requirement)

Owner requirement (2026-12-06): the port must use all the cores and threads the console gives an application,
efficiently. The requirement, the thread inventory, the constraints (three application cores, one guest thread owns the
machine at a time), the console evidence so far and the acceptance steps are in [switch-cpu-cores.md](switch-cpu-cores.md).
Nothing is measured on hardware yet (**NOT RUN**).

## Audio spike

The Switch PCM mixer passes the host check. The audout probe returned 4,096 frames in each of three EMULATOR-ONLY runs. A second EMULATOR-ONLY probe exercised the Switch replacement for the guest audio ABI with a synthetic producer. The M3 integration now logs the first 16 `void_audio_*` calls as `SIMS2_SWITCH_AUDIO_CALL`, including the guest rate interval, selected 48 kHz stereo signed-16 output, requested/reserved region frames and committed frames. The backend reports its first successful audout buffer or null-sink fallback frame count. The null sink keeps the game's audio clock running as on Android; a stalled audout that holds its buffer for 200 ms falls back to it too, and `[debug] audio = false` forces it (see [Switch parity with Android](switch-android-parity.md#audio)). Real-game emulator results are **NOT RUN** until recorded in [ADR 0008](../adr/0008-switch-real-game-input-audio.md). Audible output, latency and hardware output remain UNVERIFIED. [Audio facts](../adr/0006-switch-audio-facts.md)

## Runtime input spike

The input session reads one libnx HID snapshot on every tick (see the input pump thread below), selects the active handheld/docked profile, and routes events through the
JNI-equivalent `void_input_*` and `s2_touch_*` boundaries. With `[debug] input_script
= true`, `input.txt` replays frame-indexed input through the same session; bounded
`SIMS2_SWITCH_INPUT_EVENT n=<count>` markers count runtime touch-boundary calls.
The input tick does not run on the guest game thread: `switch/host/input_pump.{h,c}` runs it on its own thread every 8 ms (replay mode ticks once per present), because the recogniser's "what is under this point" query waits for the game thread to dispatch a marker and called from `d3d_present` it waited for itself until its 500 ms timeout (console log `[touch-query] zero ... ms=500 done=0`, `docs/sot/emulator-errors-todo.md` E11; hardware effect UNVERIFIED). In both modes the left stick moves the pointer and A/X click; in handheld the touch screen is a second pointer.
The M3 runtime sweep defines `VOID_SWITCH_M3_GAME_INPUT` when compiling the game present path,
so the input frame hook is included in that Switch object. This is a build-level result; scripted
input reaching the real game remains subject to the emulator gate below.
The real-game emulator gate is **NOT RUN** until recorded in [ADR 0008](../adr/0008-switch-real-game-input-audio.md).
The keyboard probe uses scripted text from `input.txt` to finish headlessly. Real
swkbd applet completion on real hardware remains UNVERIFIED (`nao medido`). [Input integration and fixture format](switch-java-port-map.md#runtime-input-probe-and-replay).

### USB mouse and keyboard

The pump thread also reads a USB mouse and keyboard on every live tick (not while a scripted replay is still playing; live input starts after `SIMS2_SWITCH_INPUT_SCRIPT done`), in handheld and docked mode: `switch/app/desktop_input.{h,c}` ports `android/app/src/org/sims2/port/DesktopInput.java` as a pure module, `hid_libnx.c` reads `hidGetMouseStates` and `hidGetKeyboardStates` (initialised on the first read), `hid_snapshot.c` turns the raw read into one frame, and `input_bridge_desktop.c` sends it to the runtime with the guards of `nativeMouseMove` (relative), `nativeMouseButton`, `nativeMouseWheel` and `nativeKey`. Buttons are left, right, middle; a press first releases a finger gesture that owns the cursor. Keys map USB HID usage ids to the Windows virtual keys of `DesktopInput.virtualKey()` (letters, digits, F1 to F12, editing and arrow keys, punctuation, the side-specific Shift, Ctrl and Alt); typed characters come from the runtime. The first use of each device writes `SIMS2_SWITCH_INPUT first=mouse` or `first=keyboard` to the file log.

Evidence: host-tested only (`python3 tools/check_switch_host_layer.py`: `desktop_input`, `hid_snapshot`, `desktop_session` probes with synthetic frames) and compile-checked in the queue (`build_runtime` link). **NOT RUN** in the emulator or on a console and no USB device was available: whether `hidInitializeMouse` and `hidInitializeKeyboard` succeed on a console (libnx aborts the program if they fail), whether a real mouse sets the `IsConnected` attribute, and every item below are UNVERIFIED. INFERRED, not documented in the pinned libnx: mouse deltas are `+x` right and `+y` down; the vertical wheel is `wheel_delta_y` (`wheel_delta_x` is ignored) and one wheel unit is one detent (sent as 120 units, positive away from the user); samples carry consecutive sampling numbers, so the deltas of every sample since the previous tick are summed and a sample read twice counts once; a readable keyboard state means a keyboard is connected (`HidKeyboardState` has no connected bit); a modifier that is in the modifier mask but missing from the key set is sent as its left key; sensitivity is `DESKTOP_MOUSE_SENSITIVITY` (1.0, tunable). Known interaction: the pad keeps its own pointer, so a stick push or an A/X click moves the cursor to the pad's last position, not to where the mouse left it. Not ported from the Java: absolute pointer positions and hover, the pen, and the implicit-left-click and castaway world-tap paths of `DesktopInput.pointer`.

### Original mouse cursors (`switch/host/cursor_{image,registry,visibility}.{c,h}`)

The pointer was invisible because the host stubs ignored the game's own cursor calls. Read from the lifted code (VERIFIED by reading, not by a run): the game registers about 60 cursors by id (`sub_A073FFAE`), loads each from a real `.cur`/`.ani` file with `LoadCursorFromFileA` (`sub_A09D04F2`, suffix `_8` for 8 bpp by default) and selects one with `SetCursor` (`A09D0A9F`); its software-bitmap fallback is dead code and the Direct3D hardware-cursor methods are not called by the device code. So `docs/sot/native-mouse-cursor.md` (draws `cursor_paint.tex` in the engine) does not apply to The Sims 2.

Implemented (host-tested: `cursor_image`, `cursor_registry`, `cursor_visibility` probes; compile-checked in the queue): `LoadCursorFromFileA` reads the file (zip aware) and decodes it (1, 8 and 32 bpp, `.ani` frames and timing; the "invert" pixels of `edit.cur` are drawn white with a black outline); `SetCursor`, `ShowCursor` (Win32 counter), `DestroyCursor` and `GetCursorInfo` use the registry; the first 64 calls of each cursor API log `[cursor] ...` (also `LoadImageA`, `CreateCursor`, `CreateIconIndirect`, still stubs); `s2r_gles.c` draws one textured quad after the frame-stats capture (own program, texture unit 24, Y flipped, position from `void_input_cursor` through the present fit, size = cursor pixels times the fit scale). Visibility (`cursor_visibility`, fed every 8 ms by `game_input.c`): a finger hides it; the left stick outside the dead zone, a new A or X press or the USB mouse shows it; the keyboard, the right stick and the triggers change nothing.

Evidence: host checks, `build_runtime` link and the emulator (EMULATOR-ONLY): run `20261206-225705-9a6210` loaded 108 cursor files from the zip (one needed the type-1 icon fix), the log `[s2r-gl] cursor overlay: frame N drew 32x32 at input X,Y (...)` shows the overlay drawing from the first stick movement, and the screenshot shows the game's arrow over "Desiderata Valley" with the game's own tooltip. The hide-on-touch rule is host-tested only (the emulator injects no touch). The console is UNVERIFIED. Not done: `LoadImageA`/`CreateIconIndirect`/`CreateCursor` pictures (only if the `[cursor]` log shows the game uses them), the cursor shown while the game asks for an OS cursor handle from `LoadCursorA` (nothing is drawn for those), a `[debug] cursor_test` fixed cursor.

## INI startup gate

Switch reads `sdmc:/switch/sims2/sims2.ini` before booting the guest. With
no INI, it attempts to write the commented defaults and continues. The
default is EP9 with loose data in `sdmc:/switch/sims2/game/`. For stored
ZIP data, put `game.zip` alongside the INI and its ZMI1 index at
`game/game.zmi`, and set `[game] data = zip`. The startup gate streams
the two README SHA-256 checks. Failure writes `sims2-status.txt`, shows
the same English and pt-BR diagnostics briefly on the console, and
returns before starting the guest thread.

`[handheld]` and `[docked]` have separate settings. Startup applies the
current mode's screen size (`render_width` x `render_height`, 1280x720 handheld and 1920x1080
docked by default), UI scale, frame cap, render scale, AA, MSAA, upscaler (FSR 1), `ui_fsr`,
`adaptive_ui` and `minimal_graphics`, the same options the Android launcher passes; see
[Switch parity with Android](switch-android-parity.md).
The applet event updates the first three on the game owner thread. Live
dock/undock, renderer surface recreation, and clock changes remain
UNVERIFIED. The game input session consumes `[handheld] touch`, `[docked]
pointer_accel`, and `[debug] input_script` from this same validated config.

Graphics presets per mode (DRAFT design, nothing built, owner's approval pending):
[2026-12-10-switch-graphics-presets-design.md](../superpowers/specs/2026-12-10-switch-graphics-presets-design.md) proposes
`graphics = high|medium|low|minimal` and one key per game option in `[handheld]` and `[docked]`, applied through the game's option
manager at the start and again, live, when the console is docked or undocked. Every behaviour in it is UNVERIFIED.

The startup marker `SIMS2_SWITCH_INI` uses `source=file|defaults`; `read` is the
`read_file` result (`ok`, `missing`, or an error), `content` is the INI parser
result (`ok`, `binary`, `oversize`, or `not-read`), `defaults_written` says
whether the missing-file defaults were saved, and `write` is that write result
or `not-attempted`. Thus `source=file read=ok content=ok` means a parsed file;
`source=defaults read=missing content=not-read` means defaults were selected and
their write is reported separately. See [ADR 0008](../adr/0008-switch-real-game-input-audio.md).

The Android launcher passes a game language as `PORT_OPTION_GAME_LANGUAGE`.
The runtime in `sims2_shims.c` accepts `S2_LANGUAGE` before that value
and uses the result for the registry and Steam view. Switch normalizes
INI locale tags or libnx system language into that registry ID before
startup. Guest-visible language was not checked.

Run the host checks with `python3 tools/check_switch_launcher.py`. The
startup probe uses the same preflight and console code as M3. Its
`SIMS2_SWITCH_LAUNCHER_OK` line identifies the INI/validation gate. A
validation failure emits `SIMS2_SWITCH_STARTUP_BLOCKED` after writing
and reading back the report. Emulator evidence is EMULATOR-ONLY.
[Revised launcher spec](../superpowers/specs/2026-12-03-switch-launcher-design.md#revision-2026-12-04-owner-decision-sims2ini-replaces-the-launcher-ui-in-v1)

## Recent Updates (2026-12-04)
- **NRO Icon & NACP Metadata:** `switch/assets/icon.jpg` (256x256 baseline JPEG rasterized from the Android adaptive launcher icon) and `APP_TITLE` / `APP_AUTHOR` (`?= Owner TBD`) / `APP_VERSION` / `APP_ICON` defined before `include $(DEVKITPRO)/libnx/switch_rules` in `switch/Makefile`. Verified by `tools/check_switch_nro_icon.py`.
- **Launcher `sims2.ini`:** `sims2.ini` replaces the launcher UI in v1; when `data=zip` is missing, startup blocks with `SIMS2_SWITCH_STARTUP_BLOCKED`.
- **Test Queue:** `tools/tq.py` (protocol in `docs/sot/test-queue.md`) serializes Docker builds, emulator runs, and `check_switch_all.py`.
- **Worktree helper and Android env:** `tools/prepare_worktree.py` seeds Switch object caches (independent copies, never hardlinks) and submodules into new worktrees; `docker/android-verify` pins the Android NDK r27c verification image (task 02).
- **Emulator debug tools (task 06, ADR 0008):** `tools/run_switch_emulator.py --out DIR --input-script FILE` and `tools/switch_symbolize.py` (map-file symbolization of `SIMS2_SWITCH_STOP` offsets; `tools/switch_crash_report.py` uses it for a whole Atmosphere crash report, see "Native exception report"). Screenshot capture is NOT included (owner approval pending).
- **Audio Probe (`switch/probe_audio/src/probe_audio.c`):** Verified in emulator (`20261204-195215-fed0e8`, EMULATOR-ONLY) that Ryujinx 1.3.31 falls back `SDL2 -> SoundIo -> OpenAl -> Dummy` due to missing ALSA/PulseAudio device in `sims2-switch-emulator` (see `docs/adr/0010-switch-emulator-audio.md`).

## SDMC File Log (`switch/launcher/file_log.c/.h`) — WIRED (launcher)

Wired in `switch/launcher/startup_libnx.c` (`launcher_startup` + `emit`): when
`[debug] log = true` in `sims2.ini`, every line of the run reaches
`sdmc:/switch/sims2/sims2-log.txt` through `file_log_write`: the launcher markers, the M3 lines of
`emit_debug_line` (heartbeat, `BACKING`, `FS`, `IPC_GUARD`, thread profile), the svc_port marker sink (`SVC_FAIL`) and the
milestone sink (`STOP`, `FIRST_PRESENT`, `EXCEPTION`). Each line is `fflush` + `fsync`ed; a write failure is non-fatal.

**Rolling, two segments of 5 MiB (E17).** `sims2-log.txt` grows to `SIMS2_FILE_LOG_SEGMENT_BYTES` (5 MiB). When the
next line would not fit, it becomes `sims2-log.old.txt` (replacing the older segment) and a fresh `sims2-log.txt`
starts, so the pair always holds the newest 5 to 10 MiB and the oldest lines go away one segment at a time; the log no
longer stops for everyone. Before this the file stopped at 1 MiB with `LOG TRUNCATED` (about 49 active minutes into the
long E16/E17 console run), so the exception that ended the run left no trace. A roll that fails (rename or open error)
falls back to the old behaviour: `LOG TRUNCATED` once and stop. A single line longer than a segment is dropped and
counted. Every segment after a roll starts with the `SIMS2_SWITCH_BUILD` line (`file_log_set_segment_header`, set by
`launcher_log_set_segment_header(build_line)` in the M3 start-up) and a `SIMS2_SWITCH_LOG_ROLL n=<rolls>
dropped_lines=<count>` notice, so a rolled segment still names the build that wrote it: an Atmosphere crash report has no
build id (its Module Id is all zero) and must be symbolized against the link map of that exact build. At launch the
previous run's pair is kept as `sims2-log.prev.txt` + `sims2-log.prev.old.txt` (a run that never rolled leaves no
stale `prev.old`), so the SD holds up to about 20 MiB of launcher log. All renames go through
`rename_replace` (E15): with libnx's plain `rename` an existing target was never replaced, so `sims2-log.prev.txt` kept the
first rotated log. Readers: `tools/collect_hw_logs.py` (copies the four names, oldest segment first) and
`tools/run_switch_emulator.py` (`LAUNCHER_LOG_FILES`).

Host-tested in `tools/check_switch_file_log.py` (the newest lines survive a roll, a failed roll falls back to the
truncation, the lock stays balanced across a roll, real files over three runs). The rolled files on a device are
**UNVERIFIED** until an emulator run and the console show them.

Not bounded by this module: `userdata/sims2.log` (the game's own log, about 1 MB per hour on the console) and
`userdata/iotrace.log` (8 to 17 MB per run) are written outside `file_log`.

## Native exception report (E17) — host-tested, device UNVERIFIED

When the game thread takes a CPU exception (a bad pointer, a misaligned access), libnx calls
`__libnx_exception_handler` (`switch/runtime/switch_exception.c`) and, when it returns, ends the process with
`svcBreak(0, 0, 0)` from `__libnx_exception_returnentry`. The Atmosphere crash report therefore shows only that
break (PC `svcBreak`, LR `__libnx_exception_returnentry+0x14`, X0 to X28 zero; the frame-pointer chain is the faulting
thread's), and the facts of the fault exist only in the dump the handler receives. Since E17 the handler:

- runs on a 16 KiB `__nx_exception_stack` (libnx's default is 0x400 bytes, less than the 1 KiB buffer of the marker
  line), checked by `tools/check_switch_m3_milestones.py`; the link map of build `d4d5b2f` shows our 0x4000-byte
  `__nx_exception_stack` and `__libnx_exception_handler` coming from `switch_exception.c.o` with libnx's 0x400 stack
  discarded (read in the map, not run);
- logs `SIMS2_SWITCH_EXCEPTION desc=0x.. esr=0x.. pc=0x.. far=0x.. guest=0x........|none lr=0x.. sp=0x.. fp=0x.. base=0x..`
  (`switch_milestone_exception`, outside the one-shot STOP latch, so an earlier STOP cannot hide it; the text is built by
  `switch_exception_detail`, `switch/runtime/switch_exception_detail.c`, host-tested in
  `android/tools/switch_milestone_check.c`). `guest` is `far` minus `g_void_guest_base` when it lies inside the 4 GiB guest
  window (a guest memory access that faulted), else `none`; `pc - base` is an address of the link map. The line
  reaches `sims2-log.txt` through the milestone sink (`emit_debug_line` in `switch/m3/src/main.c`) and
  `file_log_write`, which flushes and `fsync`s at every newline, so it is on the SD before the handler returns (read in
  the code, not seen on a device);
- then logs the usual `SIMS2_SWITCH_STOP exception` line.

`python3 tools/switch_crash_report.py <report.log> --map <sims2_m3.map> [--log <log segment> ...]` turns an Atmosphere
crash report (`atmosphere/crash_reports/*.log`) into `outputs/switch_crash_report/<report name>.md`: the break site, the
crashed thread's frames and the other threads, named from the link map, plus the decoded `SIMS2_SWITCH_EXCEPTION` line
of the logs (`tools/switch_exception_decode.py`: the exception class, read or write, the kind of fault and the guest
address, plus a `stack:` remark when `far` is within 256 KiB of the faulting `sp`; a translation fault that close to `sp`
is a stack-overflow suspect, INFERRED, because the crash report itself cannot place the stack: its SP is the exception
stack and it lists no stack region for the crashed thread; `python3 tools/check_switch_crash_report.py` is its host
check). The report has no build id (its Module Id is
all zero), so the map must be the one of the build that ran: the tool prints the map's hash and the BUILD line of the
log, and warns when a User Break is not in `svcBreak`. Delivery of the exception to the handler under Ryujinx and on the
console is **UNVERIFIED**; E17 itself is the only console case, and it reached the handler (LR in the return entry) but
left no log line.

## Leaving the game (E18) — host-tested, device UNVERIFIED

The game's own exit (Sair, `PostQuitMessage` -> `ExitProcess(0)`) ends in `void_process_exit` on the game thread, which logs
`SIMS2_SWITCH_STOP guest-exit 0` and calls `_exit`; that never returns to `main`, so the cleanup after `m3_boot_run` does not
run. libnx then runs `__appExit` on the game thread: `userAppExit` (a weak hook, called first), then `fsdevUnmountAll`, `fsExit`,
`timeExit`, `hidExit`, `appletExit`, `smExit` (`reference/libnx/nx/source/runtime/init.c`). `hidExit` unmaps the HID shared
memory, and every `hidGet*States` call then aborts with libnx `NotInitialized` (`Result 0x1159`, error 2345-0008). Before E18 the
input pump thread was still polling the pad at that point, which is the console crash of 2026-12-09 (`docs/sot/emulator-errors-todo.md`).

- `userAppExit` (`switch/host/game_input.c`) calls `switch_game_input_stop`, so the pump is quiet before `hidExit` whichever thread
  leaves the process. The stop is idempotent (`input_started`): `main` still calls it on a normal return and the first call wins.
- `input_pump_stop` (`switch/host/input_pump.{h,c}`) waits for a tick in progress, at most `INPUT_PUMP_STOP_WAIT_MS` (2 s: a pick
  query waits up to 500 ms for a game thread that is exiting). It returns false and detaches the thread when a tick is stuck beyond
  that; the stop then logs `SIMS2_SWITCH_INPUT thread=abandoned` and leaves the input state alive for that tick. A clean stop logs
  `SIMS2_SWITCH_INPUT thread=stopped`.
- The tick reads no HID once the stop is requested: `input_tick` returns first thing, and skips the USB mouse and keyboard read
  that follows a pick query.
- Checks: `switch/tests/input_pump_check.c` (wait for a tick in progress, stuck tick abandoned, repeated and NULL stop) and the
  wiring pins of `tools/check_switch_host_layer.py` (`userAppExit` defined and calling the stop, the stop's order, and libnx's
  `__appExit` calling `userAppExit` before `hidExit` in the pinned submodule).
- Console result (VERIFIED-LOG, owner's run 2026-12-09 18:49 to 19:02, build `35f01cc`, NRO `419e77fd`, launcher log
  `sims2-log.prev.txt`): the log ends with `ExitProcess(0)`, `SIMS2_SWITCH_STOP guest-exit 0`, `process exit 0` and
  `SIMS2_SWITCH_INPUT thread=stopped`, and no HID abort (2345-0008) followed. The E18 crash is gone; the process still crashed
  4 s later with a different report, see E19 below. No emulator run exercises the exit path: the runner stops the emulator, the
  game never leaves by itself.

## Ending the process after the game (E19) — host-tested, device UNVERIFIED

Console run 2026-12-09 (build `35f01cc`): after the clean stop above, Atmosphere wrote crash report `01796853778_010089a0197e4000`
at 19:02:58 (the last stamped log line of the run is 19:02:54). Facts from the report (VERIFIED-SRC): `Result 0x2A8 (2168-0001)`,
exception type `Instruction Abort` at `0x2f40a716dc`, in thread `0x706` (a 132 KiB stack region with about 4 KiB in use, so not a
stack overflow). The module list holds only `hbl` (44 KiB), whereas the E17 and E18 reports list `sims2_m3` (the NRO, 137 MB): at
the crash the NRO was no longer loaded, and thread `0x705` (the one that left the process) was running hbl's own code
(`main+0x244`) while six other threads of ours existed: `0x6df`, `0x707` and `0x708` parked at the same `svc` (`0x2f40a716d8`),
`0x70b` and `0x70e` at another (`0x2f40a71748`), and the crashed `0x706`, whose PC is the instruction right after the first `svc`. The log of that run (`sims2-log.prev.txt`) has no
`SIMS2_SWITCH_EXCEPTION` line (the handler did not run, or its code was gone: INFERRED).

Cause (INFERRED from the report and libnx's source, not reproduced): `__libnx_exit` runs `__appExit` and then jumps to
`envGetExitFuncPtr()` (`reference/libnx/nx/source/runtime/init.c`). For an NRO started by hbl that pointer is hbl's return point
(`envSetup` in `env.c`); only an NSO gets `svcExitProcess`. hbl then unloads the NRO while the game's other threads (audio log
worker, iostat reporter, registry writer, render thread, timers, guest threads) are still alive, and the first one that wakes up
cannot fetch its next instruction. Nothing stops those threads before `_exit` (`void_process_exit`, `android/host/main.c`), and
they cannot be joined from the exit path: guest threads are the game's own.

- `exit_route_after_game` (`switch/host/exit_route_libnx.{h,c}`), called by `userAppExit` after the pump stop, does nothing until a
  STOP marker has been written (`switch_milestone_stopped`). Then it logs `SIMS2_SWITCH_EXIT route=svcExitProcess` and sets
  `envSetExitFuncPtr(svcExitProcess)`; libnx reads the pointer after `__appExit`, so the kernel ends every thread together, the way
  an NSO ends. Before any STOP marker (a start that failed in `main`) the process still returns to the loader.
- Effect for the player: Sair ends the process and lands on the HOME menu. hbl is not re-entered, so hbmenu is not reloaded.
- Expected log of a clean Sair from now on (the owner's next Sair is the test, UNVERIFIED): `SIMS2_SWITCH_STOP guest-exit 0`,
  `SIMS2_SWITCH_INPUT thread=stopped`, `SIMS2_SWITCH_EXIT route=svcExitProcess`, no crash report. If a report comes anyway, read its
  thread list first: a crash before the marker is E18's family, a crash after it is a thread of ours faulting during the kernel's
  teardown.
- Checks: wiring pins in `tools/check_switch_host_layer.py` (`require_exit_route`: the route is called after the pump stop, the
  guard, the marker and the target in that order, the source is in the M3 link, and libnx's `__libnx_exit` still reads the pointer
  after `__appExit` and still offers `envSetExitFuncPtr`), killed by 10 of 10 mutations (`tmp/exit_route_mutations.py`). This is a
  wiring check, not a behaviour test: neither the host nor the emulator can run hbl's return path, and under Ryujinx the game never
  leaves by itself.
- Queue on the tree of commit `2fabc7a` (tree `7ea360ba`, clean): `check_all` `20261210-194518-b8ed09` pass, `build_runtime`
  `target=link` `20261210-195046-53c2d2` pass (NRO sha256 `702e9da57e49...`, 147026479 B, embedded sha `2fabc7a`), `emulator`
  `20261210-195144-6b0572` pass (marker found, 162 heartbeats; EMULATOR-ONLY, a no-regression run that cannot reach the exit path).
  The NRO is staged in `tmp/switch-nro-staging/20261210-2fabc7a-702e9da5/` with its link map. It is **not on the console SD**: the
  console was not connected to the host at 19:56 on 2026-12-10, the copy script stopped at its first MTP check and touched
  nothing, so the SD still holds `744fb544...` (without this fix). Copy the staged file when the console is on MTP: back up the NRO
  on the SD, `gio copy` the staged file over it, read it back and compare (the local, unversioned helper `tmp/sd_copy_nro.sh` does
  these steps); the first line of the next launcher log must then show `sha=2fabc7a`.

## Copying the NRO and logs over sphaira's FTP

With sphaira on the console's screen, its FTP server (port 5000) copies files without MTP and without anyone near the
console. It stops when the game opens. The tool and the full guide are in the separate local repository `nx-devlink`
(`docs/sphaira-ftp.md`, `scripts/sphaira_ftp.py`); take the console turn there first (`scripts/console_turn.sh`).

- NRO: `scripts/sphaira_ftp.py put <staged sims2_m3.nro> /switch/sims2/sims2_m3.nro`. Check the staged hash against the link
  result first. The tool saves the current NRO on the PC and compares the copy by reading it back.
- Logs: `get /switch/sims2/sims2-log.txt` and `get /switch/sims2/userdata/sims2.log`, after leaving the game and before the next run.
- Never write `sims2.ini`, `userdata/` or game data, and never delete anything there. The console address is not committed.

Status: two other ports used this server on 2026-12-30 (read, list, write with readback). This port has not used it yet.

## Merging upstream: the two READMEs

- `readme.md` in the root is upstream's file, byte for byte. Never edit it: a merge then only takes upstream's new text.
- `.github/README.md` is the fork's. Upstream has no `.github` folder, and GitHub shows this file before the one in the root.
- `tools/check_switch_docs.py` fails when a `README.md` comes back to the root. After a merge,
  `git diff upstream/main:readme.md HEAD:readme.md` must print nothing.

## Upstream 0.5-dev merged into main — EMULATOR-ONLY boot, device UNVERIFIED

This repository is a fork of `phys-winner/pc_decomp_ts2` (local remote `upstream`, fetch only, push URL disabled). Since the common
base `674d452` (2026-12-04) upstream has two release commits the fork lacks: `22a39be` "Prepare The Sims 2 for Android 0.5-dev"
(2026-12-08, 161 files, +14256/-760) and `278d0b5` 0.5.1-dev (2026-12-10, 56 files). Branch `upstream-0-5` (from `main` `96981fb`) merged
**only the first one** (merge commit `f747391`, then the fixes below) and went into `main` by the owner's decision of 2026-12-11
("mesclar"), with a merge commit that keeps every commit of the branch. `main` with this merge was pushed to `origin` on 2026-12-11
(`0a388f7`, at the owner's request). `278d0b5` (0.5.1-dev) was merged on the branch `upstream-0-5-1`, where it conflicted in
`tools/check_touch.py` (the fork refactored it in `8893ef9`), `android/render/s2r_gles.c` and `android/host/sims2_previews.c`, and went into
`main` by the owner's "mesclar" of 2026-12-14 (next section). An NRO built from that branch (`f7ebc3a2`, build `428d72d`) has been on the
console SD since 2026-12-11 17:12; the owner's console verdict is not recorded here.

Upstream's own words (not verified by us): Castaway Stories next to the Legacy Collection, touch targeting and camera, UI scaling and
fonts, Create-a-Sim layout, MSAA and render targets, loading, image processing, audio, ARMv7 memory, saves and recovery; "the exact
release APK has not had a fresh device run".

**Conflicts** (3 files, 4 hunks, all additive on both sides, both kept): `android/render/s2r_core.c` (upstream's `debug.sims2.tilesafe`
read goes inside the fork's `!VOID_PLATFORM_IS_SWITCH` block: `PROP_VALUE_MAX` and the property API do not exist on Switch, the first
compile sweep failed on it, so `s2r_tilesafe` stays 0 there), `android/render/s2r_gles.c` (2 hunks: the fork's Switch profile, frame
stats and cursor overlay stay, upstream's `glFinish()` when `s2r_tilesafe` is set is kept), `android/render/s2r_present.c`.

**What the merge needed besides the conflicts**, each found by a check going red and recorded RED to GREEN in the commit messages:

| Check | What upstream 0.5-dev did | Fix |
|---|---|---|
| compile sweep (`check_switch_m3_sweep.py`) | 12 new runtime sources; `tools/build_android.py` reads `LOCALAPPDATA` strictly, and the Switch tools import it on Linux (KeyError, job `20261211-091122-cc2ad4`) | `switch/m3_compile_sweep.json` lists 114 sources; the tolerant fallback of the base is restored |
| line numbers of `sims2_settings.c` | 85 new lines | the fork's `#line` after the Switch hook of `s2_fit_tick` is 410 |
| `check_platform_guards.py` | 10 raw `#ifdef __ANDROID__` in `sims2_previews.c` | `VOID_PLATFORM_IS_ANDROID` |
| `check_switch_rename_replace.py` | 2 bare `rename()` over an existing file: `persist_graphics_setting` (the port's graphics choice written into `userProps.xml`) and the Castaway UI package | `void_rename_replace`. E15 again: on Switch the first would never have saved a graphics choice |
| `check_switch_gles_compile.py` | `d3d9_device.c` uses `s2_pie_timing_enabled`, `s2_pie_timing_stage` and `s2_ui_factor`, which the GLES probe does not link | stubs in `switch/render/probe_services.c` |
| `check_guest_mem_routing.py` (also the rows of `check_android_verify.py` and `check_prepare_worktree.py`) | the ARM32 image window fails when `prctl(PR_SET_VMA)` fails, and qemu-user cannot name a mapping | `android/tools/qemu_prctl_shim.c`, linked into the qemu-arm probes only (ARM32 Android, no Switch effect); the naming itself is not exercised there |
| `check_determinism.py` | two Android-only tools read `os.environ` | `tools/determinism_allowlist.json` |

**Evidence** (queue jobs; the emulator is EMULATOR-ONLY, nothing here is a console result):

- Compile sweep of the 114 runtime sources with devkitA64: `20261211-091431-35157f`, 114 of 114, run on the merge working tree before it was
  committed (the run before it, `20261211-091336-1b3a94`, passed 113 of 114: the `PROP_VALUE_MAX` failure; the one before, `20261211-091122-cc2ad4`,
  died on the `LOCALAPPDATA` import). `build_generated mode=patched` `20261211-091846-4bccd9`: 446 objects, 434 from the cache and 12 rebuilt.
- Link at the last code commit `f50fea2` (tree clean): `20261211-093224-dd94ca`, NRO sha256 `9e321fa206f4...`, 147071535 B. The ELF holds the
  new native overrides (`readelf -s`: `sub_A0A656F0`, `sub_A0C0F2B2`, `sub_A07445B1`, `sub_A035EC70`, `sub_A035EC55`, `s2_defer_card_family_preview`).
  The file the emulator ran is staged with its link map in `tmp/switch-nro-staging/20261211-f50fea2-9e321fa2/` (local, sha256 re-read after the
  final `check_all` rebuilt the worktree copy: equal). It was not copied to the console SD. From `f50fea2` to `main` only this file
  (`docs/sot/switch.md`) changed, so that NRO is the code of `main` except for the commit sha it embeds.
- Emulator, same arguments and the same `sims2.ini` and zip as the baseline `20261210-195144-6b0572` (`main`, NRO `702e9da5...`, 252.5 s, 162
  heartbeats). Two runs of the merged code: `20261211-092052-db9e83` (`889118e`, 251.7 s, 159 heartbeats) and `20261211-093241-0be1d5` (`f50fea2`,
  NRO `9e321fa2...`, 250.9 s, 160 heartbeats); both pass, marker found. In all three runs: same last present (`frame=300`), same last progress
  (`mapview-ret count=9`), same last import (`CoInitializeSecurity`), no STOP line, and identical frame statistics (frames 30 and 120:
  `1920x1080 nonblack=288 distinct=2 hash=1898f27f835ebc25`). The tag counts of the log (local, unversioned helper `tmp/compare_emulator_results.py`) differ in three places, each
  looked at: (1) the game opens two audio output streams one after the other; the second lasts 64 to 66 s in all three runs, the first lasts 76 s
  (baseline), 83 s (`889118e`) and 60 s (`f50fea2`), so the line count of the first stream varies by 23 s between the two merged runs as much as
  between `main` and the merge (INFERRED: emulator scheduling; the cause was not traced); (2) the heartbeat count is 162, 159 and 160 for run
  lengths of 252.5, 251.7 and 250.9 s, a spread of 3 that does not follow the length (INFERRED: timer jitter); (3) the job log prints only the first 200
  lines of the launcher log (`dump_sdmc_from_host` in `tools/run_switch_emulator.py`), so whether the two `SIMS2_SWITCH_GLES_GL_*` lines show depends
  on how many lines came before them: the renderer started about 2 s earlier in the last run (emulator clock 24.1 s against 26.3 s and 26.0 s). The
  launcher log of the last run, read in full from the host SD directory, has 1096 lines and reaches heartbeat 155 at 246 s of a 250.9 s run, so it
  was written throughout; the earlier two runs' files were overwritten, so this was not compared with them.
  The emulator stops at the splash and the first presents, as in every earlier run: it never reaches the game world.
- `check_all` with `require_all=true` on `f50fea2` (tree `a4bac1f8c7`, clean): `20261211-093807-bf29bc`, 110 rows, 109 PASS and 1 FAIL,
  `check_switch_m3_identity.py`, which is red by design here (next item). The run before the four fixes, `20261211-092135-03818f` on `889118e`, had 7 red rows;
  the table above says which fix cleared each.
- Identity against upstream: `tools/check_switch_m3_identity.py` compares with the merge base with `main`, so on the branch, with upstream merged, it
  reported DIFFERS for 25 of its 32 files (7 SAME; its own 6 unit tests pass) by design. On `main` itself it now compares `main` with itself, a trivial
  pass that says nothing about upstream; branches compare against their own merge base with `main`, as before. The next upstream merge (`278d0b5`, next section) saw
  the same red and used the same substitute, a local,
  unversioned helper (`tmp/identity_delta_compare.py`): for each android source that differs from upstream `22a39be` (29 files), the preprocessed desktop
  delta against `22a39be` equals the fork's delta against the old base `674d452`: 28 compared, 0 drift, so the fork's guards and routing stayed where they
  were; `sims2_cs_overlay.c` (the 29th) cannot be preprocessed by that tool (more than 12 stub headers), so its `rename` swap rests on the
  `void_rename_replace` macro mapping to `rename` off Switch (read, not tool-checked). The Android NDK identity is NOT RUN.

**What Legacy on Switch inherits** (code linked, behaviour INFERRED from the sources and upstream's text, not seen in a run):
a hor+ camera (`sims2_aspect.c`, `sub_A0A656F0`: on a backbuffer wider than 4:3 the 4:3 vertical field of view is kept and the horizontal one
grows, instead of cropping top and bottom, so 16:9 shows more to the sides); a catalogue filter by installed pack (`sims2_pack_catalog.c`,
`sub_A0C0F2B2`: it uses the same test as `main.c:pack_present`, which the emulator log shows true for every pack, so on the zip the emulator
mounts it hides nothing, while a zip without some pack would hide the objects that only that pack provides); native D3DX conversion kernels
(`sims2_pixels.c`, `sub_A07445B1`, written to be bit-exact); a corrected `vs_1_x` `EXPP` in the MojoShader GLSL profile (`patches/mojoshader.patch`,
expected hash in `dependencies.json`: until now `EXPP` was translated like `EXP`, a replicated `exp2`; for `vs_1_x` the patch now emits the vector with the
fractional part in `y`, which upstream's comment says old HLSL compilers use to reduce trigonometric arguments, for example The Sims 2's water waves; the Switch renderer shares that
translation, `MOJOSHADER_PROFILE_GLSLES3` in `d3d9_shader.c` and `s2r_translate.c`, and the NRO `9e321fa2...` holds the new code (checked in the built
file: it contains the string `float expp_v = %s;`, which the pre-merge NRO `702e9da5...` does not; the compile sweep gates on the manifest hash through
`ensure_mojoshader_patched` in `tools/build_switch_runtime.py`, the `--link` step does not); no run compared shader output); a deferred lot-card
family preview; write-back through the read cache for the
canonical Create-a-Sim thumbnail files (`files.c`, log `[cas-writeback] enabled=<0|1> limit=1048576`); a `[file-write]` log line per slow write. The Castaway code is
merged but not used by the Legacy game (gated by `s2_is_castaway()`). One possible cost to measure: `run_draw` in `d3d9_device.c`, the callback every queued draw goes through (`d3d_rt_begin`), calls
`getenv("PORT_OPTION_FONT_QUALITY")` on each call (new with `22a39be`, so in `main` since the merge). No speed, memory or playability claim is made for any of this.

**Not shown**: anything past the first presents (the game world, CAS, the catalogue, saves, audio quality, shader output); the console (not connected during
the work; the verdict is the owner's); the ARM32 naming of the image window and every Android device path (no device run, as upstream says
for its APK). Two paths of the merged code never ran in any test: the `void_rename_replace` in `persist_graphics_setting` (reached from the
game's graphics panel when it writes a setting, INFERRED from its call site; `check_switch_rename_replace.py` pins the wiring, nothing executes
it) and everything behind `s2_is_castaway()`. "Did not break" therefore holds for the boot up to the first presents (frame 300, the splash)
and for the build, link and host checks, nothing beyond.

**Checkout state after the merge** (git-ignored, so `git status` does not show it): the merge changed `patches/mojoshader.patch` and the expected hash in
`dependencies.json`. A checkout whose `reference/mojoshader` still holds the old patch makes `tools/prepare_dependencies.py`, and with it every runtime
build in that checkout, stop with "unexpected local source changes". The main checkout was in that state right after the merge; it was repaired by
saving the old-patched file, running `git -C reference/mojoshader checkout -- profiles/mojoshader_profile_glsl.c` and then
`python3 tools/prepare_dependencies.py mojoshader dlmalloc`. A worktree that built before the merge needs the same once it merges `main`; one created
from now on starts at the pinned revision (`tools/prepare_worktree.py` only initialises the submodules) and gets the new patch at its first runtime build.

**Next**: a console run of the merged code is the owner's call (copy only on request, NRO only, the usual backup first). Two staged NROs (local,
`tmp/switch-nro-staging/`) let the owner separate two questions: `702e9da5...` (`main` before the merge, with the E19 exit fix, folder
`20261210-2fabc7a-702e9da5`) and `9e321fa2...` (the same plus upstream 0.5-dev, the code of `main` now, folder `20261211-f50fea2-9e321fa2`).
`278d0b5` was merged on branch `upstream-0-5-1` and then into `main` (next section).

## Upstream 0.5.1-dev merged into main — EMULATOR-ONLY boot, device UNVERIFIED

Upstream's next release commit, `278d0b5` "Prepare The Sims 2 Android 0.5.1-dev" (2026-12-10, 56 files, +11733/-122, parent `22a39be`), is merged on
branch `upstream-0-5-1` (from `main` `47c849f`; merge commit `f3d3a2d`, then the fix commits below), at the owner's request of 2026-12-11 (create a
branch, merge the next upstream commit, resolve the conflicts and test that the game on Switch did not break). It went into `main` by the owner's
"mesclar" of 2026-12-14 (merge commit `34a3854`; the branch's own commits stay in the history). An NRO of the branch (`f7ebc3a2`, build `428d72d`)
has been on the console SD since 2026-12-11 17:12; the owner's console verdict is not recorded here. The commit touches no `patches/`,
`dependencies.json`, `switch/` or `docker/` path, so no checkout repair is needed (the previous section's trap does not repeat).

Upstream's own words (not verified by us): localized Sims2Pack installation and file-manager integration; wish long presses, stale touch blocks and
Castaway scaled walk targets; CAS framing and preview queue progress; "Restore linear audio by default and expose optional cubic interpolation";
Castaway neighborhood failure detection and resolver budget aborts; "Update GLES/Vulkan render-target feedback handling and build tooling"; version
0.5.1-dev/13. "Validation: 15 focused host checks passed", and "no fresh device playtest of this exact release APK". Of the 56 files, 38 are under `android/` (26 of
them the Android app in Java, 8 `android/host`, 3 `android/render`), 17 are tools and fixtures and one is Castaway resolver data in `research/`.

**Conflicts** (3 files, 4 hunks, all additive on both sides, both kept): `android/host/sims2_previews.c` (upstream's `last_slow_job_end_ns = end;` above the
fork's `VOID_PLATFORM_IS_ANDROID` guard), `android/render/s2r_gles.c` (upstream's dev-only `dump_vertex_fetch()` placed before the fork's Switch profile
wrapper `gl_draw` / `gl_draw_body`), `tools/check_touch.py` (2 hunks: the fork split `main()` into short helpers in `8893ef9`; upstream's new assertions were
applied by hand inside those helpers: six on `sims2_touch.c`, the `TouchLayer.java` required strings, four on `GameActivity.java`, the `setCtrlLatched`,
`touchBlockJustified` and `logTouchDrop` signatures and the `ctrlButton`/`ctrlLatched` members of the Activity stub). `check_touch.py` is not part of
`check_all`; run by hand with a Linux JDK it passes (`JAVA_HOME` must point at a folder whose `bin/javac.exe` and `bin/java.exe` are symlinks to the host
JDK, because the script's default is a Windows path; log `outputs/upstream_sync/check_touch_merged_0_5_1.log`, local).

**What the merge needed besides the conflicts**, each found by a check or job going red and recorded RED to GREEN in the commit messages:

| Check | What upstream 0.5.1-dev did | Fix |
|---|---|---|
| compile sweep (`check_switch_m3_sweep.py`) | `s2r_gles.c` sizes two new debug-property buffers with `PROP_VALUE_MAX` (`debug.s2.passflush`, `debug.s2.feedback`), which the Switch build of the file does not define (job `20261211-145420-1fba18`, 113 of 114) | `switch/render/platform_seams.h` defines it as 92, the value of the compat header (`428d72d`) |
| compile sweep cache (found by the row above) | not upstream: `header_digest()` of `tools/build_switch_runtime.py` hashed 6 of the 9 include folders (`switch/platform`, `switch/render`, `switch/runtime` missing), so the next sweep (job `20261211-145602-db18c0`, 1.2 s) returned the cached failure of the unfixed header | `HEADER_FOLDERS` lists all nine; new host check `tools/check_switch_sweep_header_digest.py` (`e2ac35f`) |
| same digest, second hole | not upstream: the digest hashed only `*.h`, but eight `.inc` fragments in `android/host` and the patched dlmalloc `malloc.c` are `#include`d by runtime sources | `digest_paths()` also lists `*.inc` and that source; the check scans the quoted includes of every runtime source (`f045b30`). Latent: no `.inc` and not `patches/dlmalloc.patch` changed between the fork base `674d452` and `278d0b5` |
| `check_determinism.py` | a new Android-only tool, `check_sims2pack.py`, reads `os.environ` (`JAVA_HOME`); and the new digest check wrote its scratch tree through a literal `build/...` path | `tools/determinism_allowlist.json` entry, as for the two Android tools of 0.5-dev; the check takes the path from `R.GEN_DIR` (`bc2b52e`) |
| `check_switch_m3_identity.py` | red by design on this branch (see Evidence) | none |

Checks that went red for 0.5-dev and stayed green here without a change: `check_switch_rename_replace.py` (225 sources, no bare `rename()` added), `check_platform_guards.py`
(no raw `__ANDROID__` added; its base comparisons for `sims2_settings.c` and `sims2_touch.c` are SKIPPED because the desktop preprocess stops at the ARM runtime-model
header, three were skipped in the previous merge, and the identity helper below does cover both files), `check_switch_gles_compile.py` (the GLES probe needed no new stub),
`check_guest_mem_routing.py`, `check_android_verify.py` and `check_prepare_worktree.py` (the ARM32 `prctl` shim of 0.5-dev still serves), and `check_switch_m3_sweep.py`
(114 sources; `switch/m3_compile_sweep.json` needed no entry).

**Evidence** (queue jobs; the emulator is EMULATOR-ONLY, nothing here is a console result):

- Compile sweep of the 114 runtime sources with devkitA64 (114 of 114, no new source: `switch/m3_compile_sweep.json` needed no entry): `20261211-145914-3e0b68`
  (0.6 s, from the objects an earlier run of `check_switch_m3_sweep.py` compiled; that run went straight from the worktree instead of through the queue, once, a lapse
  of the queue rule) and the sweep row of the first `check_all` below, which compiled every source with the final digest. `build_generated mode=patched`
  `20261211-145915-328083`: pass, 116.5 s.
- Link at `428d72d` (tree `680477c3`, clean): `20261211-162044-b5e629`, 261.1 s, NRO sha256 `f7ebc3a283a12d53faa1377655b3f94fb0161bc7ff0cc9525acbf512c99bfc6f`,
  147079727 B. The file the emulator ran is staged with its link map in `tmp/switch-nro-staging/20261211-428d72d-f7ebc3a2/` (local; sha256 equal to the
  link result, re-read after the two `check_all` runs rebuilt the worktree copy, which now has another hash, `2293eb47...`, as it embeds the commit it was built from).
  It was not copied to the console SD. The commits after `428d72d` change only `tools/` and docs (`git diff --stat 428d72d HEAD`), no input of the NRO.
- Emulator `20261211-162535-6f2d48` (that NRO; arguments identical to the previous section's `20261211-093241-0be1d5`, compared field by field in the two job files;
  same `sims2.ini` hash and zip stat): pass, 253.3 s, 163 heartbeats. Same last present (`frame=300`), last progress (`mapview-ret count=9`) and last import
  (`CoInitializeSecurity`), no STOP line; frames 30 and 120 `1920x1080 nonblack=288 distinct=2 hash=1898f27f835ebc25`, identical to the baseline; the full launcher logs
  (1095 lines against 1096) hold the same set of `SIMS2_SWITCH_*` tags and differ only in the count of the periodic ones (heartbeat 157 against 155, the run being 2.4 s
  longer). Differences of the job digest, each looked at (`tmp/compare_emulator_results.py`): `AUDIO` 21 to 28 (the game opens two output streams one after the other and
  the first one's length varies between runs, as in the previous section, INFERRED, not traced); `GLES_GL_VERSION` and `GLES_GL_RENDERER` 2 to 1 because the job log
  prints only the first 200 lines of the launcher log and in this run they are lines 207 and 208 (190 and 191 in the baseline): this run started from a fresh SD
  folder (a new worktree), so there was no `[void] registry: 27 keys` load line and the eight `rename replaced an existing file ... registry.txt` notes (the E15 fix path,
  capped at 8) come early, lines 49 to 63, where the baseline's came at 221 and 222. The logs hold no `feedback snapshot` and no `pass-boundary` line. The enabled/disabled
  lines for `debug.s2.feedback` and `debug.s2.passflush` print only when the property changes from empty, so they never print on Switch; the one-shot `feedback snapshot WxH
  for sampled render target` line, printed at the first copy, is absent, while the renderer's other `[s2r-gl]` messages are there (27 lines in each log, among them the MSAA
  pass and `window present: shader pass`), so the logs do carry this code's output: the copy path was NOT exercised by this boot. Audio, on the other hand, shows in the
  game logs (EMULATOR-ONLY): the baseline run has `[snd] default interpolation: linear (25) -> native cubic (100)` and `config=100 snapshot=100 applied=100`, this run has
  `[snd] default interpolation: linear (25) (port option off)` at both mixer setups and `config=25 snapshot=25 applied=25`; what the mixer then does to the sound is not
  shown. The emulator stops at the splash and the first presents, as in every earlier run.
- Identity against upstream: `tools/check_switch_m3_identity.py` compares with the merge base with `main`, so on this branch (merge base: `main`'s tip `47c849f`, which already holds 0.5-dev) it is red by design: 11 files, 1 SAME and 10 DIFFERS, its own 6 unit tests pass, and
  each DIFFERS file is one of the 38 android files `278d0b5` changed, with no android file changed on the fork side beyond that list (`comm` of the two lists, empty). The substitute (local,
  unversioned `tmp/identity_delta_compare.py`, old tree `main` at `47c849f` against `22a39be`, new tree against `278d0b5`): 29 files compared, 0 skipped, **0 drift**
  (`sims2_settings.c`, `s2r_gles.c`, `sims2_previews.c`, `user32.c`, `s2r_core.c` and `s2r_draw.c` included), so the fork's guards and routing stayed where they were.
  The fork's `#line 410` after the Switch hook of `s2_fit_tick` is still right: in both `22a39be` and `278d0b5` that function starts at line 409 and the next `#ifdef` is
  line 411, and the hunks of `278d0b5` in the file start at line 596. The Android NDK identity is NOT RUN.
- Texture unit 31 (VERIFIED-SRC): the new feedback snapshot binds the scratch unit 31 through `bind_unit_texture` and `set_active_unit`, like the upload scratch and the present
  and filter paths, so the bind cache stays true; no line the fork added to `s2r_gles.c` touches unit 31 (the cursor overlay uses unit 24).
- `check_all` with `require_all=true`: first run `20261211-163355-2d60c6` on `f045b30` (tree `a590c02f06`, clean), 111 rows (110 before, plus the new digest check), 109 PASS and
  2 FAIL: `check_determinism.py` (fixed in `bc2b52e`, table above) and `check_switch_m3_identity.py` (by design, above); its `check_tq.py` row passed with the emulator smoke
  part SKIPPED (the GLES probe NRO was not built yet in the new worktree). Second run `20261211-164118-06912c` on `bc2b52e` (tree `6e94cdae87`, clean): 111 rows, **110 PASS and
  1 FAIL**, the identity check; `check_tq.py` ran its smoke this time. The sweep row of the first run compiled every runtime source again with the final digest (INFERRED from
  the digest change in `f045b30` and the 328 s run time); the second run reused those objects. After `bc2b52e` only `docs/sot/switch.md` changes (this section).

**What Legacy on Switch inherits** (code linked; the effects are INFERRED from the sources and upstream's text, not seen in a run):
- **Render-target feedback snapshot** (`feedback_snapshot()` in `s2r_gles.c`): a draw that samples the texture bound as the current color target used to read black; now the
  target is copied into one scratch texture (`glCopyTexSubImage2D` on unit 31, re-created when the size or format changes, copied again only when the image or its write
  serial changed) and the copy is sampled. On Switch every property except `debug.s2.asynclink` reads empty, so the snapshot is ON (the same default as Android; only the
  value `0` of `debug.s2.feedback` turns it off, and Switch has no way to set it) and the pass-boundary `glFlush` (`debug.s2.passflush`, on only for `1`) is off. The GPU
  cost of the copies is NOT measured; the console is already slow (E14). `dump_vertex_fetch()` runs only while a trace frame is recorded and `debug.s2.dumpvs` matches,
  so never on Switch.
- **Audio goes back to linear interpolation, with an ini key for the cubic kernel**: 0.5-dev forced the cubic kernel (config 25 to 100); 0.5.1-dev does that only when
  `PORT_OPTION_AUDIO_CUBIC=1`. Owner decision 2026-12-11: linear stays the Switch default, and `[game] audio_cubic = true` (default false) makes the launcher export
  `PORT_OPTION_AUDIO_CUBIC=1` (the exact value `sims2_audio.c` accepts) so the cubic kernel is one ini line away. On Switch the game therefore keeps its own linear default (25), which `main`
  today does not (cubic). VERIFIED-SRC (`switch/launcher/apply_settings_libnx.c`, `tools/check_switch_game_options.py`), and the linear default was seen in the emulator logs (above); whether
  either kernel sounds different or costs CPU on the console is not known (UNVERIFIED).
- **Create-a-Sim panes: the pane moves are back on, with an off switch**: the 0.5-dev pane moves run only when `PORT_OPTION_CAS_LAYOUT=1` (Android sets it only from a QA
  extra in `GameActivity.java`). Owner decision 2026-12-11: the Switch turns them on again. The launcher always exports the variable from `[game] cas_layout` (default true, so `1`);
  `cas_layout = false` exports `0` and the panes keep the game's own placement. Like `main` today, where the moves run by default. VERIFIED-SRC; how CAS looks at 16:9 on the
  console is not known (UNVERIFIED), which is what the off switch is for.
- **Lot-card previews**: `s2_preview_tick()` now runs on every input pump (it used to run only when no input was pending) and the scheduler spaces slow jobs with the new
  `last_slow_job_end_ns`.
- Touch recogniser changes (`sims2_touch.c`: want/fear points keep their raw target, `s2_ui_mouse_pick`) are in a file the Switch build compiles; whether the Switch input
  path reaches them was not traced. The Castaway changes (scaled walk targets, the `SetCursorPos` restore, resolver budget aborts) are gated by `s2_is_castaway()`, and the
  Castaway resolver is not in the Switch sweep. The Android app (Java), Vulkan, Sims2Pack installation, `tools/build_android.py` flags and the new Android checks have no Switch
  effect. No speed, memory or playability claim is made for any of this.

**Not shown**: anything past the first presents (the game world, CAS, the catalogue, previews, saves, audio quality, the feedback copy); the console (not connected during the
work; the verdict is the owner's); every Android device path (upstream states it has no fresh device run either). "Did not break" holds for the boot up to the first
presents (frame 300, the splash) and for the build, link and host checks, nothing beyond.

**Next**: nothing to merge here any more (`main` holds it, merge commit `34a3854`); the console verdict on the merged code is the owner's. The NRO `f7ebc3a2...`
(folder `20261211-428d72d-f7ebc3a2`) is the code of the branch except for the commit sha it embeds and has been on the console SD since 2026-12-11 17:12. The owner
decided on 2026-12-11 that linear audio stays the Switch default and that the CAS pane moves are on (bullets above); the two sweep-cache fixes are in `main`.

## Upstream 0.5.2-dev merged into main — EMULATOR-ONLY boot, device UNVERIFIED

Upstream's next release commit, `cc02adc` "Prepare The Sims 2 Android 0.5.2-dev" (2026-12-13, tag `0.5.2-dev`, 68 files, +6231/-331, parent `278d0b5`), was merged on
branch `upstream-0-5-2` (from `main` `39d19f0`, which already held 0.5.1-dev; merge commit `279888a`, then the fix commits below) and went into `main` (local, not
pushed) as merge commit `64b178d`. The owner decided it on 2026-12-14 ("pode mesclar", answering the report of the new commit, and "quero que tudo seja mesclado: o 5.1 e 5.2"). The commit touches
no `patches/`, `dependencies.json`, `switch/`, `docker/` or `docs/sot/` path, so no checkout repair is needed. Of its 68 files, 38 are tools and fixtures, 18 are `android/host`
(three new: `sims2_camera_frame.c`, `sims2_camera_math.c`, `sims2_userdata.c`), 5 `android/render`, 3 `android/launcher`, 3 `android/app` and one is
`config/SimsCS.functions.json`. Upstream publishes one such release commit per version (0.5-dev 161 files, 0.5.1-dev 56, this one 68), so there is nothing finer to merge:
the fork's side is one merge commit that holds only the conflict resolution, then one commit per Switch fix.

Upstream's own words (not verified by us): improve touch controls, reward descriptions, UI scaling and camera framing; "Fit 1024 UI units across the screen in Live mode so the
Needs panel is not clipped on wide 2400x1080 phones (was 800)"; refine Castaway CAS framing, catalog holds and continuation coverage; reuse stored thumbnails and discard stale
family and lot preview images; "Protect imported Downloads and restore required loose profile inputs"; Sims2Pack collections, GameData overrides and IKEA recognition; "Improve
Vulkan failure handling, resource lifetimes and vignette sampling"; version 0.5.2-dev/14. "Validation: 43 focused checks passed" and "No fresh physical-device playtest of this
exact release APK."

**Conflicts** (3 files, 8 hunks, every one additive on both sides, both kept; the merge commit says which is which): `android/host/files.c` (5 hunks: the fork's descriptor
accounting beside upstream's `file_package_stat`/`file_package_truncated`; upstream's `direct_read_fd` before the fork's descriptor accounting in `file_open_now`; the fork's
Switch-only `replace_target_open` beside upstream's `package_move_created_copy`; `move_file`; the file mapping, where the fork's unsynced mark stays and upstream's
`file_direct_reader` replaces the `dup`), `android/render/s2r_vulkan.c` (2 hunks; the Vulkan backend is not in the Switch build) and `tools/check_touch.py` (1 hunk: upstream's
`native_caf_checks` and its asserts go into the fork's helper `_check_touch_c_source`). `check_touch.py` is not part of `check_all`.

**What the merge needed besides the conflicts**, each found by a job, a check or a read of the merged code and recorded RED to GREEN in the commit messages:

| Found by | What upstream 0.5.2-dev did | Fix |
|---|---|---|
| compile sweep `20261214-194013-ee73a2` (116 of 117) | `files.c` includes `<sys/sysmacros.h>` (`major()`/`minor()`, to compare a Downloads package's device with the entries of `/proc/self/maps`), which the pinned newlib lacks | compat header `switch/compat/include/sys/sysmacros.h`, `cb7ad29`; Horizon has no `/proc`, so the comparison never matches there and the shim only has to compile |
| compile sweep `20261214-194403-416961`, same file | the Downloads probe keeps the descriptor of a probed package open for its first real read, in a pool sized from `RLIMIT_NOFILE` (a quarter of it, 2048 without a limit): `struct rlimit`, `getrlimit` and `RLIMIT_NOFILE` are undeclared | the Switch keeps one probe descriptor, `220e19e`: Horizon refuses file opens at about 500 live descriptors (console run `20261208-124428`) and these descriptors are outside the fork's `fs_live_handles` count |
| same job | a moved Downloads package is published with `renameat2(RENAME_NOREPLACE)`, a hard link or a copy read through `/proc` (`__NR_renameat2` undeclared) | none of these exist on Horizon; the Switch branch calls the E15 replace helper, `bdf948d` |
| read of the merged code (no job red) | a "direct mode" file (`direct_size`, `direct_read_fd`: a package that looks truncated is read through a second `O_DIRECT` descriptor) meets the fork's release of idle `.package` descriptors (`SWITCH_FD_CAP`): the release would leave `direct_read_fd` naming a closed number | `file_releasable` refuses such a handle, `efb62c2`; `tools/check_switch_fd_cap.py` RED then GREEN |
| `check_platform_guards.py` | five raw `#ifdef __ANDROID__` | `#if VOID_PLATFORM_IS_ANDROID`, `cd785ca` |
| `check_switch_rename_replace.py` | two renames libnx would refuse over an existing file: `move_file` and the startup template restore (`ud_replace_empty`) | both go through `void_rename_replace` (the restore through a local `ud_rename`, so the preprocessed Android text is upstream's), `37e2964` |
| `check_switch_m3_paths.py` | none (a latent hole of the check: it links with `--unresolved-symbols=ignore-all`, and which PLT slot the call to the unlinked `void_is_main_guest_thread` lands on depends on the link layout; with 0.5.2-dev's it landed on `pthread_detach` and the check crashed) | the check stubs that one symbol, `7124647` |
| `check_switch_m3_sweep.py` | three new runtime sources | `switch/m3_compile_sweep.json`, `6194f03` |
| `check_determinism.py` | the new host fixture `check_userdata_restore.py` sets `os.environ` | allowlist entry with its reason, `122e9dd` |
| `check_switch_gles_compile.py` (`20261214-200242-e2e900` red, `20261214-200329-7a2ede` green) | `d3d9_device.c` now calls `void_audio_pause_state`, `s2_ui_scene_clear_rect` and `s2_ui_scene_startup_window`, which the probe does not link | stubs in the probe's `switch/render/probe_services.c`, `65d1e3d` |
| the emulator run of the merged branch (`20261214-201135-5ecb44`, build `65d1e3d`): `[userdata] startup templates: 0 restored in 1746.0 ms` and 696 `could not restore ... Function not implemented` lines (226 distinct) | the startup template restore (`ud_publish`) counts `fchmod(fd, 0664)` as a write step; libnx's devoptab answers `fchmod` with ENOSYS (a 0x10-byte `fsdev_fchmod` in the link map) and the SD card has no permission bits: every temporary file was dropped, nothing was restored and the 200-line SD-log excerpt of the queue was full of the failures (the cause is INFERRED from the error text and the map, the run below confirms it) | `ud_fchmod`, a no-op on Switch and `fchmod` elsewhere, `0a03092`; `check_switch_rename_replace.py` now also fails on a bare `chmod(` or `fchmod(` in a Switch source and pins the block (RED, 3 FAIL lines, then GREEN) |
| a read of what 0.5.2-dev added for calls into libc functions that libnx stubs (no run shows it) | `package_note_created` keeps `fcntl(fd, F_DUPFD_CLOEXEC, 0)` as the descriptor that pins a created file's inode; libnx's `fcntl` answers that command with the value 95 instead of -1 (E1), so the record would close whatever fd 95 is at the next removal or move of a file the game created under `Downloads/` or `Temp/` (INFERRED) | the record holds no descriptor on Switch, `f7f9ede` (a `dup()` is in the link map but, INFERRED, shares the handle and keeps the writer's file open after the game closes it, and Horizon refuses a second open of a file held for writing); `check_switch_fd_cap.py` RED then GREEN, plus the tripwire `DUP_SITES` that lists every `F_DUPFD` use of the sources |
| `check_switch_m3_identity.py` | red by design on a branch that holds upstream code (see Evidence) | none |

Consequence of the last fix, by construction (VERIFIED-SRC, `package_refuse_unlink`): the check needs a held descriptor, so on Switch the game cannot delete (`DeleteFile`, delete on
close) a Downloads package it created itself in the same run (answer `ERROR_ACCESS_DENIED`, the safe side). Whether the game ever deletes one is not known (UNVERIFIED). `Temp/`
files are not Downloads packages and are not affected.

Checks that stayed green without a change (final `check_all`): `check_switch_m3_link.py` (the merged tree links, no undefined symbol), `check_guest_mem.py`,
`check_guest_mem_routing.py`, `check_android_verify.py`, `check_prepare_worktree.py`, `check_switch_sweep_header_digest.py`, `check_switch_host_layer.py` (1070 assertions),
`check_readcache_no_fd_dup.py` and `check_switch_docs.py`; `check_platform_guards.py` passes with its 2 identity checks SKIPPED, because the desktop preprocess stops at the ARM
runtime-model header (as in the two earlier merges; the identity helper below covers those files).

**Evidence** (queue jobs; the emulator is EMULATOR-ONLY, nothing here is a console result):

- Compile sweep of the runtime sources with devkitA64: RED `20261214-194013-ee73a2` (clean merge commit, 116 of 117) and `20261214-194403-416961` (116 of 117 with the shim,
  `files.c` stopped at `getrlimit` and `__NR_renameat2`), GREEN `20261214-194721-7bf311` (117 of 117, `files.c` recompiled). `build_generated mode=patched`
  `20261214-194013-eb78f4`: pass, 181.1 s.
- `check_all` with `require_all=true`, 112 rows each: first run `20261214-194901-02dc97` on `efb62c2` (tree `e1ae994c7f`, clean), 105 PASS and 7 FAIL (the rows of the table
  above); second `20261214-200354-e9e623` on `65d1e3d` (tree `3066ee9c01`), 111 PASS and 1 FAIL; third `20261214-202754-1c7623` on `0a03092` (tree `c06c0108d5`), 111 and 1;
  final `20261214-203931-077687` on `f7f9ede` (tree `c73797437c`, clean), **111 PASS and 1 FAIL**: `check_switch_m3_identity.py`, by design (below).
- Link at `f7f9ede`: `20261214-204712-efa1ef`, 53.4 s, NRO sha256 `073e214e6d4991555b84afd32cd24ce97cfb627bfca2e2b228c6ffebb3a44a8f`, 147124783 B, staged with its link map in
  `tmp/switch-nro-staging/20261214-f7f9ede-073e214e/` (local). It was not copied to the console SD. The NRO embeds the commit it was built from, so the file for a console copy is
  linked again from the merged `main`.
- Emulator runs, arguments identical to the 0.5.1 baseline `20261211-162535-6f2d48` (same `sims2.ini` hash and zip stat): `20261214-201135-5ecb44` (NRO `2f1eaad6`, build `65d1e3d`),
  pass, 252.5 s, boots to the same last present as before but restores nothing (the RED of `0a03092`); `20261214-203258-944b99` (NRO `6e55bc2c`, build `0a03092`), pass, 256.3 s,
  `0 restored in 850.9 ms` with no failure, which proves nothing about the fix: the persistent emulator SD folder already held the `Cameras` and `Config` files that the game copies
  itself later in a first run, so there was nothing to restore; `20261214-204829-ab3221` (NRO `073e214e`, build `f7f9ede`, `Cameras` and `Config` moved aside first so the folder
  was missing them), pass, `marker-found`, 251.5 s, 169 heartbeats: `[userdata] startup templates: 15 restored in 772.8 ms` (13 `Cameras` and 2 `Config` files, all from the EP9
  template, all "was missing"), no `could not restore` line, the restored files byte for byte the game's own copy from the run before (sha256 equal), no temporary or
  reservation file left. Against the baseline (`tmp/compare_emulator_results.py`): same last present (`frame=300`), last progress, last import, last host stage, last trace and
  stop; frames 30 and 120 `1920x1080 nonblack=288 distinct=2 hash=1898f27f835ebc25`, identical. Differences, each looked at: the build line (`sha=f7f9ede`), the last launcher
  line and the counts of periodic tags (heartbeat 163 to 169, `FS`, `BACKING`, `IPC_GUARD`, `AUDIO` 28 to 25; they follow the run length and the audio stream timing, as in the
  earlier sections). The job log holds one line the baseline does not, `[files] CREATE_NEW failed errno=17 (File exists) ... Thumbnails/TempDBSegmentPackedFile_<seconds>.tmp`
  (10 lines): it is in the two runs of this branch that started on an SD folder already holding thumbnail packages and in the logs of build `687caf3` (`20261209-134914-fa9306`)
  and of the 0.5-dev merge (`20261211-093241-0be1d5`), so it predates 0.5.2-dev; the names are epoch seconds and the packages were rewritten at those moments, so it is the game's
  repack asking for a temporary name that the same second already used (INFERRED), and the fork's follow-up probe creates files in that folder without trouble.
- Identity against upstream: `tools/check_switch_m3_identity.py` compares with the merge base with `main`, so on this branch it is red by design: 31 files checked, 31 DIFFERS,
  because every preprocessed file differs from upstream's by the one declaration the fork's `host.h` adds (`void_fs_handle_stats`); its own 6 unit tests pass. The substitute
  (local, unversioned `tmp/identity_delta_compare.py`, old tree `main` at `39d19f0` against `278d0b5`, new tree against `cc02adc`): 31 files compared, **0 drift**, run at `65d1e3d`;
  after the last two commits `sims2_userdata.c` and `files.c` were compared again alone (`tmp/identity_single_file_diff.py`) and their preprocessed desktop text did not change.
  The Android NDK identity is NOT RUN (no NDK on this host).
- Upstream's own host checks at the final head (`tmp/run_checks_logged.py`; the logs are kept in the main checkout's `outputs/upstream_sync/0_5_2/worktree_outputs/run_checks_logged/`, local): `check_downloads_guard.py` and
  `check_userdata_restore.py` pass. The other 25 of the 27 new or changed check scripts tried were NOT RUN: they need Windows-only tooling (`vswhere.exe`/MSVC, the Android NDK under
  `%LOCALAPPDATA%`, a JDK at `C:\Portable`) or `pefile`/`elftools` and the game EXE, which this host lacks; `check_touch.py`, `check_sims2pack.py` and
  `check_renderer_failure.py` need a JDK and were not tried either.
- `main` after the merge (head `a8556f6`; the main checkout carried other sessions' uncommitted docs files, so the jobs say `dirty=True`, none of them an input of the build):
  `build_generated mode=patched` `20261214-210552-d747fa` (pass, 138.4 s), `check_all` with `require_all=true` `20261214-210811-d4e5da` (**pass**, 434.8 s; the identity check is
  trivial on `main`), link `20261214-211527-80ae06` (pass, 74.6 s, NRO sha256 `07822e1d89240f1bcfc5e41831a341288f5486d8cdfdf3dfe661b4c6957efc05`, not staged, not copied to the
  console SD) and emulator `20261214-211642-645d88` (pass, `marker-found`, 251.7 s; EMULATOR-ONLY). Before the merge, `check_all` on `main` `39d19f0` (`20261214-193343-5dbd33`)
  had `check_switch_m3_link.py` red with `undefined reference to sub_A07445B1_lifted`; after the merge and `build_generated mode=patched` it passes. The regeneration and the merge
  were not separated, so "stale `gen-patched` objects of the main checkout" is INFERRED, not shown. The worktree `upstream-0-5-2` and the branches `upstream-0-5-1` and
  `upstream-0-5-2` are removed after this run (merged, clean).

**What Legacy on Switch inherits** (code that is linked; the effects are INFERRED from the sources and upstream's text unless a run is named):
- **Downloads package protection** (`files.c`): a `.package` under `Downloads/` that the game did not create in this run can no longer be written, truncated, deleted or replaced
  by the game (`refuse_download`; the answer is `ERROR_ACCESS_DENIED` and the first 20 refusals are logged as `[downloads] refused write:`). The first open or listing of such a
  package reads its header (4096 bytes) to tell a complete package from a truncated one; a truncated one is read through a second `O_DIRECT` descriptor (Horizon ignores the
  flag, INFERRED). Cost: one open and one read per package the first time, which the console's slow storage may feel in a big Downloads folder (UNVERIFIED, E10-type delays are
  possible). The SD folder of the emulator runs has no `Downloads` folder (0 `[downloads]` lines in the final run), so none of this ran.
- **Startup template restore** (`sims2_userdata.c`, called from the native overrides of the game's startup functions that the file defines): the start fills missing or empty
  `Cameras` and `Config` files of the user data from the shipped templates and never touches a non-empty player file. Emulator result above (EMULATOR-ONLY): 15 files restored in
  772.8 ms on a folder that lacked them, nothing to restore and 850.9 ms when they were there (the scan of 16 packs runs at every start; the console's cost is UNVERIFIED and may
  be higher on its slower storage).
- **HUD-aware Live camera framing** (`sims2_camera_frame.c`, `sims2_camera_math.c`, called from `call_hor_plus` in `sims2_aspect.c`; `s2_camera_hud_reset` from the Live camera
  constructor hook in `sims2_touch.c`): in Live mode of the base game (not CAS, chooser, town, loading or options, and not Castaway) the projection is shifted vertically so the
  camera's focus point stays above the HUD panels that cover the bottom of the screen. It is not guarded, so it is linked on Switch; whether it triggers and how it looks at 16:9
  on the console is not known (UNVERIFIED). `PORT_OPTION_TOUCH_DIAGNOSTICS` would log `[camera-hud]` lines and nothing in the Switch launcher sets it.
- **Live UI width floor 800 to 1024 units** (`ui_desired_factor` in `sims2_settings.c`): the UI scale is capped so that 1024 units fit across the screen instead of 800. The
  Switch's default `ui_scale = 100` (`switch/launcher/ini_parse.c`, `mode_profile.c`) is below the cap at 1280 and at 1920 wide, so nothing changes by default; an ini `ui_scale`
  above 125 at 1280 wide (above 187 at 1920) is now capped lower than before (VERIFIED-SRC).
- The lot and family preview changes (stored thumbnails reused, stale ones discarded), the catalogue and Castaway changes (CAS pane shift, scene start hold, continuation
  coverage), the touch recogniser, the tooltip code: compiled into the Switch build where the files are in the sweep; the Castaway code is gated by `s2_is_castaway()` and the
  Castaway resolver is not in the Switch sweep. The Android app, Vulkan (`EXCLUDED_RENDER`), the Sims2Pack installer, `tools/build_android.py` and the new Android checks have
  no Switch effect. No speed, memory or playability claim is made for any of this.

**Not shown**: anything past the first presents (the game world, CAS, Live camera, previews, saves, a Downloads folder with packages); the console (the verdict is the owner's);
every Android device path (upstream states it has no fresh device run either). "Did not break" holds for the boot up to the first presents (frame 300, the splash) and for the
build, link and host checks, nothing beyond.

**Next**: the console run of the merged code is the owner's (copy only on request, NRO only, the usual backup first, and linked from the merged `main`). Things the owner could
look at on the console, all UNVERIFIED: the start time (the restore scan), a Downloads folder with packages, and the Live camera. `e17-va-below-2gib` and `graphics-presets`
are not part of this merge.

## Upstream 0.6-dev and 0.7-dev merged into main — links, never run by us

Upstream's `775a692` "Prepare The Sims 2 Android 0.7-dev" (2026-12-28), on top of `7e42385` "0.6-dev" (2026-12-23), was merged on
branch `upstream-0-7` as `35ae173` (622 files against `cc02adc`). On 2026-12-30 `git ls-remote upstream` showed nothing newer. The owner asked for it that day.

Upstream's own words (not verified by us): Pet Stories and Life Stories next to Legacy and Castaway, saved game export, new touch
controls and Back handling, two causes of Sims disappearing for a few frames on OpenGL ES fixed, settings kept after Restore Defaults, identical
lifted code shared between editions, mod conflict checks. On Switch only the Legacy edition is built.

**Before building an older checkout:**
- The lifter changed. `generated/` must be made again: `.venv/bin/python -X utf8 -B tools/lift_sims2.py --jobs 10`, then `build_generated`
  with `mode=patched` before the link. `tools/build_switch_generated.py` uses the checkout's own `generated/` when it has one.
- Upstream no longer tracks `research/ida/ijl15.{ida,switches}.json` (`tools/prepare_research.py` makes them with IDA). Without IDA, take them
  from history: `git show a84a70a:research/ida/ijl15.ida.json`. They stay local.

**What the merge needed on Switch:**

| What upstream did | Fix |
|---|---|
| `settings_commit.c` stores a changed option as the player's choice unless it is marked internal | the docked/handheld graphics profile marks its changes (`s2_setting_internal_begin/end`), `2baec9e`; `check_switch_graphics_presets.py` pins it |
| the minimal graphics preset moved to `graphics_preset.c`, its option manager private | own `option_manager` in the Switch block of `sims2_settings.c`; the preset check reads the new file |
| the gallery's `.nomedia` marker: `remove_directory` uses `fdopendir` and `unlinkat`, which libnx lacks | compiled out: there is no gallery on Switch |
| settings written with `link`, `fchmod` and `rename` | libnx's no-replace rename for a new file, `void_rename_replace` for an existing one, no `fchmod` |
| 42 new runtime sources; `stories_kernels.c` includes other sources | sweep manifest; those sources are part of the sweep's cache key |
| optional density runtime reserves the guest window with one `mmap` | not built on Switch; the block is marked for `check_guest_mem_routing.py` |
| new fixtures need Visual Studio | `audio_probe.py` uses the host compiler elsewhere, with sanitizers |

Checks that were already red on `main` and pass now: `check_determinism`, `check_switch_launcher`, `check_switch_kit_vs_launcher`, `check_switch_screen_size`.

**Evidence** (build `2baec9e`): `build_generated` patched `20261230-131618-d68438` (446 objects) and all `20261230-134700-5bdc6f`
(445); link `20261230-134700-e5890e`, NRO `e38dc34f`; `check_all` `20261230-140247-aa719e`: 111 passed, 3 failed. Two of
the three were probe programs without the new symbols (`check_switch_gles_compile`, `check_switch_m2_link`); fixed afterwards, each passes when
run alone. The third, `check_switch_m3_identity`, is red by design on a branch that holds upstream code.

On `main` after the merge (`2a7c7df`): link `20261230-140953-e14f59` and `check_all` `20261230-140954-0c3fbb`, 113 passed, 1 failed
(`check_tq`: its emulator smoke test has no keys here).

Not verified: no emulator run (its keys are not configured on this machine) and no console run of this build. `check_settings_xml.py`,
`check_graphics_preset.py` and `check_touch.py` did not run here (Windows paths or a missing build folder).

## Docker config versionada

All Dockerized Switch/Android jobs use versioned `compose.yml` files (see
[docs/sot/docker.md](docker.md)):
- `docker/switch/emulator/compose.yml` (`emulator` and `emulator-audio` services)
- `docker/switch/toolchain/compose.yml` (`toolchain` service)
- `docker/android-verify/compose.yml` (`android-verify` service)

To add a new job, define its service in `compose.yml` with `network_mode: none`,
`TZ=America/Sao_Paulo`, and `${SIMS2_UID}:${SIMS2_GID}`, and invoke it via
`docker --context <ctx> compose -f <compose.yml> run --rm --no-deps`.
`tools/check_docker_config.py` enforces the `TZ` variable and rejects any new raw
`docker run` outside `compose`; `network_mode: none` and the uid/gid mapping are a
convention reviewed by hand, not checked by the tool.
