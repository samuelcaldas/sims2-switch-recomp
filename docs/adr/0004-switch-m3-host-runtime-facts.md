# 0004 Switch M3 host runtime facts

Status: **spike record, not playable**. Date: 2026-12-04. Local only.
Spec: [M3 host runtime design](../superpowers/specs/2026-12-04-switch-m3-host-runtime-design.md). Plan:
[M3 host runtime plan](../superpowers/plans/2026-12-04-switch-m3-host-runtime.md).

This ADR records the facts the M3 host runtime port relies on, with their evidence marks. It claims no
hardware result, no rendering, audio, input or gameplay, and no emulator result yet. Marks:
**VERIFIED-SRC** (read in repo or libnx source), **VERIFIED-MEASURED** (a command was run),
**VERIFIED-RECON** (from the M3 compile recon: syntax-only `aarch64-none-elf-gcc -c` in the toolchain
image, not re-run), **INFERRED** (reasoned, not checked), **UNVERIFIED** (must be checked before it is
relied on). Rows marked EMULATOR-ONLY, when they exist, are emulator results, never hardware results.
`tools/check_switch_m3_facts.py` checks the ADR keywords, the 28 fact rows and the source facts.

## Fact table (spec findings 1-28)

| # | Finding | Mark |
|---|---|---|
| 1 | Compile clean as-is (syntax-only, `-D__SWITCH__ -DVOID_GUEST_BASE_RUNTIME`): registry, dircache, script, input, strings, iostat, eh (with `-D_longjmp=longjmp`), guest_jmp, hud, main, crt_native, user32, sims2_fast, sims2_settings, sims2_touch, sims2_cheats, sims2_cs_drag, sims2_audio, sims2_castaway_audio, d3d9_atc/ff/filter/format/resource/shader/texel, d3dx9, sims2_bc1/normalmap/shaderasm/text/ui_quality, s2r_format, s2r_texcache, s2r_translate. `pe.c` compiles with `-isystem /opt/devkitpro/portlibs/switch/include` (zlib). All d3d9/s2r files need that include for `GLES3/gl32.h`. The recon compiles used `-w`, which hid warnings (implicit declarations among them); the plan's Task 6 sweep recompiles without `-w` and supersedes this row. Nothing was link-checked. | VERIFIED-RECON (compile-only, `-w`) |
| 2 | Fail on missing POSIX/Linux/Android APIs that a header shim can supply: `sys/mman.h` (core, memory, zip_files, d3d9_texcache, s2r_shaderlib), `dlfcn.h` (core, threads, audio, d3d9_texcache, perf_hint), `sys/syscall.h` (zip_files, sims2_shims), `sys/prctl.h`, `sys/uio.h`/`pwritev` (readcache), `cpu_set_t`/`sched_*affinity` (readcache, threads, sims2_extender, d3d9_thread), `gettid` (threads, d3d9_device, d3d9_thread, s2r_gles), `clock_nanosleep` (system, d3d9_gl), `CLOCK_THREAD_CPUTIME_ID`/`CLOCK_PROCESS_CPUTIME_ID`, `pthread_getattr_np`, `getpriority`/`setpriority`, `mincore`, `timegm`, `sys/system_properties.h` (s2r_core, s2r_draw, s2r_gles, s2r_shaderlib), `android/native_window.h` (s2r_gles). | VERIFIED-RECON |
| 3 | Fail on things a header shim cannot supply (need guarded edits): newlib `struct tm` has no `tm_gmtoff`/`tm_zone` (kernel32, sims2_shims); newlib `struct sigaction` has no `sa_sigaction`, no `SA_SIGINFO`, no `siginfo_t.si_addr`, no `ucontext.h` (core fault handler, threads crash handler and hold-sample profiler); `g_mem_base` static initializer is not constant under `-DVOID_GUEST_BASE_RUNTIME` (core.c:25); JNI exports need `jni.h` (`s2r_core`: also reproduced by the desktop-stand-in preprocess, finding 24; the `files.c` JNI section is INFERRED, the clean recon run did not reach it); `UTIME_OMIT`, `FNM_CASEFOLD`, `statvfs` (files); guarding of `sims2_settings` `system_properties` use is INFERRED from a clean `-w` compile. | VERIFIED-RECON (tm, sigaction, `g_mem_base`, `s2r_core`); INFERRED (`files.c` JNI, `sims2_settings`) |
| 4 | Android-only, excluded on Switch: `android_main.c` (an empty TU without `VOID_ANDROID_APP`; JNI glue), `perf_hint.c`, `guest_mem_posix.c` (superseded by `guest_mem_switch`), the AAudio block of `audio.c` (compiled out without `VOID_ANDROID_APP`). `android/launcher/native/zipmount.c` is launcher code outside `host_sources()` and is excluded from M3 and from the sweep. | VERIFIED-RECON; VERIFIED-SRC (zipmount) |
| 5 | Not covered by the recon: host `com.c`, `dinput8.c`, `sims2_patches.c`, `sims2_rgb24.c`, `sims2_loading.c`, `sims2_previews.c`, `sims2_tooltip.c`, `sims2_resource.c`, `sims2_safe_quit.c`, `sims2_castaway_lifetime.c`; render `s2r_ff.c`, `s2r_filter.c`, `s2r_present.c`, `s2r_process.c`, `s2r_uifilter.c`; the MojoShader sources; `render_builtins()` output `s2r_builtins.inc`. Linking was not attempted by the recon. | VERIFIED-SRC (file list); UNVERIFIED (compile) |
| 6 | The Android build compiles **patched** generated sources: `override_source()` renames every `NATIVE_OVERRIDES` function to `<name>_lifted`, routes dispatch entry `0xA09AC040` to `sims2_resource_enumerate`, and applies extender, safe-quit and other patches that call `s2_*` host functions. `crt_native.c` defines `sub_A08264A0` and calls `sub_A08264A0_lifted`. The M2 Switch build compiles the raw sources, so linking the host would give duplicate and undefined symbols. `tools/build_desktop.py` reuses the same pipeline (`import build_android as B`, `B.override_source(origin, local_xmm=True)`, `B.resource_enumeration_source`, `B.render_builtins`) without the NDK. | VERIFIED-SRC; link failure INFERRED |
| 7 | `override_source()` reads the lifted image (`generated/input/Sims2EP9.exe`) for direct jump tables and checks it against `report.json`; it writes patched copies under `B.OUT/patched`. The image path is `B.ROOT / MODULE_IMAGES[...]` and the extra include flag is `source.parent.relative_to(B.ROOT)`, so the patch step must run with `B.ROOT` at the main checkout (where `generated/` lives) and `B.OUT` in the worktree; the resulting `-Igenerated/<module>` flag then resolves inside docker against the `/src/generated` mount. | VERIFIED-SRC; VERIFIED-MEASURED (finding 23, one file); INFERRED (docker `-Igenerated/<module>` resolution, checked on one file in plan Task 11a) |
| 8 | Boot sequence (`android/host/main.c` `void_game_main`): fault handlers, log open, extender init, `void_stat_start`, `void_guest_reserve`, `void_threads_init`, `void_dispatch_init`, `void_files_init(game, data)`, overlay, shader folder, registry, settings, language and registry seed, `void_modules_init("<game>/EP9/TSBin")`, `void_machine_enter`, then `void_call_guest(entry)` where `entry = base + AddressOfEntryPoint`. The same file defines `main()` under `#ifndef VOID_ANDROID_APP`. | VERIFIED-SRC |
| 9 | `pe.c` maps `Sims2EP9.exe` and `ijl15.dll` from `<image_dir>/<file>` (or an overlay path), and refuses an image whose size and CRC differ (`18662744` B, `0x503BF839`; `352256` B, `0x63A7E008`). Imports without a host shim become thunks that log `[void] unimplemented import <dll!name> called from <va>` and call `void_lift_trap`. | VERIFIED-SRC |
| 10 | `void_log` writes to stderr and a log file only (plus the Android log on Android). On Switch neither reaches the runner. | VERIFIED-SRC |
| 11 | The fault handler in `core.c` is diagnostic only: it logs the fault, dumps state and re-raises; it never resumes. Startup does not depend on SIGSEGV recovery (no guard-page growth, no lazy commit in the handler). | VERIFIED-SRC (handler); INFERRED (no other dependency) |
| 12 | `memory.c` uses `guest_mem_commit` both to commit and to change protection of already committed pages (`guest_protect`), maps execute protections to read (`host_prot`), and `PAGE_GUARD` to none. The Switch backend's `guest_mem_commit` books pages in the pool and fails for pages already committed, so re-protection would fail; `guest_mem_map_file` returns `ENOTSUP`. | VERIFIED-SRC |
| 13 | The Switch backing creates **one code-memory object and one kernel handle per 4 KiB page** (`svc_port_libnx.c` `map_one_page`). `Sims2EP9.exe` alone is about 4,556 pages. Horizon's per-process handle table limit is UNVERIFIED (commonly cited as 1024 entries: INFERRED). This is the first runtime blocker. | VERIFIED-SRC (per page); UNVERIFIED (limit) |
| 14 | `void_guest_reserve` passes `VOID_GUEST_BASE` as `want`; under `-DVOID_GUEST_BASE_RUNTIME` that is `g_void_guest_base`, which is 0 before the reservation, so the Switch port chooses the base. | VERIFIED-SRC (code); INFERRED (runtime behaviour) |
| 15 | libnx's default `__appInit` mounts the SD card (`fsdevMountSdmc()`, `nx/source/runtime/init.c:144`); `__libnx_exception_handler` is a weak hook; `threadCreate(Thread*, ThreadFunc, void*, void *stack_mem, size_t stack_sz, int prio, int cpuid)`. | VERIFIED-SRC (pinned libnx) |
| 16 | The toolchain image ships `libEGL.a`, `libglapi.a`, `libGLESv2.a`, `libdrm_nouveau.a` and `libz.a` under `/opt/devkitpro/portlibs/switch/lib`, and the GLES3/EGL/KHR/zlib headers. | VERIFIED-MEASURED (`ls` in the image) |
| 17 | In the worktree `reference/mojoshader`, `reference/dlmalloc` and `reference/libnx` are initialised at their pinned revisions; `memory.c`/`host.h` include dlmalloc. Whether the MojoShader port patch (`patches/mojoshader.patch`) is applied in the worktree copy is UNVERIFIED. | VERIFIED-MEASURED (`git submodule status`); UNVERIFIED (patch) |
| 18 | Ryujinx maps the guest SD card to `<root-data-dir>/sdcard`; the runner uses `--root-data-dir /tmp/ryu`. | INFERRED (to be probed, plan Task 2) |
| 19 | Nothing in `android/host` names WinMain; the well-defined, evidence-based marker is the host's call of the PE entry point (the CRT startup). A WinMain marker needs its VA derived from evidence. | VERIFIED-SRC (grep) |
| 20 | Host flags on Android: `-O2 -std=gnu11 -Wall -DRECOMP_TRACE -Iandroid/runtime -Iandroid/host` plus `-femulated-tls`; generated flags have no `RECOMP_TRACE`. Switch uses `-mtp=soft`; TLS behaviour of host code on libnx threads is UNVERIFIED. | VERIFIED-SRC (flags); UNVERIFIED (TLS) |
| 21 | Guest CreateThread runs host threads with a 32 MiB stack (`threads.c` `HOST_STACK_SIZE`, `pthread_attr_setstacksize`); the Android game thread uses 64 MiB. Whether libnx newlib `pthread_attr_setstacksize` honours these sizes is UNVERIFIED. | VERIFIED-SRC (sizes); UNVERIFIED (libnx) |
| 22 | `memory.c` on `__aarch64__`: `recomp_types.h:53-59` sets `VOID_GUEST_SEGMENTED 0`. The raw `mmap(PROT_NONE)` in `host_map_new` (`memory.c:119-123`) and the raw `mprotect`/`madvise`/`munmap`/`mmap(MAP_FIXED)` helpers (`memory.c:241-271`, between `GUEST_MEM_SEGMENTED_BEGIN` and `END`) sit inside `#if VOID_GUEST_SEGMENTED`; the non-segmented block (`memory.c:272-313`) calls only `guest_mem_*`, so on Switch (aarch64) the raw calls are not compiled. Preprocessing `memory.c` here with `-DVOID_DESKTOP_TEST` (x86_64, also segmented 0) leaves only libc `extern` declarations of `mmap`, `munmap`, `mprotect`, `madvise` and no call. Outside `memory.c`, `MAP_FIXED` appears only in `guest_mem_posix.c` (excluded on Switch) and `android/unpack/unpack.c` (not a host source). | VERIFIED-SRC; VERIFIED-MEASURED (desktop-stand-in preprocess); the Switch-toolchain preprocess is NOT RUN until plan Task 4 |
| 23 | Early feasibility, measured on this host: `import build_android` works without `pefile`; with `B.ROOT` and `B.GENERATED` set to the main checkout and `B.OUT` to a `/tmp` directory, `generated_sources()` returns 445 files, `override_source(sources[0], local_xmm=True)` returns `(<OUT>/patched/sims2-x86/sims2_A0000000.c, ['-Igenerated/sims2-x86'])`, and `render_builtins()` runs without glslang. `render_builtins()` writes under the module constant `RENDER_GEN`, computed at import from the worktree root (`build/arm64/gen`, git-ignored), not under `B.OUT`: Switch tools must also set `B.RENDER_GEN`. Not measured: `resource_enumeration_source`, the other 444 files, docker include resolution, `build_desktop.py`'s unrelated failure. | VERIFIED-MEASURED (partial) |
| 24 | Identity preprocess probe: `cc -E -P -DVOID_DESKTOP_TEST -D_GNU_SOURCE -Itools/desktop/include -Iandroid/runtime -Iandroid/host -Iandroid/render -Ireference/mojoshader <file>` exits 0, with no stub headers, for `android/host/{core,threads,main,files,audio,kernel32,sims2_shims,pe}.c` and `android/render/s2r_gles.c`, and fails for `android/render/s2r_core.c` on `jni.h`. This is a different model from `check_platform_guards.py --base` (the sot says its identity checks are SKIPPED on plain Linux: it models `__aarch64__` without desktop stubs). `VOID_PLATFORM_IS_SWITCH` is 0 under `VOID_DESKTOP_TEST`, so the check proves only that Switch guards are inert for that configuration. | VERIFIED-MEASURED |
| 25 | libnx `threadCreate` with `stack_mem == NULL` allocates stack, TLS and reent with `__libnx_aligned_alloc(0x1000, stack_sz + tls_sz + reent_sz)` and returns OutOfMemory if that fails; `stack_sz` must be a multiple of 0x1000 (`reference/libnx/nx/source/kernel/thread.c:88-125`). A 64 MiB game stack therefore comes from the process heap; the heap size available in title takeover is UNVERIFIED. | VERIFIED-SRC; UNVERIFIED (heap capacity) |
| 26 | Link-time unknowns a syntax-only compile cannot show: `pthread_setname_np` (`audio.c:853`, `d3d9_thread.c:207`, `registry.c:159`, `iostat.c:181`), `pthread_getcpuclockid` (`iostat.c:60`), `pthread_attr_setstacksize` (`threads.c:1745`, `system.c:283`). Whether libnx newlib provides them is UNVERIFIED until the probe (Task 3) and the link (Task 14a). | VERIFIED-SRC (call sites); UNVERIFIED (availability) |
| 27 | Host file code (`files.c`, registry, settings, log open, dircache, `opendir`/`realpath`/`getcwd`/`access`, relative joins) was never exercised with a device-prefixed path such as `sdmc:/switch/...`, which is what the NRO entry hands to `void_game_main`. | UNVERIFIED (Task 3 probe, Task 12b host test) |
| 28 | `d3d9_texcache.c:88` maps a file with `PROT_READ, MAP_SHARED`; `s2r_shaderlib.c:162` uses `PROT_READ, MAP_PRIVATE`; `zip_files.c:168` creates a file with `syscall(__NR_memfd_create, ...)`. A shim that rejects every `MAP_SHARED` breaks the first; a missing `__NR_memfd_create` breaks the third. | VERIFIED-SRC |

## Unverified before M3 is reached

| Finding | Settled by | Status |
|---|---|---|
| 13 (handle limit, per-chunk handles) | Tasks 3, 5 | Task 3 measured (1006 handles, emulator); Task 5 NOT RUN |
| 17 (MojoShader patch applied in worktree copy) | Task 6 | NOT RUN |
| 18 (Ryujinx SD card path) | Task 3 | measured in the emulator (EXE size matched) |
| 20 and 21 (TLS on libnx threads, pthread stack sizes) | Tasks 3, 15 | Task 3 measured (emulator); Task 15 NOT RUN |
| 25 (64 MiB game-thread stack from the libnx heap) | Tasks 3, 13, 15 | Task 3 measured (emulator); Tasks 13, 15 NOT RUN |
| 26 (`pthread_setname_np`, `pthread_getcpuclockid`, `pthread_attr_setstacksize` at link) | Tasks 3, 14a | Task 3: `pthread_setname_np` undeclared or failing; Task 14a NOT RUN |
| 27 (device-prefixed `sdmc:` paths in host file code) | Tasks 3, 12b | Task 3: stat, opendir, fopen OK; Task 12b NOT RUN |
| 5 (compile of files the recon did not cover) | Tasks 6-10 | NOT RUN |

M3 is never declared reached while any row here, or any probe or gate row below, is NOT RUN.

## Contract conformance

The Switch backing uses fixed 2 MiB chunks (one code-memory object and one kernel handle per chunk),
with pages tracked inside the chunk. A chunk is mapped on the first commit of any of its pages and
unmapped when its last committed page is decommitted. Newly committed pages are zero-filled by the
backend's memset; re-committing a committed page preserves contents (finding 12).

Deviation: decommit and reset return memory to the host only at chunk granularity. `guest_mem.h`
decommit does not promise memory return, but reset does ("return their memory to the host"). This
chunk-granular reset is a written contract deviation. Owner approval: **APPROVED (2026-12-04)**.
The owner accepted option 1: `reset` zero-fills the range and returns memory to the host only for
whole free chunks (partial resets keep the chunk committed). The approval covers exactly this
behaviour; the Task 5 test must prove the zero-fill and the test or gate must record the resulting
committed-memory consumption, so the cost of the deviation is measured and not assumed.

Future goal (owner-requested, NOT scheduled, NOT part of M3): after the game runs in the emulator,
add a host allocator on top of the chunks that coalesces freed regions and so removes this deviation
(partial resets would release memory). It is a new component, too large for the spike; revisit once
consumption numbers from the emulator gate show whether it is needed.

Implemented in Task 5 (`switch/platform/guest_mem_switch.c`, `page_bitmap.c`, `backing_config.h`):

- Superseded in part by [ADR 0012](0012-switch-guest-backing-pool.md): the chunk is 256 MiB and the pool 4 to 8 chunks.
- Constants: `SWITCH_CHUNK_BYTES` 2 MiB, `SWITCH_BACKING_POOL_BYTES` 768 MiB, `SWITCH_HANDLE_BUDGET` =
  pool / chunk = 384 (derived; a compile-time assert in `guest_mem_switch_check.c` pins it). The budget is a
  backend field (`guest_mem_switch_set_handle_budget`) so tests inject a small one.
- The page pool counts chunks. A per-page committed bitmap (`page_bitmap`) tracks guest pages. Invariant: a mapped
  chunk has at least one committed page; a chunk mapped by a failing commit is the one with none, which is how the
  rollback finds only its own chunks.
- Commit maps each missing chunk with one `map_pages(chunk_base, 2 MiB)` call and zero-fills newly committed pages
  (the source memory is stale after a remap); committed pages keep contents. Over budget: -1/`ENOMEM`, log
  `SVC_FAIL handle budget`, nothing mapped. Over pool: -1/`ENOMEM`, nothing mapped.
- Decommit clears bits and unmaps a chunk when its last committed page goes. Reset unmaps and remaps only chunks
  wholly inside the range (memory returned) and zero-fills everything else in place (memory kept). That is the
  deviation above. On a failed re-commit the range is left decommitted.
- `guest_mem_reserve` rejects an unaligned `want` (`EINVAL`, no port call) and a port base that is not chunk
  aligned (port reservation released, `EINVAL`). The libnx port searches `span + 2 MiB` and rounds the base up.
- libnx port: one code-memory object per `map_pages` call; sizes are page aligned and at most one chunk
  (`EINVAL` otherwise; the backend only passes whole chunks); each source chunk is 2 MiB aligned inside the pool
  allocation; `prepare_backing` takes 4 KiB pages and rounds up to chunks.
- Backend peak and live chunks: `guest_mem_switch_stats` (printed by Task 13's heartbeat).
- Window self-test: the four test pages share one chunk, so its port log is prepare, reserve, map, fill, unmap, map,
  fill, unmap, release (reset keeps the chunk, no port call). The two "dirty previous page" scenarios were dropped:
  they relied on a 4 KiB page map and the fake now fills mapped chunks with stale `0xEE`, which the backend must zero.
- Host results (this host, `cc`): an image-sized commit of 4,556 pages is exactly 9 `map_pages` calls and 9 live
  handles (budget 384); the commit reads zero over stale chunk memory. VERIFIED-MEASURED (host fake port).
- Emulator (EMULATOR-ONLY, not hardware): the rebuilt M2 self-test NRO (`tools/build_switch.py --output
  /tmp/switch-m3-selftest`) with `--marker SIMS2_SWITCH_WINDOW_OK --timeout 120` exited 0 and printed
  `SIMS2_SWITCH_WINDOW_BASE 0xd5b200000 span 0x100000000` (2 MiB aligned) then `SIMS2_SWITCH_WINDOW_OK
  5ed7b5b151232325`. Large-commit behaviour in the emulator (9 chunks) is NOT RUN until Task 15.

## Early feasibility

Task 0 probes, run 2026-12-04 on base eb2fd61, nothing committed. Mark: VERIFIED-MEASURED.

- `cd tools && python3 -c "import build_android as B; ..."`: import works without `pefile`;
  `B.ROOT` is the worktree root, `B.OUT` is `<worktree>/build/arm64`, `len(B.host_sources())` is 62.
- With `B.ROOT`/`B.GENERATED` at the main checkout, `B.OUT` and `B.RENDER_GEN` under `/tmp/switch-m3-feas`:
  `generated_sources()` returned 445; `override_source(sources[0], local_xmm=True)` returned
  `/tmp/switch-m3-feas/patched/sims2-x86/sims2_A0000000.c` with `['-Igenerated/sims2-x86']`;
  `render_builtins()` wrote `/tmp/switch-m3-feas/gen/s2r_builtins.inc`.
- `resource_enumeration_source(local_xmm=True)` returned
  `/tmp/switch-m3-feas/native-generated/sims2_resource_enum.c` (flags were not recorded).
- Identity preprocess (`cc -E -P -DVOID_DESKTOP_TEST -D_GNU_SOURCE -Itools/desktop/include
  -Iandroid/runtime -Iandroid/host -Iandroid/render -Ireference/mojoshader <file>`): exit 0 for
  `android/host/{core,threads,main,files,audio,kernel32,sims2_shims,pe}.c` and
  `android/render/s2r_gles.c`; exit 1 for `android/render/s2r_core.c` (`jni.h` missing).
  Only a benign `_GNU_SOURCE redefined` warning appears for host files.
- No owner input was needed; Tasks 6 and 11a may start.

## Memory paths

Task 4. Which `android/host/memory.c` paths are compiled and called on aarch64 Switch
(`VOID_GUEST_SEGMENTED 0`, selected by `recomp_types.h` for `__aarch64__`).

| Function (`memory.c`) | Compiled on aarch64 | Reaches host mapping calls | Mark |
|---|---|---|---|
| `host_map_new` (raw `mmap`, `MAP_FIXED_NOREPLACE`) | no (segmented ARM32 only) | none: not in the preprocessed output | VERIFIED-MEASURED (preprocess) |
| `guest_protect`, `guest_discard`, `guest_release`, `guest_map_view`, `guest_zero_pages` (raw variants) | no (segmented ARM32 only) | none | VERIFIED-MEASURED |
| `guest_protect`, `guest_discard`, `guest_release`, `guest_map_view`, `guest_zero_pages` (non-segmented block) | yes | `guest_mem_commit`, `guest_mem_decommit`, `guest_mem_map_file`, `guest_mem_reset` only | VERIFIED-SRC |
| any call of `mmap`, `munmap`, `mprotect`, `madvise` in preprocessed `memory.c` | host preprocess (x86_64 desktop) and `aarch64-none-elf-gcc -E -D__SWITCH__` in `sims2-switch-toolchain`: 0 calls | `tools/check_switch_m3_memory_paths.py` PASS | VERIFIED-MEASURED |

`tools/check_guest_mem_routing.py` scans the source text of `memory.c` (outside
`GUEST_MEM_SEGMENTED_BEGIN/END` regions inside `#if VOID_GUEST_SEGMENTED`) and builds the host
programs; it does not preprocess for aarch64. The new check complements it on the preprocessed text.
No guarded edit of `memory.c` is needed, so Task 7 may reject `MAP_FIXED` once this check stays green.
The aarch64 preprocess uses empty stand-ins for `sys/mman.h` and `sys/prctl.h` (newlib lacks them until
the `switch/compat` headers exist); the real headers take precedence once present.

Backend decisions (Task 4, `switch/platform/guest_mem_switch.c`):

- Re-commit of already committed pages keeps their contents and makes no port call; only new pages are
  mapped and zero-filled. A later failure undoes only the runs this call mapped.
- Horizon pages stay read-write: no fault handler, no hardware protection. `GUEST_MEM_NONE`, `R` and `RW`
  are accepted; `RX` and `RWX` stay `ENOTSUP` (`host_prot` maps execute to read).
- `guest_mem_map_file` supports private views only (`shared != 0` is `EINVAL`): the range is committed,
  `pread` copies the file, the tail past end-of-file is zero, and a read error decommits the range.
  A view is a copy, so later file changes are not visible (INFERRED to be acceptable for the two read-only images).

## Host paths

Task 12b. Every path `void_game_main(game, data, images, 0)` and the files it calls derive, for the M3 arguments
`game = sdmc:/switch/sims2/game`, `data = sdmc:/switch/sims2/userdata` (`M3_USER_DATA`), `images = sdmc:/switch/sims2/images`.
Decision: the log, registry and settings files live under `data`; nothing is written under `game` or `images`.
Marks: HOST-TESTED = exercised by `android/tools/sdmc_paths_check.c` on a host directory literally named `sdmc:`
(`python3 tools/check_switch_m3_paths.py`); DERIVED = read from the cited line, not executed by the test;
DEVICE UNVERIFIED = needs the Task 3 libc probe rows (`fopen`, `opendir`, `stat` on `sdmc:`) and Task 15.

| Path | Source | Switch value | Mark |
| --- | --- | --- | --- |
| `data` directory | `main.c:136` `mkdir(data)` | `sdmc:/switch/sims2/userdata` | DERIVED |
| log file | `main.c:138` `void_log_open("%s/sims2.log")` | `userdata/sims2.log` | HOST-TESTED, DEVICE UNVERIFIED |
| `void_files_init` game root | `files.c` `void_files_init`, `game_root` | `sdmc:/switch/sims2/game`, must exist (guarded fail-fast, below) | HOST-TESTED |
| `void_files_init` mounts | `files.c` `add_mount` x7 | `userdata/{Temp,Documents,AppData,PublicDocuments,ProgramData,drive_c}` and `game` for `C:\Games\The Sims 2 Legacy` | HOST-TESTED (all new files stay under `userdata`) |
| drive-root folders | `files.c` `root_dirs` | `userdata/drive_c/{Games,ProgramData,Users,Users/Player,Users/Public,Windows}` | HOST-TESTED |
| diagnostics traces | `files.c` `iotrace`, `pathtrace` | `userdata/iotrace*.log`, `userdata/pathtrace*.log`, only when the flag file exists | DERIVED |
| TS2 extender profile | `main.c:145` `s2_extender_init(data)` | `userdata/TS2Extender.ini` (read only) | DERIVED |
| overlay | `main.c:170` `void_files_overlay("%s/overlay")` | `sdmc:/switch/sims2/images/overlay` (absent is accepted) | HOST-TESTED |
| shader library folder | `main.c:174` `s2r_lib_set_folder("%s/shaders")` | `sdmc:/switch/sims2/images/shaders` (read only; M3 needs it absent) | DERIVED |
| registry | `main.c:179`, `registry.c:241` `"%s/registry.txt"` | `userdata/registry.txt` (written through `registry.txt.tmp` and `rename`) | HOST-TESTED, DEVICE UNVERIFIED |
| settings (userProps.xml) | `sims2_settings.c:1010` | `userdata/Documents/EA Games/The Sims 2 Legacy/Config/userProps.xml` (read, rewritten only when it exists) | DERIVED |
| minimal-graphics backup | `sims2_settings.c:996` | beside `userProps.xml` | DERIVED |
| language file | `main.c:190`, `sims2_shims.c:968` | `userdata/language.txt` (read only) | DERIVED |
| binaries | `main.c:194` `"%s/%s", game, "EP9/TSBin"` | `sdmc:/switch/sims2/game/EP9/TSBin` (`Sims2EP9.exe`, `ijl15.dll`) | HOST-TESTED (a read through `void_path_to_host`) |
| directory-cache opt-out | `dircache.c:60` | `userdata/nodircache` flag file | DERIVED |
| shader cache and dumps | `d3dx9.c:643-712`, `d3d9_shader.c:440` | `userdata/shadercache/...`, `userdata/shaderdump/...` | DERIVED |

Findings:
- The colon in `sdmc:` is not treated as a drive letter by `opendir`, `stat`, `access` or the relative join; the guest-visible
  `C:\...` names are translated by `files.c` mounts and do not involve the host prefix. HOST-TESTED.
- `add_mount` runs `mkdirs` on every mount directory, the game root included, so the old `stat(game_root)` check in
  `void_files_init` could never fail: a missing game directory was created empty and init returned success. RED before the edit
  (the test saw success and a new `absent` directory). One guarded edit in `files.c`: on Switch (and under the host-test macro
  `VOID_FILES_REQUIRE_GAME_ROOT`, defined by no real build) `void_files_init` stats the game root first, logs
  `[void] game root <path> is missing` and returns 0, which `main.c` reports as `STOP host-stage-failed files`. Desktop and Android
  keep their behaviour (the block is preprocessed out; `check_switch_m3_identity.py` covers `files.c`).
- `void_files_init` appends to a static mount table and is meant to run once; the failing-directory case therefore runs in a
  forked child before the parent's own init. Calling it twice in one process overflows `mounts[8]` (fortify abort).
- Test limits: `void_files_std_init`, guest handles and the zip mount (`zm_from_env` returns NULL) are stubbed or not run;
  unreferenced renderer and guest-memory symbols are left unresolved (`--unresolved-symbols=ignore-all`) and a call would crash the test.
  The log code is the slice of `core.c` from `log_lock` to the dispatch section, compiled unchanged on the desktop stand-in.
- Nothing here claims libnx or Ryujinx behaviour of `sdmc:`; that is the Task 3 probe and Task 15.

## Compile sweep

Baseline, Task 6 (2026-12-04, `python3 tools/build_switch_runtime.py --compile-only`, devkitA64 GCC 15.2.0 in Docker, before any shim or guarded edit; VERIFIED-MEASURED, emulator not involved). Snapshot: `switch/m3_compile_sweep.json`.

- Files in the sweep: 79 = 58 host (`B.host_sources()` 62 minus `android_main.c`, `perf_hint.c`, `guest_mem_posix.c`, `zipmount.c`) + 12 render (14 minus `s2r_vulkan.c`, `s2r_vkdriver.c`) + 9 MojoShader. The Castaway resolver is not listed (report absent); `switch/compat` and `switch/runtime` have no `.c` yet. Pass 59, fail 20.
- Failing (first error only; later errors are unknown until the first is fixed): missing headers `sys/mman.h` (core, memory, zip_files, s2r_shaderlib), `dlfcn.h` (audio, d3d9_texcache, threads), `sys/uio.h` (readcache), `sys/syscall.h` (sims2_shims), `jni.h` (s2r_core), `sys/system_properties.h` (s2r_draw), `android/native_window.h` (s2r_gles); missing declarations `gettid` (d3d9_device), `clock_nanosleep` (d3d9_gl, system, s2r_present), `cpu_set_t` (d3d9_thread, sims2_extender), `UTIME_OMIT` (files), `tm_gmtoff` (kernel32).
- Files the recon did not cover (spec finding 5), all VERIFIED-MEASURED: `com.c`, `dinput8.c`, `sims2_patches.c`, `sims2_rgb24.c`, `sims2_loading.c`, `sims2_previews.c`, `sims2_tooltip.c`, `sims2_resource.c`, `sims2_safe_quit.c`, `sims2_castaway_lifetime.c`, `s2r_ff.c`, `s2r_filter.c`, `s2r_process.c`, `s2r_uifilter.c` pass; `s2r_present.c` fails (`clock_nanosleep`); all nine MojoShader sources pass. `s2r_builtins.inc` was generated by `B.render_builtins()` into `build/switch/gen` (no glslang needed); the files that include it compile except where an earlier include fails. Also failing but not in the recon list: `sims2_extender.c` (`cpu_set_t`).
- MojoShader patch (finding 17): the submodule's `profiles/mojoshader_profile_glsl.c` hash differed from `dependencies.json` `patched_files`, so the tool ran `prepare_dependencies.prepare("mojoshader", "dlmalloc")` (it patched the working tree of both submodules; no submodule pointer change is committed).
- MojoShader flags: the machine flags, the `-D` flags of `B.MOJO_FLAGS`, `-O2 -w -Ireference/mojoshader -Iandroid/runtime` (`mojoshader_version.h` lives in `android/runtime`; without it all nine fail).

Task 7 (`sys/mman.h`, `sys/uio.h`, `compat_mman.c`, `compat_uio.c`; host-tested with `cc`, sweep VERIFIED-MEASURED in Docker): the sweep now has 81 files (the two compat sources, both pass); pass 61, fail 20. No file flipped to pass: the `sys/mman.h` and `sys/uio.h` blockers are gone and each file now stops at its next missing header or type: `core.c` -> `dlfcn.h`, `memory.c` -> `sys/prctl.h`, `readcache.c` -> `cpu_set_t` (line 305), `zip_files.c` -> `sys/syscall.h` (it also needs Task 10's memfd edit), `s2r_shaderlib.c` -> `sys/system_properties.h`. Those are Task 8a-8c and Task 10 items, not hidden. The `memory.c` mapping check (`check_switch_m3_memory_paths.py`) now preprocesses with the real `sys/mman.h`; because the header renames calls to `compat_*`, the check also matches `compat_mmap` and friends (declarations excluded) so a raw mapping call cannot hide behind the macro. The shim rejects `MAP_FIXED` only because that check is green.

## Semantic decisions

Task 8a (`dlfcn.h`, `sys/syscall.h`, `sys/prctl.h`, `sys/system_properties.h`, `android/native_window.h`, `compat_process.c`, `compat_seams.h`; host-tested with `cc`, cross-compiled with devkitA64 GCC in Docker, sweep VERIFIED-MEASURED). `ls` in the toolchain image: none of the five headers exists in newlib, so none is a wrapper. The headers rename their functions to `compat_*` by macro (like Task 7) so host tests do not clash with glibc.
- `dlopen`/`dlsym`/`dladdr` are inert (`dlerror` is "dlopen unavailable on Switch"). `d3d9_texcache.c` therefore never loads `libs2texconv.so`; `core.c`/`threads.c` backtrace and hold-site symbolisation get no module base. Behaviour change vs Android, accepted for the spike.
- `gettid()` is an atomic per-thread counter, not a kernel id. Grep of every use: `s2r_gles.c:275,452` (same-thread comparison, safe), `d3d9_thread.c:206` and `d3d9_device.c:496` (ids handed to `void_perf_hint_start`, whose source `perf_hint.c` is not built on Switch, safe), `threads.c:430,531,1661` (stored as `holder_host_tid`/`main_guest_tid`). Kernel-id use: `threads.c:255` sends `syscall(SYS_tgkill, getpid(), tid, ...)` with `holder_host_tid`. `SYS_tgkill` is deliberately not defined, so that line does not compile; it needs a guarded edit in Task 10 (hold sampler off on Switch). `threads.c:1670` (`main_guest_tid` consumer) is not yet inspected and is a Task 9/10 item.
- `__NR_memfd_create` is not defined (`zip_files.c:168`, Task 10).
- `pthread_getcpuclockid` resolves in libnx (Task 3 bit 1), no shim. `pthread_setname_np` (bit 0 clear) is NOT provided yet: it needs a declaration and a no-op body, deferred to the Task 8b pthread wrapper (callers: `audio.c`, `iostat.c`, `registry.c`, `d3d9_thread.c`, `s2r_gles.c`). Not hidden: those files fail until 8b.
- Sweep: 82 files (the new `compat_process.c` passes); pass 66, fail 16. Flipped to pass: `d3d9_texcache.c`, `memory.c`, `s2r_draw.c`, `s2r_shaderlib.c`. `compat_set_core_mask` is declared in `compat_seams.h` for Task 8c and unused here.

Task 8b (wrapper headers `sched.h`, `time.h`, `unistd.h`, `fnmatch.h`, `pthread.h`, `sys/resource.h`, `compat_wrappers.c`) and Task 8c (`compat_nx.c`, the only file that includes libnx; seams `compat_random_fill` = `randomGet`, `compat_sleep_ns` = `svcSleepThread`, `compat_set_core_mask` = `svcSetThreadCoreMask` with preferred core -2, `compat_thread_stack` = `threadGetSelf()->stack_mem`/`stack_sz`, -1 when the thread has no libnx-owned stack). Decision table (every row INFERRED: none was measured on a device or in the emulator; consumers are the files that call the shimmed function):

| Decision | Reason | Mark | Consumers |
|---|---|---|---|
| UTC offset 0 (`switch_utc_offset_seconds` returns 0, `tm_gmtoff` 0) | Horizon exposes no time zone to a title without the time service; local time equals UTC. OWNER ACKNOWLEDGEMENT PENDING (spec "What the owner must supply"); the facts check keeps it listed until acknowledged | INFERRED | `kernel32.c` (`tm_gmtoff`), `files.c` timestamps |
| CPU-time clocks mapped to `CLOCK_MONOTONIC` | newlib has no per-thread/process CPU clock; wall time overstates CPU time, only profiling counters are affected | INFERRED | `core.c`, `iostat.c`, `threads.c` stat code |
| ENOSYS for unknown syscalls | Horizon has no syscall table; the callers that need a real syscall are guarded in Task 10 (`SYS_tgkill`, `memfd_create`) | INFERRED | `sims2_shims.c`, `threads.c`, `zip_files.c` |
| gettid is an atomic per-thread counter | no kernel thread id is reachable from newlib; same-thread comparisons and perf-hint ids are safe, the kernel-id use `threads.c:255` (`SYS_tgkill`) is a Task 10 guarded edit (grep result in Task 8a above) | INFERRED | `threads.c`, `d3d9_thread.c`, `d3d9_device.c`, `s2r_gles.c` |
| getpriority/setpriority return 0 | Horizon thread priority is not a nice value; the audio thread priority request is dropped | INFERRED | `audio.c:384` |
| MAP_SHARED read-only served as a private copy; writable MAP_SHARED fails with ENOTSUP | a copy is indistinguishable for a read-only consumer; nothing is shared between processes on Horizon | INFERRED | `d3d9_texcache.c:88` |
| mprotect is a no-op returning 0 | shim mappings are heap blocks with no hardware protection on Horizon (guest window protection is handled separately by the backend) | INFERRED | `memory.c`, `zip_files.c` callers of the shim |

Task 8c sweep (VERIFIED-MEASURED, devkitA64 GCC in Docker, 84 files incl. `compat_nx.c` and `compat_wrappers.c`, both pass): pass 77, fail 7. Flipped to pass: `audio.c`, `d3d9_gl.c`, `d3d9_device.c`, `d3d9_thread.c`, `readcache.c`, `sims2_extender.c`, `system.c`, `s2r_gles.c`, `s2r_present.c`. Correction found here: the Task 8b `unistd.h` wrapper did not declare `gettid` (Android gets it from `unistd.h`), so `d3d9_device.c`, `d3d9_thread.c` and `s2r_gles.c` stopped at `gettid`; the wrapper now declares `compat_gettid` and redirects `gettid` on the Switch build only. Still failing, each is a Task 10 item, not hidden: `core.c` (non-constant initializer, line 25), `files.c` (`UTIME_OMIT`/`utimensat` are not provided by the 8b wrappers although the plan lists them), `kernel32.c` (`tm_gmtoff`), `sims2_shims.c` (`sys/random.h`), `threads.c` (`ucontext.h`), `zip_files.c` (`__NR_memfd_create`), `s2r_core.c` (`jni.h`). `compat_nx.c` is only compiled here, never linked or run (cross-compile VERIFIED-MEASURED, behaviour UNVERIFIED until Task 15).

Task 10 (guarded edits and one wrapper; sweep VERIFIED-MEASURED in Docker, identity VERIFIED-MEASURED on the desktop stand-in only). The sweep is clean: 84 files, pass 84, fail 0 (snapshot updated; `check_switch_m3_sweep.py` now also fails if the snapshot lists any failure). The five files that still failed after Task 9 were:
- `kernel32.c` (10a): `GetTimeZoneInformation` (about lines 198-209) and `FileTimeToLocalFileTime` (about lines 224-230) read `switch_utc_offset_seconds(now)` and the zone name `"UTC"` under `#if VOID_PLATFORM_IS_SWITCH`. INFERRED (offset 0, owner acknowledgement still pending, see the decision table).
- `sims2_shims.c`: `#include <sys/random.h>` compiled out on Switch (getrandom goes through the Task 8a `syscall` shim, `SYS_getrandom`); `utc_offset_seconds` (about lines 710-717) uses `switch_utc_offset_seconds`. The only `syscall(SYS_*)` use in this file is `SYS_getrandom` (line 136), which compiles against the shim; runtime behaviour UNVERIFIED.
- `zip_files.c` (10e): `s2_zip_memory_fd` (about lines 168-185) returns -1 with `ENOSYS` and logs `[void] zip view unavailable on Switch`. Its only caller is `mmioOpenA` for archived files (`sims2_shims.c:816`); the images are read by `pe.c` through `s2_read_file`, TSData is out of M3. Any later milestone that needs zip views must replace this with a `pread` into heap memory.
- `s2r_core.c` (10d): `#include <jni.h>` and the two JNI exports `nativeRenderer` / `nativeRendererActive` (about lines 25-27, 781-814, 827-end) are under `#if !VOID_PLATFORM_IS_SWITCH`; `void_app_cache_dir` stays. The stub `jni.h` assumption of Task 9 is MEASURED: the identity preprocess reports `android/render/s2r_core.c SAME` with the single empty stub `jni.h`.
- `files.c` (10b): no `android/` edit. Its JNI section is already under `VOID_ANDROID_APP` (finding 3 was INFERRED and is now VERIFIED-SRC). `UTIME_OMIT` and `UTIME_NOW` come from the new missing-only wrapper `switch/compat/include/sys/stat.h`. Link-time availability of `utimensat`/`futimens` is not checked here; it is a Task 14b item. The guest-facing `first-file-open` milestone hook of spec 10b is NOT added in this task: `switch_milestone_stop` is defined only in Task 12, so it is a Task 12 follow-up.
- Groups 10c (`audio.c`), 10f (`d3d9_texcache.c`), 10g (`s2r_shaderlib.c`), 10h (affinity, `gettid`, properties, `readcache.c`) needed no edit after Tasks 7-8c: they already pass.

Identity (`tools/check_switch_m3_identity.py`): `core.c`, `kernel32.c`, `main.c`, `sims2_shims.c`, `threads.c`, `zip_files.c`, `s2r_core.c` are SAME for the base and the working tree; stub headers used: `jni.h` only. Two tool fixes found here: the preprocess now runs with `LC_ALL=C` (a localized "No such file" message defeated the stub detection), and `git archive` leaves the MojoShader submodule empty, so both sides now use the working-tree `reference/mojoshader`. `VOID_PLATFORM_IS_SWITCH` is 0 in this configuration, so this proves only that the guards are inert there. Android NDK identity: NOT RUN (no NDK on this host).

## Memory budget

| Item | Size | Mark |
|---|---|---|
| Emulator process budget | about 3.2 GiB | VERIFIED-MEASURED in M2 (ADR 0002), emulator only |
| Code (M2 NRO 131 MB; M3 `sims2_m3.nro` 146,479,301 B, ELF `.text` 137,242,160 B, whole text segment 144,237,734 B) | about 144 MB resident code plus 2.2 MB data and 13.6 MB bss | VERIFIED-MEASURED (Task 14b, `aarch64-none-elf-size`); fit in the emulator UNVERIFIED (Task 15) |
| Guest window backing pool | 768 MiB = 384 chunks of 2 MiB | design constants (`backing_config.h`, budget derived); image commit = 9 chunks VERIFIED-MEASURED on the host fake port; sufficiency in the emulator UNVERIFIED (Task 15) |
| Game thread stack (libnx heap, finding 25) | 64 MiB | VERIFIED-SRC (size); fit UNVERIFIED |
| Guest threads (`HOST_STACK_SIZE`, newlib pthread) | 32 MiB each | VERIFIED-SRC (size); count unknown |
| Host heap (dlmalloc, zip, texture and shader copies, shim mappings) | unknown | UNVERIFIED |

The handle budget derives from the pool (`SWITCH_BACKING_POOL_BYTES / SWITCH_CHUNK_BYTES`, 384). Peak
live chunks per gate row: NOT RUN (Task 5 and Task 15 fill this section).

## Generated build

Measured on 2026-12-04 (host build in Docker, `docker-dev`, image `sims2-switch-toolchain`, devkitA64 GCC 15.2.0). Compile only; nothing is linked or run here. VERIFIED-MEASURED.

| Key | Value |
|---|---|
| `command` | `python3 tools/build_switch_generated.py --all --variant patched --jobs 16` (exit 0, no GCC error or rejected patched file, so the Task 11b stop rule did not trigger) |
| `wall time` | 864 s from launch to exit (the tool reports 798.6 s of compile elapsed time); 442 cache misses, 4 cache hits (objects already cached from earlier runs) |
| `peak RSS` | 1007 MB for the largest single compile job (`sims2_A0158000.c`, per-job RSS from the tool log); host `MemAvailable` fell from 18.7 GB to 11.0 GB during the build, about 7.6 GB for 16 parallel jobs (system-wide sampler every 5 s, so it includes other host activity) |
| `object count` | 446 objects in `build/switch/gen-patched/obj` (445 generated sources plus `sims2_resource_enum`), 295,222,096 bytes on disk (du -sb, directory entry included), `.text` total 131,395,916 B |
| `patched files` | 445 of 445 generated sources compile from a patched copy under `build/switch/patched` (`override_source(..., local_xmm=True)` output differs from the origin), 445 carry extra include flags; the enumeration source is native and unpatched |
| `native override` | `aarch64-none-elf-nm` over all 446 objects: `sub_A08264A0_lifted` is defined (`T`) once, in `sims2_A0820000.o`; `sub_A08264A0` is defined in no object and is undefined (`U`) in the others, so only `crt_native.c` (linked in Task 14a) can define it |

Not yet measured here: whether the objects link (Tasks 14a, 14b) or run (Task 15).

## Link results

Measured on 2026-12-04 (Docker `docker-dev`, image `sims2-switch-toolchain`, devkitA64 GCC 15.2.0), compile and link only; nothing is run. VERIFIED-MEASURED. Task 14b adds sizes, veneer count and the undefined-symbol snapshot (below).

**Link-time RED (first link that reached the linker, 632 `undefined reference` lines, 33 distinct symbols; the raw output is kept in `/tmp/switch-m3-link/undefined-first-raw.txt`).** An earlier attempt failed only on `cannot find -lnx` (the Makefile branch lacked `-L$(LIBNX)/lib`) and is not counted.

| Group | Symbols | Fix (all in `switch/`, no generated code touched) |
|---|---|---|
| C++ runtime of the Mesa static libs (`libEGL.a`, `libglapi.a`) | `operator new/delete` variants, `__cxa_guard_acquire/release`, `std::_Rb_tree_*`, `std::__detail::_List_node_base::*`, `std::__throw_*`, `_Prime_rehash_policy::_M_need_rehash` (about 580 lines) | add `-lstdc++` to the M3 `LIBS` |
| POSIX functions newlib declares but does not define | `pread`, `pwrite`, `posix_memalign`, `pause`, `dirfd`, `fstatat`, `unlinkat`, `utimensat`, `futimens` | new `switch/compat/compat_posix_gaps.c`; semantic decisions in its header comment: `pread`/`pwrite` are seek-transfer-restore under one mutex (atomic only against each other), `dirfd`/`fstatat`/`unlinkat` fail with `EOPNOTSUPP` (the shader-cache trim in `d3d9_shader.c` skips its entries), `utimensat`/`futimens` fail with `ENOSYS` |
| Launcher zip mount (spec finding 4: `zipmount.c` is not a runtime source, but `zip_files.c` calls it) | `zm_from_env`, `zm_find`, `zm_pread`, `zm_list`, `zm_count` | new `switch/runtime/switch_zipmount_stub.c`: no zip mount exists on Switch, `zm_from_env` returns NULL **Superseded at `b526f5d`:** the stub is gone; the real `zipmount.c` is a runtime source and the stored game ZIP is mounted through it (bring-up iteration 6). |
| M2 heartbeat | `heartbeat_run` | `switch/src/heartbeat.c` joins the M3 source list |

**Link result.** After the fixes `python3 tools/check_switch_m3_link.py` exits 0: no `multiple definition`, no `undefined reference`, no `relocation truncated to fit`, `host_runtime_stubs` absent from `build/switch/m3/sims2_m3.map`, `crt_native` objects linked. Native override (nm over the objects): `sub_A08264A0` is defined (`T`) in `android__host__crt_native.c.o` and in no generated object, and `sub_A08264A0_lifted` is defined in a generated object. Link wall time of the check (docker make incl. the three small compiles and the ELF/NRO steps) about 4.6 minutes. Output: `sims2_m3.elf` 177,741,592 B, `sims2_m3.nro` 146,479,301 B (links with default section GC; the sizes and veneer count are rechecked in Task 14b). The link does not show the NRO runs: Task 15 NOT RUN.

**Task 14b results (VERIFIED-MEASURED, 2026-12-04, same ELF as above, nothing run).**

| Item | Value |
|---|---|
| Link wall time | about 4.6 min (Task 14a docker make incl. three small compiles, ELF and NRO steps); the 14b re-run of the check found the outputs up to date (about 1.2 min, not a link time) |
| ELF `.text` / `.rodata` / `.eh_frame` | 137,242,160 B / 1,022,880 B / 5,937,560 B |
| ELF data (`.data` + `.data.rel.ro` + relr/got) / bss | `size` Berkeley columns: text 144,237,734 B, data 2,209,312 B, bss 13,551,784 B |
| ELF / NRO size | 177,741,592 B (with debug sections) / 146,479,301 B |
| Veneer symbols (`nm` names containing `veneer`) | 344 (linker-made veneers such as `__access_veneer`, `____aarch64_read_tp_veneer`; no failure) |
| Relocation overflow | none (`relocation truncated to fit`: 0) |
| `nm -u` of the ELF | empty: no undefined symbol, not even weak. `switch/m3_undefined_symbols.json` is therefore the reviewed empty snapshot (zero groups); `tools/check_switch_m3_link.py` fails on any symbol that appears, on any `void_`/`sub_`/`s2_`/`s2r_`/`guest_mem_`/`switch_`/`compat_` symbol, and on a snapshot group without a `comment` |

**M2 regression found and fixed.** After copying the M2 object cache (446 objects, hard links from the main checkout's `build/switch/gen/obj`) into the worktree, `check_switch_m2_link.py` failed: `guest_mem_switch.c` (Task 4) calls `pread`, which newlib does not define, and the M2 `FULL_LINK` uses `--no-gc-sections`. Fix: the `FULL_LINK` branch of `switch/Makefile` also links `compat/compat_posix_gaps.c` and `compat/compat_nx.c` (for `compat_sleep_ns`); the default M2 NRO is unchanged (`check_switch_nro.py` still reproducible). `check_switch_m2_link.py` then printed `switch m2 link OK`.

RED/GREEN: with the new snapshot code and no snapshot file the check printed `FAIL: snapshot missing: switch/m3_undefined_symbols.json` (exit 1); with the file it prints `switch m3 link OK`. Because the snapshot is empty, the check cannot show that a non-empty snapshot comparison works against a real ELF; the comparison is covered by host unit tests only.

## Probe results (EMULATOR-ONLY)

Measured on 2026-12-04 in the pinned Ryujinx 1.3.31 emulator (Docker) with `sims2_probe_m3.nro` (built with `-mtp=soft`, two builds byte-identical, SHA-256 `cf2a9d1acd48...df68c4`), `--sdmc` a private copy of `Sims2EP9.exe` and `ijl15.dll` (cross-device, so copied, deleted afterwards). These are emulator results, never hardware results. Game files were only stat'ed or listed.

| Key | Value | Reading |
|---|---|---|
| `PROBE3 sdmc_exe_size` | 18662744 | Equals the original EXE size: the `--sdmc` symlink mount works and is visible at `sdmc:/switch/sims2/game/` (finding 18 settled in the emulator: the `/tmp/ryu/sdcard` path is correct) |
| `PROBE3 sdmc_dll_size` | 352256 | Equals the original DLL size |
| `PROBE3 userdata_writable` | 1 | `sdmc:/switch/sims2/userdata` is writable (runner creates it) |
| `PROBE3 sdmc_opendir` | 2 | `opendir`/`readdir` on `.../EP9/TSBin` returned 2 entries; the probe does not distinguish the two files from `.` and `..`, so directory listing content is not settled (Task 12b/13 do not depend on it: they stat known names) |
| `PROBE3 sdmc_join_stat` | 0 | A base + `/` + relative join stats fine under the `sdmc:` prefix |
| `PROBE3 sdmc_fopen_write` | 0 | `fopen` for write with a POSIX-style join under `sdmc:` works (finding 27 partly settled: stat, opendir, fopen; `realpath`/`getcwd`/`access` still untested, Task 12b) |
| `PROBE3 code_memory_handles` | 1006 | Per-process handle limit is about 1024 (finding 13 settled: INFERRED value confirmed in the emulator). Raw first-fail result 53761 (`PROBE3 code_memory_first_fail`). The M2 per-page backing cannot hold the 4,556-page EXE, so Task 5 (2 MiB chunks) is required |
| `PROBE3 chunk_map` | 0 | One 2 MiB code-memory object maps at a 2 MiB-aligned address, every page writes and reads back, unmap and close succeed: the Task 5 precondition holds in the emulator (not shown on hardware) |
| `PROBE3 pthread_stack_depth_mib` | 31 | A pthread with a 32 MiB `pthread_attr_setstacksize` stack recursed to 31 MiB without fault (finding 21: the size is honoured in the emulator) |
| `PROBE3 tls_pthread` | 1234 | `__thread` write/read-back works on a pthread with `-mtp=soft` |
| `PROBE3 tls_libnx` | 4321 | Same on a `threadCreate` thread (finding 20 TLS settled in the emulator) |
| `PROBE3 thread_null_stack_rc` | 0 | `threadCreate` with `stack_mem == NULL` and 64 MiB succeeds, starts and joins (finding 25) |
| `PROBE3 thread_null_stack_sz` | 67108816 | `threadGetSelf()->stack_sz` is 64 MiB minus the TLS and reent area, as the libnx source says |
| `PROBE3 pthread_symbols` | 6 | Bits 1 and 2 set: `pthread_getcpuclockid` and `pthread_attr_setstacksize` resolve and succeed. Bit 0 clear: `pthread_setname_np` is not declared by the devkitA64 headers; the probe declared it weak and either it did not resolve or returned non-zero (not distinguished). Task 7/8 must supply or stub it (finding 26 partly settled) |

Probe-development notes (recorded because they are corrections, not results): the first emulator run printed `chunk_map=1369` and the second `4953`; both were probe bugs (a 2 MiB alignment source of NULL was ruled out by the printed source pointer, and `virtmemFindAslr` returned NULL because the caller did not hold `virtmemLock`). The fixed probe takes the lock; only the third run's value is recorded above.

## Ruling: first-present gate (2026-12-04)

Owner goal: the real game running in the emulator. The guest already passes `GUEST_ENTRY` and reaches its first `IDirect3D9::CreateDevice`, so a STOP line alone no longer measures progress. The M3 end point is now **the game presents its first frame through the Switch renderer**: `SIMS2_SWITCH_FIRST_PRESENT frame=1`, printed once from the present path (`void_android_frame_presented` in `switch/runtime/switch_platform.c`), in three fresh runs (`--marker SIMS2_SWITCH_FIRST_PRESENT`). No frame checksum is required. The STOP mechanism stays; `renderer-failed` is a new reason (from `void_android_renderer_failed`, before the renderer's `_exit(1)`), so every exit the NRO controls prints exactly one STOP line. The gate rows gain a `FIRST_PRESENT` column; `NOT REACHED` there keeps `tools/check_switch_m3_facts.py` red. EMULATOR-ONLY, never a hardware claim; status: spike, not playable.

## Emulator results (EMULATOR-ONLY)

Measured on 2026-12-04 in the pinned Ryujinx 1.3.31 emulator (Docker, fresh container per run), `sims2_m3.nro` built at the Task 14b commit, `--sdmc` a private directory holding copies of `Sims2EP9.exe` and `ijl15.dll`, deleted afterwards. Only `SIMS2_` log lines were read. These are emulator results, never hardware results. Status: spike, not playable.

### First-present gate runs (2026-12-04, gate ruling above)

`sims2_m3.nro` built at `b526f5d`, three fresh containers, `--timeout 180 --marker SIMS2_SWITCH_FIRST_PRESENT`, `--sdmc` the private EXE/DLL copy plus `game.zmi`, `--zip` the owner's stored game ZIP mounted read-only (never extracted). Only `SIMS2_` lines were read. The runner ends each run at the marker, so nothing after the first present is observed.

| run | exit | NRO SHA-256 | GUEST_ENTRY | last HOST_STAGE | STOP | FIRST_PRESENT | IMPORT lines | GAME_THREAD | BACKING |
|---|---|---|---|---|---|---|---|---|---|
| run1 | 0 | `18ae5f086d860c2a536f3d0191f9aa51c6c223d841aa004ff1ccaf551a038296` | SIMS2_SWITCH_GUEST_ENTRY 0xA08248A3 | machine_enter | none | SIMS2_SWITCH_FIRST_PRESENT frame=1 | 64 | SIMS2_SWITCH_GAME_THREAD stack_sz=67108816 | SIMS2_SWITCH_BACKING live=19 peak=19 |
| run2 | 0 | `18ae5f086d860c2a536f3d0191f9aa51c6c223d841aa004ff1ccaf551a038296` | SIMS2_SWITCH_GUEST_ENTRY 0xA08248A3 | machine_enter | none | SIMS2_SWITCH_FIRST_PRESENT frame=1 | 64 | SIMS2_SWITCH_GAME_THREAD stack_sz=67108816 | SIMS2_SWITCH_BACKING live=19 peak=19 |
| run3 | 0 | `18ae5f086d860c2a536f3d0191f9aa51c6c223d841aa004ff1ccaf551a038296` | SIMS2_SWITCH_GUEST_ENTRY 0xA08248A3 | machine_enter | none | SIMS2_SWITCH_FIRST_PRESENT frame=1 | 64 | SIMS2_SWITCH_GAME_THREAD stack_sz=67108816 | SIMS2_SWITCH_BACKING live=19 peak=19 |

**Result (EMULATOR-ONLY): the game presents its first frame through the Switch GLES renderer in three of three fresh runs** (first present about 41 s after emulator start; OpenGL ES 3.2 Mesa 20.1.0-rc3, renderer NV120 in Ryujinx). IMPORT lines are capped at 64 by the milestone budget. No frame content is verified (no checksum, no screenshot: the pinned emulator image has no screen-capture tool, so a screenshot is UNVERIFIED). Status stays spike, not playable; nothing is claimed for hardware.

The Task 15 rows below are kept as history (renamed `task15-run*`; they predate the ruling).

Columns: run, runner exit code, NRO SHA-256, GUEST_ENTRY, last HOST_STAGE, STOP line (`none` when the run presented without stopping), FIRST_PRESENT line (gate ruling below), count of IMPORT lines, GAME_THREAD line, last BACKING line (peak live chunks).

| run | exit | NRO SHA-256 | GUEST_ENTRY | last HOST_STAGE | STOP | FIRST_PRESENT | IMPORT lines | GAME_THREAD | BACKING |
|---|---|---|---|---|---|---|---|---|---|
| task15-run1 | 3 (timeout, 600 s) | `add658a8cabbb452a3ef09f0905168528fdc202a7459f19b2f6c82acc4c2a296` | SIMS2_SWITCH_GUEST_ENTRY 0xA08248A3 | machine_enter | NOT REACHED (no STOP line in 600 s) | NOT REACHED | 50 | SIMS2_SWITCH_GAME_THREAD stack_sz=67108816 | SIMS2_SWITCH_BACKING live=13 peak=13 |
| task15-run2 | 3 (timeout, 600 s) | `add658a8cabbb452a3ef09f0905168528fdc202a7459f19b2f6c82acc4c2a296` | SIMS2_SWITCH_GUEST_ENTRY 0xA08248A3 | machine_enter | NOT REACHED (no STOP line in 600 s) | NOT REACHED | 50 | SIMS2_SWITCH_GAME_THREAD stack_sz=67108816 | SIMS2_SWITCH_BACKING live=13 peak=13 |
| task15-run3 | 3 (timeout, 600 s) | `add658a8cabbb452a3ef09f0905168528fdc202a7459f19b2f6c82acc4c2a296` | SIMS2_SWITCH_GUEST_ENTRY 0xA08248A3 | machine_enter | NOT REACHED (no STOP line in 600 s) | NOT REACHED | 50 | SIMS2_SWITCH_GAME_THREAD stack_sz=67108816 | SIMS2_SWITCH_BACKING live=13 peak=13 |

**Result: the guest entry point is reached (`0xA08248A3`, all three runs, identical), but no `SIMS2_SWITCH_STOP` line is printed.** The runner hit its 600 s timeout (exit 3) in every run; the facts check stays RED (STOP NOT REACHED, exit code 3), as the plan requires. M3 is not reached.

Observed (all three runs identical): 33 modules ready with 0 host import gaps, 50 distinct `IMPORT` lines after entry, the last one `MapViewOfFile` (preceded by `CreateFileMappingA`, `wsprintfA`). After it the game thread prints nothing for the remaining ~590 s (the heartbeat and backing lines continue, `live=13` constant), so it is either blocked or spinning inside the host's `MapViewOfFile` path or in guest code after it. Which one is UNVERIFIED (no stack or program counter is available from the log). The CRT hand-over (`GetStartupInfoA`, `GetModuleHandleA(NULL)`) did not appear: `GetModuleHandleA` was called earlier, but no WinMain candidate is recorded because the evidence (a call with a NULL name followed by the hand-over) is absent.

Two input findings from the first run (the NRO failed with `host-stage-failed modules`, `cannot read image ...: I/O error`): the `--sdmc` files had mode 0660 and the container user could not read them, although `stat` worked (probe 3 only stat'ed). With mode 0644 files and 0755 directories the images map. The runner docstring already says files must be readable by the container user; that run is not part of the table.

## M3 bring-up iterations (EMULATOR-ONLY)

Measured on 2026-12-04 in the pinned Ryujinx 1.3.31 emulator (Docker, fresh container per run, `--timeout 180`, `--marker SIMS2_SWITCH_STOP`), same private `--sdmc` layout as above (mode 0644 copies, deleted afterwards). Emulator results only, never hardware results. Status: spike, not playable.

Diagnostics kept in the NRO: `switch/runtime/switch_trace.[ch]` prints `SIMS2_SWITCH_TRACE <point> <detail>` (budget 400 lines) on `CreateFileMappingA`, `MapViewOfFile`, `void_vm_map_file`, the private-view commit and every view read (a `guest_mem_switch` observer), plus `svcQueryMemory` of the view page and a loader page; the heartbeat prints `SIMS2_SWITCH_PROGRESS point=<p> count=<n>` only when the record changed, so a frozen point means the thread is stuck there. Host check: `tools/check_switch_m3_trace.py`.

| iteration | NRO SHA-256 (prefix) | exit | last import / stage | cause | fix commit |
|---|---|---|---|---|---|
| 0 (Task 15 runs) | `add658a8` | 3 (timeout) | `MapViewOfFile`, nothing after for 590 s | not yet diagnosed | - |
| 1 (diagnostic) | built at `bdb6f09` | 3 (timeout, 180 s) | `MapViewOfFile`; progress frozen at `map-file-commit count=5` | `CreateFileMappingA(INVALID_HANDLE_VALUE, PAGE_READWRITE, 8)` then `MapViewOfFile(access 0xF001F)`: a private view, so `guest_mem_map_file` commits (ok, 13 live chunks) and `pread`s straight into the guest window. The window pages are code memory (`svcQueryMemory` type `0x15` CodeWritable, perm RW). Horizon fs IPC rejects that buffer (`SendSyncRequest() = InvalidCurrentMemory` on the game thread, also present in all three Task 15 logs) and the `pread` never returns (no `pread` trace point ever printed): **blocked** in the libnx read path, not spinning in guest code | `bb68058` (read private views through a 64 KiB heap bounce buffer; check `check_guest_mem_switch.py`, RED `FAIL: map_file never reads into the window`) |
| 2 (3 runs) | `591fbd8e` | 4 (emulator ended without marker) | 64 distinct imports (budget full, last `CoInitializeSecurity`); `Direct3DCreate9(32)` twice, render thread started, then `IDirect3D9::CreateDevice` -> `s2r_init` fails: `[s2r] renderer failure (did not start): OpenGL ES: no RGBA8888 OpenGL ES 3 window config (eglChooseConfig)` | the game reached its first Direct3D 9 device creation; the renderer is not brought up on Switch (no native window, no EGL config). `s2r_renderer_failed` calls `_exit(1)` without a STOP line; about 20 s later the emulator process itself aborts (`PAL_SEHException`, runs 1 and 2) | none: stop condition reached, the renderer is being brought up elsewhere |
| 3 | `b179eb90` | 4 | renderer start after `CreateDevice` | merge of main brought the GLES renderer; window seam wired to libnx's default NWindow. The emulator aborted on a guest fatal (`ServiceFatal`) with no message on the log channel | `aad2faf`, `6432b45`, `120cdd5` |
| 4 | `3cc45927` | 4 | same | made visible: `--wrap=fatalThrow` prints `SIMS2_SWITCH_STOP fatal rc=0x00000F59 module=345 description=7` (Libnx NotInitialized) | `e478aec` (also `0738f27`: the sweep cache had linked a stale object) |
| 5 | `d3147fc7` | 4 | same | caller resolved to `switch_create_window_surface` -> `nwindowConfigureBuffer`: the NRO's `consoleInit` owned the default NWindow and its binder | `101c989` (no console; markers already use `svcOutputDebugString`) |
| 6 | `e72a3d87` | 4 | `CreateDevice` succeeds, device released, then `MessageBox("")` and `ExitProcess(-1)`: `SIMS2_SWITCH_STOP guest-exit -1` | renderer starts (OpenGL ES 3.2 Mesa 20.1.0-rc3, NV120); the game finds no TSData (only EXE/DLL on sdmc) | `bf2240d` (ZMI1 index tool), `7c776ef` (runner `--zip`), `e685c0a`, `b526f5d` (real zipmount.c, env handover): the stored ZIP is mounted read-only and read in place |
| 7 (gate) | `18ae5f08` | 0 (marker) | `SIMS2_SWITCH_FIRST_PRESENT frame=1`, three of three fresh runs | `[zip] mounted 7648 files` | - |

Iteration 2 evidence, identical in the three runs: `SIMS2_SWITCH_GUEST_ENTRY 0xA08248A3`, `SIMS2_SWITCH_GAME_THREAD stack_sz=67108816`, the view trace `mapview-ret va=003D0000` (8 bytes read, then end-of-file), SteamAPI offline, `CreateWindowEx ... 2780x1264 -> 00010010`, `Direct3DCreate9(32) = 01600328` and `= 01600C98`, the renderer failure line above. `SIMS2_SWITCH_BACKING` peak 17, 16, 16 (differs by one chunk). No `SIMS2_SWITCH_STOP` line, so the Task 15 rows above stay as recorded and `tools/check_switch_m3_facts.py` stays RED (no STOP, exit not 0). The spec's `first-file-open` hook (plan 10b) is still not wired; adding it now would stop the guest before the point reached here.

UNVERIFIED (iterations 3-7): Docker/Ryujinx behaviour with the 13 GB ZIP beyond the first frame (read performance, size limits); whether `zm_map` (compat `mmap` copies into heap) holds up for large files; a real SD card needs exFAT for a 13 GB file (FAT32 caps files at 4 GiB); frame content (no screenshot tool in the pinned image).

UNVERIFIED: why the libnx `pread` blocks instead of failing (no libnx source in the toolchain image); whether `ReadFile`/`WriteFile` into guest buffers hit the same IPC restriction (the host file layer read through its block cache in these runs; RESOLVED on 2026-12-06, they do: see "IPC buffer rule and the ams.mitm abort" below); the emulator abort after `_exit(1)`; anything on hardware.

## IPC buffer rule and the ams.mitm abort (2026-12-06)

Console evidence: `hw-run-20261206-005609` (AFE2 report, program id `010041544d530000`). Emulator evidence
(EMULATOR-ONLY): test-queue job `20261206-003321-578344`. Status tags as at the top of this ADR.

| # | Finding | Status |
|---|---|---|
| 1 | The console fatal is `ams.mitm`, `std::abort() called (0xffe)`. The AFE2 registers and the disassembly of the installed ams.mitm (CNX 23.5.0-3, `NEXUS-1.12.2-NX2-cnx`) place it in `ServerManagerBase::ProcessForSession` on a thread of the **fs_mitm** server manager: `svc::ReplyAndReceive` returned `ResultCancelled` and `R_ABORT_UNLESS` aborted. | VERIFIED-MEASURED (report, disassembly) |
| 2 | libnx `fsInitialize` converts `fsp-srv` to a domain (`reference/libnx/nx/source/services/fs.c:81`), so every `IFile` request of the NRO is received by fs_mitm, not by `fs`. | VERIFIED-SRC |
| 3 | Mesosphere maps a request's A/B/W buffers in the server's receive. When that fails the client gets the error and the server thread gets `NotFound`, so the request vanishes and the thread waits again; a pending cancel flag (routine for libstratosphere multi-waits shared by several threads) turns that wait into `Cancelled`. Stock 1.12.2 and the fork are identical here (libstratosphere, libmesosphere). | VERIFIED-SRC |
| 4 | The guest window is code memory in state CodeOut (`0x15`, `SIMS2_SWITCH_TRACE query view-page ... type=15` in the console log). `KMemoryState_CodeOut = 0x04402015` carries none of the IPC state flags. | VERIFIED-MEASURED (type), VERIFIED-SRC (flags) |
| 5 | The emulator logged 253 008 `SendSyncRequest() = InvalidCurrentMemory` in one run (906 s of emulator time). An earlier figure of 506 018 was wrong: the job log holds the run twice (see the note under the table), so `grep -c` over the whole file doubles it. The first failure is 6.2 s after `HEARTBEAT 1`; the first 655 are all on game thread 48. `read`, `pread`, `write`, `pwrite` and the zip reader pass window pointers to `fsFileRead`/`fsFileWrite` (`android/host/files.c` lines 1403, 1451, 1456, 1530, 1532, 2388; `zipmount.c`). libnx hides each failure with its `fsdev_read_safe` retry, so the game never saw an error. | VERIFIED-MEASURED (EMULATOR-ONLY), VERIFIED-SRC (call sites) |
| 6a | Event order, not timestamps or heartbeat numbers: the first window failure comes after `SIMS2_SWITCH_HEARTBEAT 2` of the emulator log, and 655 failures precede the line where the console log of `hw-run-20261206-005609` ends (`[s2r-gl] 0 background program linkers`). The console ran the same sequence (rows C1 and C2), so it had issued window I/O before it died. Heartbeat numbers do not carry over: the console reaches that line after `HEARTBEAT 6`, the emulator after `HEARTBEAT 15`. | INFERRED |
| 6 | These failed receives are what aborts ams.mitm on hardware; other ports using the same launch title keep IPC buffers in heap, stack or `.bss`. | INFERRED; **UNVERIFIED on hardware** |

Console versus emulator, same builds (2026-12-06). Inputs: console `hw-run-20261206-003223` and `hw-run-20261206-005609`
(two runs of the same NRO, build `e74de91`, SHA-256 `5c708b9b...`), console `hw-run-20261205-172437` (build `35c69b5`, NRO
SHA-256 `2101d67e...`; its `crash-screen.jpg` shows the same fatal, Program ID `010041544d530000`, `std::abort() called (0xffe)`,
plus "Failed to save report to the SD card! (00000202)"), emulator jobs `20261206-003321-578344` (`e74de91`) and
`20261205-165545-5abb04` (`35c69b5`), guard jobs `20261206-040722-a7505b` and `20261206-041435-53f74f`. How to read the job
logs: each holds the run twice, first the stream from `HEARTBEAT 1` on plus an SDMC dump of the first 200 lines of the
app's `sims2-log.txt`, then `--- emulator output ---` with the complete output from process start (only this part has the
start-up lines) plus the dump again. Counts below are taken from one part.

| # | Observation | Status |
|---|---|---|
| C1 | Same build, same lines. The console file (200 lines) and the emulator's debug stream up to the same line (279 lines, complete output of job `578344`) have the same 12 key events in the same order, and 168 of the 176 non-periodic console lines are equal once numbers and addresses are masked. The 8 that differ: language (console `brazilian` from a 10-key `registry.txt`, emulator `english`), the trailing text of the command-line line, the Steam language line, the loader/view page addresses and two `Direct3DCreate9` pointers. The `[switch] screen` line says 1280x720 on the console and 1920x1080 in the emulator. | VERIFIED-LOG |
| C2 | Both `e74de91` console runs hold the same 200 lines (11 843 bytes each); only the window base, timing numbers and the order in which the heartbeat thread and the main thread wrote their lines differ (the last line is `[s2r-gl] 0 background program linkers` in `005609` and `SIMS2_SWITCH_FS open=21 peak=22` after `HEARTBEAT 6` in `003223`). The file log stops at its first failed write, so the stop is the same set of events, not one shared last line. | VERIFIED-LOG (the set), INFERRED (why the log stops) |
| C3 | Emulator, same line: 655 `InvalidCurrentMemory` precede `[s2r-gl] 0 background program linkers`, all on game thread 48, at 58.9 s of emulator time after `HEARTBEAT 15`. Across the 17 emulator job logs in `build/queue/logs` that contain failures the count at that line is 655 in 12 of them, 656 in 4 and 657 in 1. | VERIFIED-LOG (EMULATOR-ONLY) |
| C4 | After that line thread 57 starts failing 0.07 s later (18 234 failures in the run), thread 48 keeps failing (126 309 in all), thread 55 starts 3.8 s later (38 493) and thread 53 276 s later (69 972): 253 008 in all. | VERIFIED-LOG (EMULATOR-ONLY) |
| C5 | The guard brackets the same population: `bounced` is 635 at the last heartbeat before that line and 685 at the first after it (job `041435-53f74f`), 648 and 710 in job `040722-a7505b`; both runs log 0 `InvalidCurrentMemory` and `refused=0`. | VERIFIED-LOG (EMULATOR-ONLY) |
| C6 | Build `35c69b5` went on after that line: its console file ends 4 heartbeats later, at the `[mem]` line after `PRESENT frame=60` and `[iostat]`. The emulator log of the same build has 657 failures at the linker line, 4 915 at `PRESENT frame=60` and 11 644 at that `[mem]` line. A build that stopped with 655 failures behind it and a build that went on past 11 000 both died with the same fatal screen, so the failure count alone does not fix the moment. | VERIFIED-LOG (console), EMULATOR-ONLY (counts) |
| C7 | Visible differences between the two console builds before the common stop: the removed `SIMS2_SWITCH_ENV*` lines, the new `SIMS2_SWITCH_FS` marker (a plain atomic counter, no IPC) and the new `[switch] screen 1280x720 nwindow result=0x0` line. Everything else in the log is equal. The commits in `git log 35c69b5..e74de91` (screen-size profile, audio fallback, frame stats, emulator tooling) change behaviour the log does not show. Why `e74de91` stopped about 4 heartbeats earlier is **not explained**: one console run of `35c69b5`, two of `e74de91`, and a timing-dependent abort is not excluded. | VERIFIED-LOG (differences), OPEN (cause) |
| C8 | The emulator runs no real fs_mitm, so it shows the client side (the failing window IPCs) and never the server-side abort. The console run of the staged guard kit is the experiment that tests row 6. | INFERRED |

Decision: keep window addresses out of IPC buffers at the libnx boundary (link-time `--wrap` of `fsFileRead`,
`fsFileWrite`, `svcSendSyncRequest`), see [docs/sot/switch.md](../sot/switch.md#ipc-buffer-guard) and the
[design spec](../superpowers/specs/2026-12-06-fs-ipc-buffer-guard-design.md). Finding 6 is tested by the console
run described there.
