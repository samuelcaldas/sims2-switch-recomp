# Nintendo Switch M3: host runtime on Switch, boot to the guest entry point (design)

Status: **spike design, draft for owner review**. Date: 2026-12-04.
Parent spec: [Nintendo Switch port design](2026-12-03-nintendo-switch-port-design.md) (M3 milestone).
Previous milestone: [M2 spike design](2026-12-04-switch-m2-spike-design.md), facts in
[ADR 0002](../../adr/0002-switch-m2-window-facts.md).
Companion plan: [M3 host runtime implementation plan](../plans/2026-12-04-switch-m3-host-runtime.md).

M3 is a **spike, not a playable build**. Nothing in this document claims that the Switch target
runs the game, renders a frame, plays audio, accepts input, or has passed a hardware gate. Every
emulator result is **EMULATOR-ONLY** (pinned third-party Ryujinx 1.3.31, `SoftwarePageTable`,
svc fidelity unverified). The M2 hardware gate (ADR 0003) is still **PENDING OWNER**.

## Intent
M2 proved, in the emulator only, that a 4 GiB guest window at a runtime base can be backed by code
memory, and that all 445 real generated C files compile and link with devkitA64 GCC into one NRO
whose generated code never runs. M3 answers the next question: **can the real Win32 compat host
runtime (`android/host`, `android/render`) run on Horizon well enough to map the original PE images
into the guest window and enter the recompiled game's PE entry point on a guest thread, in the
emulator?** M3 ends at a first, well-defined, logged milestone: the guest entry was reached, followed
by the first terminal event (first unimplemented import, first trap, or first game file open). It
does not try to get past that event.

## Goals
- Every host-runtime and renderer source that the Android build links (minus the Vulkan, audio-sink
  and input-frontend specifics, which get Switch stubs) compiles with devkitA64 GCC.
- Those objects link with the 445 generated objects, compiled from the **same patched sources the
  Android build uses**, into one NRO (`sims2_m3.nro`), separate from the M2 NROs.
- The NRO reads `Sims2EP9.exe` and `ijl15.dll` from the SD card inside the emulator
  (`sdmc:/switch/sims2/game/EP9/TSBin/`), never from the NRO itself, and maps them into the runtime
  guest window through the existing `pe.c` loader (its size and CRC check stays in force).
- The Windows startup runs through the generated code on a guest thread with a large stack
  (64 MiB, the Android game thread's size).
- Markers on the `svcOutputDebugString` channel the runner watches:
  `SIMS2_SWITCH_HOST_STAGE <name>` per host init step, `SIMS2_SWITCH_GUEST_ENTRY <va>` when the PE
  entry point is called, a bounded `SIMS2_SWITCH_IMPORT <dll!name>` trace, and exactly one
  `SIMS2_SWITCH_STOP <reason> <detail>` line on every terminal path the NRO controls.
- An emulator gate that records those lines, EMULATOR-ONLY, with NOT RUN kept red.

## Non-goals (later milestones)
- Loading TSData and getting past the first file open (M4: files and TSData).
- D3D9 to GLES first frame (M4/M5), audio output (libnx `audout` sink), pad and touch input,
  the launcher, hardware runs, performance, any gameplay.
- Vulkan on Switch (`s2r_vulkan.c`, `s2r_vkdriver.c`, `s2r_glslang.cpp` are excluded).
- Castaway (`VOID_HAS_CASTAWAY` stays undefined; `castaway_resolver.c` is excluded as on Android
  without the Castaway report).

## Anti-goals
- A Switch fork of `android/host` or `android/render`. Switch-specific code lives in `switch/`.
- Any change to Android or desktop preprocessed output. M2's rule "no file in `android/` changes" is
  replaced by a narrower rule: an `android/` edit is allowed only as a `#if VOID_PLATFORM_IS_SWITCH`
  (or `!VOID_PLATFORM_IS_SWITCH`) guarded block, only where a `switch/compat` header or shim cannot
  solve the problem, and each touched file must pass a desktop-stand-in preprocessed identity check
  against the merge base (Android NDK identity is NOT RUN on this host; see Gates).
- Editing generated code or committing anything under `generated/`, `build/`, or any game file.
- Baking the EXE, DLL or TSData into the NRO or romfs.
- Reading or printing key contents; the runner reads neither keys nor game files.

## Constraints
- Work happens in the worktree `.worktrees/switch-m3` (branch `switch-m3`); the main checkout is
  read-only. `generated/` exists only in the main checkout and is bind-mounted read-only into docker
  at `/src/generated`; the worktree's `generated/` stays a real, empty, git-ignored mountpoint
  (`tools/build_switch_generated.py` `ensure_mountpoint` refuses a symlink). Host-side Python reads the
  main checkout's `generated/` by its absolute path and writes only under the worktree's `build/switch/`.
- Compiles and runs in Docker (`docker-dev`, image `sims2-switch-toolchain`, digest-pinned), repo
  mounted read-only, outputs under `build/switch/` (git-ignored) or `/tmp/switch-m3-*`.
- Full generated rebuild costs about 13 minutes at 16 jobs, about 7.6 GB host RAM, up to 1.3 GB per job
  (ADR 0002, VERIFIED-MEASURED). Every change to generated flags or patches forces it, so all
  generated-side changes are made in one task.
- Title-takeover (full memory) only. Memory budget about 3.2 GiB total (emulator probe), of which the
  M2 NRO already uses about 131 MB of code. The budget table below lists every named consumer.
- New tracked paths must pass `git check-ignore -v`; under `switch/` only `*.c *.h *.inc *.py *.md
  *.json Makefile` are allowlisted, so snapshots are `.json`.
- Object Calisthenics and fail-fast rules apply to new code in `switch/` and `tools/`. Existing
  `android/` code keeps its style; guarded blocks follow the surrounding file.

## Memory budget

| Item | Size | Mark |
|---|---|---|
| Emulator process budget | about 3.2 GiB | VERIFIED-MEASURED in M2 (ADR 0002), emulator only |
| Code (M2 NRO 131 MB; M3 adds the host objects) | at least 131 MB | VERIFIED-MEASURED (M2); M3 size UNVERIFIED until plan Task 14b |
| Guest window backing pool | 768 MiB = 384 chunks of 2 MiB | design constants in `backing_config.h`; sufficiency UNVERIFIED |
| Game thread stack (libnx heap, finding 25) | 64 MiB | VERIFIED-SRC (size); fit in the heap UNVERIFIED |
| Guest threads (`HOST_STACK_SIZE`, newlib pthread) | 32 MiB each | VERIFIED-SRC (size); count during startup unknown |
| Host heap (dlmalloc, zip, texture and shader copies, shim mappings, up to 1024 live) | unknown | UNVERIFIED |

The named fixed items add up to about 960 MiB of the 3.2 GiB (INFERRED arithmetic: 131 MB + 768 MiB +
64 MiB); threads and heap are not counted. Sparse-commit risk: `memory.c` commits small page-granular
runs and a whole 2 MiB chunk is mapped for the first 4 KiB touched, so the pool can run out long before
768 MiB of guest data exists. The handle budget is **derived** from the pool (`SWITCH_BACKING_POOL_BYTES /
SWITCH_CHUNK_BYTES`, 384), so the two limits cannot disagree; the Task 3 handle probe must show the
emulator allows at least that many handles, otherwise the pool shrinks to the probed count. Every gate
row records the peak number of live chunks (marker `SIMS2_SWITCH_BACKING`), so sufficiency is measured.

## Recon findings

Marks: **VERIFIED-SRC** (read in repo or libnx source this session), **VERIFIED-MEASURED** (a command
was run), **VERIFIED-RECON** (from the M3 compile recon: syntax-only `aarch64-none-elf-gcc -c` in the
toolchain image, logs under `/tmp/m3-recon-*`, not re-run here), **INFERRED** (reasoned, not checked),
**UNVERIFIED** (must be checked before it is relied on).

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

## Approaches considered

| Approach | Summary | Verdict |
|---|---|---|
| A. Guarded edits everywhere | Fix every recon error inside `android/host` with `#if VOID_PLATFORM_IS_SWITCH` blocks. | Rejected as the lead: about 25 files and 60+ sites change; each needs an identity check; most errors are missing POSIX declarations that one shim fixes for all files. |
| B. Clean Switch host | Write a new Win32 host for Switch. | Rejected: the host is about 43,000 lines of tuned, game-specific behaviour (native overrides, extender, renderer); a rewrite is a fork in all but name and would diverge from Android. |
| C. Compat layer plus minimal guards | A `switch/compat/include` directory placed first on the include path supplies the missing headers (`sys/mman.h`, `dlfcn.h`, `sys/syscall.h`, `sys/prctl.h`, `sys/uio.h`, `sys/system_properties.h`, `android/native_window.h`) and `#include_next` wrappers for `sched.h`, `time.h`, `unistd.h`, `fnmatch.h`; `switch/compat/*.c` implements them on newlib/libnx. Guarded edits only for findings 3, 10 and the `main()`/hook sites. | **Chosen.** |

Why C: it keeps one host source tree for both platforms, confines Switch behaviour to `switch/`, and
leaves Android untouched in all but a handful of guarded blocks that a desktop-stand-in identity check
can cover. It is also the same structure the desktop build already uses (`tools/desktop/include`
stubs plus `tools/desktop/platform.c`). Its cost is shim fidelity: an `mmap` emulation is not `mmap`,
so each shim states its limits and is host-tested.

Generated code: two options were considered for the native-override clash (finding 6).
`objcopy --redefine-sym` on raw objects would also rename intra-object callers and cannot apply the
other patches, so it was rejected. **Chosen: the Switch generated build calls the Android pipeline
(`override_source`, `resource_enumeration_source`) exactly as `build_desktop.py` does**, with
`B.OUT = build/switch`. `outline_staged` is skipped: it is a code-size optimisation over post-override
records, the host references none of its outlined symbols (INFERRED; the full link is the check), and
skipping it keeps the Switch build independent of profile data.

Backing (finding 13): per-page handles cannot hold the images under any plausible handle limit.
Options: (i) one code-memory object per contiguous commit run, split with copy-out/copy-in on partial
decommit (contract-preserving, complex); (ii) **fixed 2 MiB chunks, one object per chunk, pages
tracked inside the chunk (chosen)**. A chunk is mapped on the first commit of any of its pages and
unmapped when its last committed page is decommitted. Newly committed pages are zero-filled by the
backend's memset; re-committing an already committed page preserves its contents (finding 12).
Consequence: decommit and reset return memory to the host only at chunk granularity. `guest_mem.h`
decommit does not promise memory return, but reset does ("return their memory to the host"), so
**reset becomes a written contract deviation that needs owner approval before M3 is declared a pass**
(same rule as the M2 fallback). A handle-count probe in the emulator records the real limit there; the pool and handle
budget are tied together (Memory budget); the hardware limit stays UNVERIFIED.

## Chosen design

```
runner (host)           tools/run_switch_emulator.py --sdmc DIR (read-only, stat-only validation)
        |               DIR -> /sdmc-game:ro, symlinked to /tmp/ryu/sdcard/switch/sims2/game
compat layer            switch/compat/include/**  +  switch/compat/*.c   (POSIX shims on newlib/libnx)
guarded edits           android/host/{core,threads,main,kernel32,sims2_shims,files,audio,...}.c
                        android/render/{s2r_core,s2r_gles}.c   (#if VOID_PLATFORM_IS_SWITCH only)
guest memory            switch/platform/guest_mem_switch.c (re-commit keeps contents, map_file copy)
                        switch/platform/svc_port_libnx.c   (2 MiB code-memory chunks, handle budget)
generated (patched)     tools/build_switch_generated.py  -> B.override_source, same as desktop/Android
runtime objects         tools/build_switch_runtime.py    -> host + render (GLES) + mojoshader + compat + switch/runtime
switch runtime glue     switch/runtime/  (log sink, milestones, platform stubs: Vulkan, audio sink, perf hint)
NRO entry               switch/m3/src/main.c  (BOOT_OK, bind guest_mem, guest thread 64 MiB -> void_game_main)
link                    switch/Makefile TARGET=sims2_m3 (M3 objects + generated objects, -lEGL -lglapi -ldrm_nouveau -lz -lm -lnx)
emulator gate           SIMS2_SWITCH_GUEST_ENTRY then SIMS2_SWITCH_STOP <reason>, EMULATOR-ONLY
```

### Paths inside the emulator
- Game root `sdmc:/switch/sims2/game` (read-only; the owner's private directory). M3 needs only
  `EP9/TSBin/Sims2EP9.exe` and `EP9/TSBin/ijl15.dll`; TSData is optional in M3 and its absence is a
  recorded outcome, not an error the plan works around.
- User data `sdmc:/switch/sims2/userdata` (writable, ephemeral inside the container).
- Images and shader folder `sdmc:/switch/sims2/images` (may be empty in M3).
- Command line `"C:\Games\The Sims 2 Legacy\EP9\TSBin\Sims2EP9.exe"` as on Android (`s2_game_image_path`).
- **The mount is unproven until the Task 3 emulator step** (finding 18 is INFERRED). The runner plan
  symlinks `/tmp/ryu/sdcard/switch/sims2/game` to a read-only bind mount at `/sdmc-game`; Ryujinx may not
  follow the symlink, may want write access, or may use another sdcard path. Fallbacks, each an owner
  decision because it adds a copy or write access: (1) mount the directory read-only straight at the
  sdcard path if the container user can create the parents; (2) a private writable copy of the two files
  (about 19 MB, never committed) mounted read-write. Hard links need the private directory and
  `original/` on the **same filesystem**; on `EXDEV` the owner chooses a copy (a symlink would dangle in
  the container).
- Log, registry and settings files live wherever `void_game_main` derives them from its `data` argument;
  plan Task 12b lists each derived path and pins them under `sdmc:/switch/sims2/userdata` with a host test.
  A failure in a host stage before the guest runs is `host-stage-failed`, never `first-file-open`.

### Markers (one line each, `svcOutputDebugString` and stdout)
- `SIMS2_SWITCH_BOOT_OK` (unchanged), `SIMS2_SWITCH_WINDOW_BASE 0x... span 0x...` (unchanged, from the port).
- `SIMS2_SWITCH_HOST_STAGE <name>` before each `void_game_main` step (`fault_handlers`, `log_open`,
  `extender`, `stat`, `guest_reserve`, `threads`, `dispatch`, `files`, `registry`, `settings`, `modules`,
  `machine_enter`).
- `SIMS2_SWITCH_MODULE <name> <base> <size>` per mapped image (from the existing `pe.c` log line).
- `SIMS2_SWITCH_GUEST_ENTRY <va>` immediately before `void_call_guest(entry)`.
- `SIMS2_SWITCH_IMPORT <dll!name>` for the first 64 distinct import thunks called after entry.
- `SIMS2_SWITCH_GAME_THREAD stack_sz=<n>`: printed first by the game thread, from `threadGetSelf()`
  (what libnx recorded, finding 25).
- `SIMS2_SWITCH_BACKING live=<n> peak=<n>`: live and peak code-memory chunks, printed on every heartbeat.
- `SIMS2_SWITCH_STOP <reason> <detail>`, exactly once, where reason is one of `unimplemented-import`,
  `trap`, `exception`, `first-file-open`, `guest-exit`, `host-stage-failed`, `renderer-failed` (the
  renderer could not start or was lost; detail is the renderer's reason), `fatal` (a libnx `fatalThrow`, for
  example from switch-mesa's window buffer calls, or a libnx diagnostic abort; detail `rc=0x<hex>
  module=<m> description=<d> caller=+0x<ELF offset>`). The first terminal event
  wins (one mutex-protected latch shared by all threads); the guest thread then parks (heartbeat
  continues on the main thread so the runner can tell a hang from a stop). Precedence: the import thunk
  logs `[void] unimplemented import <key>` before it calls `void_lift_trap`, and the log sink turns that
  line into `STOP unimplemented-import`, so that reason wins over the `trap` that follows; a trap with no
  preceding import line is `STOP trap <va>`; a host fault delivered to the exception hook is `STOP
  exception pc=<hex> far=<hex>`.
- `SIMS2_SWITCH_FIRST_PRESENT frame=1`: printed once, from the present path (`void_android_frame_presented`
  after the backend present of the first frame). Not a STOP: the game keeps running.
- `SIMS2_LOG <line>`: every `void_log` line is also forwarded to `svcOutputDebugString`. **Rate rule
  (one rule, in spec and plan):** two independent budgets, 500 lines before `SIMS2_SWITCH_GUEST_ENTRY`
  and 2,000 lines after it; a line over its budget is dropped silently and counted; marker lines and the
  STOP line never count against a budget; line matching (import, module) still runs on dropped lines.

### Guarded edits (complete list, each reviewed against desktop-stand-in identity)
- `core.c`: `g_mem_base` initialised at runtime on Switch; Switch log sink call in `log_va`; fault
  handler body compiled out on Switch (install becomes a call to `switch_install_exception_hook()`,
  best effort, delivery in Ryujinx UNVERIFIED); `dladdr` use compiled out; `void_lift_trap` and the
  host thunk dispatch call the Switch milestone hooks (`STOP trap`, `IMPORT`).
- `threads.c`: crash handler and hold-sample profiler compiled out on Switch; stack bounds via a
  compat `pthread_getattr_np`.
- `main.c`: `main()` excluded on Switch; stage, guest-entry hooks under `VOID_PLATFORM_IS_SWITCH`.
- `kernel32.c`, `sims2_shims.c`: `tm_gmtoff`/`tm_zone` replaced on Switch by a compat
  `switch_utc_offset_seconds(time_t)`.
- `files.c`: JNI exports out; `UTIME_OMIT`, `statvfs` handled via compat; first-file-open hook.
- `audio.c`: `dlfcn.h` and the `dlsym` path guarded; `sem_timedwait` used on Switch.
- `pe.c` (only if needed): missing-import hook for the STOP line (otherwise the log sink suffices).
- `s2r_core.c`, `files.c`: JNI exports guarded out.

### Interfaces (exact names in the plan)
- `switch/compat`: `compat_mmap_*` table for anonymous and private-file mappings (malloc-backed,
  page aligned; `MAP_SHARED` with `PROT_WRITE` rejected with `ENOTSUP`, a read-only `MAP_SHARED` is
  served as a private copy (finding 28); `MAP_FIXED` rejected with `EINVAL` **only after** plan Task 4's
  memory-path check is green, finding 22), `munmap`,
  `mprotect` (no-op, returns 0), `madvise(MADV_DONTNEED)` (zero-fill for anonymous), `mincore`
  (all resident), `pwritev`/`preadv` loops, `dlopen` (NULL, `dlerror` text), `dlsym`/`dladdr` (0),
  `syscall(SYS_getrandom|SYS_gettid)`, `gettid` (per-thread counter), `cpu_set_t` macros and
  `sched_setaffinity`/`sched_getaffinity` (cores 0-2), `clock_nanosleep` (relative sleep),
  `CLOCK_THREAD_CPUTIME_ID`/`CLOCK_PROCESS_CPUTIME_ID` (mapped to the monotonic clock, documented as
  not CPU time), `pthread_getattr_np`, `getpriority`/`setpriority` (0), `__system_property_get`
  (empty, 0), `pthread_getcpuclockid` (`ENOSYS`; `iostat.c` treats it as unavailable), `timegm`,
  `switch_utc_offset_seconds`. Each semantic decision (UTC offset 0, CPU-time clocks mapped to the monotonic
  clock, `ENOSYS` for unknown syscalls, `gettid` as a counter and not a kernel id, `getpriority` 0) is recorded
  in ADR 0004, and the UTC offset 0 needs owner acknowledgement.
- `switch/runtime`: `switch_log_line(const char *)`, `switch_milestone_stage(const char *)`,
  `switch_milestone_entry(uint32_t va)`, `switch_milestone_import(const char *key)`,
  `switch_milestone_stop(const char *reason, const char *detail)` (first call wins across threads, returns 1
  then 0; a test-only reset exists for the concurrency test),
  platform stubs `s2r_vulkan_backend` (init fails with a note), `void_android_window_acquire` (NULL in
  M3), audio sink stub that drains the FIFO silently, `void_android_game_exited` (emits `STOP guest-exit`).
- `switch/m3/src/main.c`: `struct m3_boot_deps` (bind, thread start, game main, emit line) so the boot
  order is host-tested with fakes.

## Gates

### Host-testable (no emulator, no keys, no game files)
- Memory paths: preprocessed `memory.c` has no raw `mmap`/`munmap`/`mprotect`/`madvise` call (desktop
  stand-in on the host; the devkitA64 preprocess in Docker, SKIPPED without it) before any shim rejects
  `MAP_FIXED`.
- Compat shims: mmap table (0/1/many mappings, unmap unknown pointer `EINVAL`, private file mapping
  reads exact bytes, anonymous zero, read-only `MAP_SHARED` copy), `pwritev` partial writes, `timegm`
  and UTC offset against fixed vectors, cpu-set macros, `clock_nanosleep` deadline conversion with a
  fake clock; wrapper headers add only missing declarations (the preprocessed host-libc declarations are
  a subset of the preprocessed output with the wrappers).
- Host path joining with an `sdmc:` prefix (a directory literally named `sdmc:` in a temporary cwd).
- Backend: re-commit preserves contents; protection-only commit makes no port call; chunked backing
  keeps the handle count under the budget when committing an image-sized range (4,556 pages); last-page
  decommit unmaps the chunk; mid-commit port failure rolls back; `map_file` private copy; reset
  zero-fills (deviation recorded).
- Milestones: line formats, first-STOP-wins latch (two threads stopping together print exactly one line),
  precedence (import line before trap), import trace bound and de-duplication, stage order, log budgets at
  the exact boundaries (499, 500, 501 lines before entry; 1999, 2000, 2001 after).
- Boot sequence with fakes: BOOT_OK, bind, thread start with stack >= 64 MiB, game main, STOP on return.
- devkitA64 compile sweep of the full source list with a committed per-file snapshot; then zero failures.
- Full link of `sims2_m3.nro`; `nm -u` snapshot (`switch/m3_undefined_symbols.json`); a duplicate-symbol
  free link; NRO size recorded.
- Desktop-stand-in identity: every touched `android/` file preprocesses identically (with
  `-DVOID_DESKTOP_TEST` and `tools/desktop/include`, command in finding 24) at the merge base and at HEAD.
  A file that cannot be preprocessed is `SKIPPED` and fails the check, so plan Tasks 9 and 10 cannot go
  green here for that file; the owner then decides (for example run the preprocess in Docker). The stub
  headers are empty and identical for both sides, so a stub never hides a guard change that alters token
  output. The check proves only inertness off Switch in that configuration. Android NDK identity is
  **NOT RUN** (no NDK here) and is reported as such, never as a pass.
- M2 regression: `check_switch_all.py` stays green; M2 NROs still build (M3 is a separate target).

### Emulator-only (Ryujinx, owner keys and owner sdmc directory mounted read-only)
- sdmc probe: the NRO sees `sdmc:/switch/sims2/game/EP9/TSBin/Sims2EP9.exe` with the expected size.
- Handle probe: number of code-memory handles creatable before failure (recorded, EMULATOR-ONLY).
- Runtime probes in the Task 3 NRO, before the long build: `pthread_attr_setstacksize` honoured, `__thread`
  access on a pthread and on a libnx thread (`-mtp=soft`), `threadCreate` with a NULL stack of 64 MiB,
  `fopen`/`opendir`/`stat` on `sdmc:` with POSIX-style joins, availability of the finding 26 functions.
- Gate: three fresh runs of `sims2_m3.nro` with `--marker SIMS2_SWITCH_STOP`; each log must show
  `BOOT_OK`, `WINDOW_BASE`, every `HOST_STAGE`, two `MODULE` lines, `GAME_THREAD`, `GUEST_ENTRY`, and one
  `STOP` line; the rows record the peak live chunks. **Identical means the whole STOP line is equal**
  (reason and detail verbatim). An `exception` line whose `pc`/`far` differ, or a `first-file-open` path
  that differs because of a thread race, is reported as non-deterministic and keeps the gate red. If `GUEST_ENTRY` never appears, the row
  records `NOT REACHED` with the last stage marker, and the facts check stays RED.
- If keys or the sdmc directory are not supplied, the gate is **NOT RUN**, never passed. Host-only tasks
  may proceed provisionally (they do not depend on emulator output) except where a task names a probe
  result as its precondition; every NOT RUN row keeps the facts check red, and M3 is never declared reached
  while a probe or gate row is NOT RUN. A real probe result that contradicts a design assumption
  (`chunk_map` not 0) stops the plan (NO-GO).

### Hardware-only (not part of M3)
- Code-memory availability on real firmware (needs a loader that permits `svcControlCodeMemory` on
  the own process), the real handle-table limit, the memory budget with the image and pool committed,
  and placement. They join ADR 0003 when the owner runs the hardware gate. M3 adds no hardware claim.

### Ruling: first-present gate (2026-12-04)
The owner's goal is the real game running in the emulator. Reaching `GUEST_ENTRY` and a STOP line no longer
shows progress towards it: the guest already passes entry and stops at its first `IDirect3D9::CreateDevice`.
The M3 end point therefore becomes **the game presents its first frame through the Switch renderer**: three
fresh runs of `sims2_m3.nro` with `--marker SIMS2_SWITCH_FIRST_PRESENT` each print
`SIMS2_SWITCH_FIRST_PRESENT frame=1` (a checksum of the frame is NOT required). The STOP-line mechanism
stays for every defined stop reason (`renderer-failed` added, so a renderer that cannot start ends in exactly
one STOP line instead of a bare `_exit(1)`); the gate row records the STOP line, or `none` when the run
presented without stopping. A run without the first-present line (`NOT REACHED`) keeps the facts check red.
EMULATOR-ONLY; never a hardware claim; status stays spike, not playable.

## Go/no-go
**Status today: spike, not playable.** Emulator bring-up (ADR 0004 "M3 bring-up iterations",
EMULATOR-ONLY, NOT hardware): the game presents its first frame through the Switch GLES renderer in three
fresh runs (`SIMS2_SWITCH_FIRST_PRESENT frame=1`, exit 0), reading its data from the stored game ZIP mounted
read-only. Gate item 4 (ruling above) holds in the emulator; item 5 still waits on the owner (UTC offset 0
acknowledgement), so M3 is not declared reached here.

M3 is reached (in the emulator only) if all hold:
1. All selected host, render, MojoShader, compat and Switch runtime sources compile with devkitA64 GCC
   (snapshot shows zero failures), with no edit to generated code.
2. `sims2_m3.nro` links with the patched generated set, no duplicate and no undefined symbols beyond
   the reviewed snapshot.
3. Host tests are green, and every touched `android/` file passes the desktop-stand-in identity check.
4. Emulator gate (ruling above): three runs reach `SIMS2_SWITCH_GUEST_ENTRY` and print
   `SIMS2_SWITCH_FIRST_PRESENT frame=1`, with the same STOP line or `none` in each, labelled EMULATOR-ONLY.
5. The owner has approved, or rejected with an alternative, the chunk-granular reset deviation, and has
   acknowledged the UTC offset 0 decision.

NO-GO (stop and re-plan) if:
- The images cannot be backed: the chunked design still exceeds the emulator's handle or memory limit.
- The patched generated set does not compile under GCC without generated-code edits.
- The host cannot reach `void_modules_init` because a POSIX dependency has no workable shim
  (for example threads cannot be created with the needed stack) and no guarded alternative exists.
- Guarded edits would change desktop-stand-in preprocessed output of a touched file.
- The link reports a relocation overflow that `-Wl,--no-relax` or a linker script cannot fix.
- The probe shows fewer code-memory handles than the derived budget and the pool cannot shrink enough.
Who decides: the executing agent stops at the task, records the input in ADR 0004 and reports to the
session lead; the owner decides the next step. No one edits generated code or weakens a check to pass.

An emulator result alone is never reported as a hardware result.

## What the owner must supply
- **A private sdmc directory** (not in git, outside the repo or under the git-ignored `tmp/`) with the
  layout `EP9/TSBin/Sims2EP9.exe` and `EP9/TSBin/ijl15.dll`, made from `original/` by hard link (`ln`,
  no copy; the directory and `original/` must be on the same filesystem, else the owner chooses a private
  copy) or by the owner. The runner mounts it read-only with `--sdmc DIR`; it checks the two paths
  with `stat` only and never opens them. TSData (from `tmp/The-Sims-2-apkvision.zip`) is **not needed
  for M3**; extracting it is an M4 decision (into a new empty directory under `/tmp`, `python3 -I`).
- Keys directory for `--keys`, as in M2 (never read by agents).
- Decision: approve, or reject with an alternative, chunk-granular reset (contract deviation, see
  Approaches).
- Acknowledgement: guest-visible local time is UTC (offset 0) in M3, because Horizon newlib has no zone
  data.
- Decision (optional): whether a WinMain marker is wanted beyond the PE-entry marker. M3 adds none;
  the emulator gate records a candidate WinMain VA only if the import trace gives evidence for it, marked
  INFERRED. A marker for it is a follow-up task.

## Risks
- **Handle limit (finding 13).** Even chunked, the guest working set may exceed the handle table or
  the 3.2 GiB budget. The handle probe and the pool size are recorded; a larger chunk size is the first
  lever.
- **Pool exhaustion.** Chunk-granular commit of sparse pages may exhaust the 384-chunk pool before the images
  and heap are in; the peak-chunk marker measures it, and a larger pool or smaller chunk is the first lever.
- **Shim fidelity.** `mmap` emulation copies files into heap memory; large mappings (zip, texture
  cache, shader library) cost RAM. M3 only needs startup; the copies are recorded, not optimised.
- **Patched generated code under GCC (finding 6).** `localize_registers`, `msvc_jumps` and the other
  rewrites were only ever compiled by clang. A GCC failure there is a NO-GO input, not a patch site.
- **Full rebuild cost.** One generated-side task; about 13 minutes and 7.6 GB per rebuild.
- **Threads and TLS (findings 20, 21).** libnx newlib pthreads, stack sizes and `-mtp=soft` TLS in
  host code are unverified; the boot test checks the game thread's stack size, the emulator shows the rest.
- **Exception delivery.** Whether Ryujinx delivers guest-process exceptions to `__libnx_exception_handler`
  is UNVERIFIED; a crash may only show as exit 3/4 with the last marker.
- **Emulator fidelity.** Code-memory remap content was not zero in the emulator (ADR 0002); the backend
  memsets. Other svc behaviour may differ on hardware.
- **Desktop stand-in is not Android.** Identity under `VOID_DESKTOP_TEST` shows the guards are inert
  off Switch for that configuration; Android NDK identity stays NOT RUN.
- **TSData absence.** Settings, language or registry seeding may stop early without TSData; that is a
  valid M3 STOP outcome and an M4 input.

## Left to the builder
- Internal layout of `switch/compat` and `switch/runtime`, provided the interfaces above exist and are
  host-tested.
- The chunk size (default 2 MiB) and pool size (default 768 MiB), provided both are constants in one
  header, the handle budget is derived from them, and all three are recorded in ADR 0004.
- Whether the STOP line for a missing import comes from a `pe.c` hook or from the log sink matching the
  `[void] unimplemented import` line, provided the host test pins the format.
