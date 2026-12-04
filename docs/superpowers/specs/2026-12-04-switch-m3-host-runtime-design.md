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
  M2 NRO already uses about 131 MB of code.
- New tracked paths must pass `git check-ignore -v`; under `switch/` only `*.c *.h *.inc *.py *.md
  *.json Makefile` are allowlisted, so snapshots are `.json`.
- Object Calisthenics and fail-fast rules apply to new code in `switch/` and `tools/`. Existing
  `android/` code keeps its style; guarded blocks follow the surrounding file.

## Recon findings

Marks: **VERIFIED-SRC** (read in repo or libnx source this session), **VERIFIED-MEASURED** (a command
was run), **VERIFIED-RECON** (from the M3 compile recon: syntax-only `aarch64-none-elf-gcc -c` in the
toolchain image, logs under `/tmp/m3-recon-*`, not re-run here), **INFERRED** (reasoned, not checked),
**UNVERIFIED** (must be checked before it is relied on).

| # | Finding | Mark |
|---|---|---|
| 1 | Compile clean as-is (syntax-only, `-D__SWITCH__ -DVOID_GUEST_BASE_RUNTIME`): registry, dircache, script, input, strings, iostat, eh (with `-D_longjmp=longjmp`), guest_jmp, hud, main, crt_native, user32, sims2_fast, sims2_settings, sims2_touch, sims2_cheats, sims2_cs_drag, sims2_audio, sims2_castaway_audio, d3d9_atc/ff/filter/format/resource/shader/texel, d3dx9, sims2_bc1/normalmap/shaderasm/text/ui_quality, s2r_format, s2r_texcache, s2r_translate. `pe.c` compiles with `-isystem /opt/devkitpro/portlibs/switch/include` (zlib). All d3d9/s2r files need that include for `GLES3/gl32.h`. | VERIFIED-RECON |
| 2 | Fail on missing POSIX/Linux/Android APIs that a header shim can supply: `sys/mman.h` (core, memory, zip_files, d3d9_texcache, s2r_shaderlib), `dlfcn.h` (core, threads, audio, d3d9_texcache, perf_hint), `sys/syscall.h` (zip_files, sims2_shims), `sys/prctl.h`, `sys/uio.h`/`pwritev` (readcache), `cpu_set_t`/`sched_*affinity` (readcache, threads, sims2_extender, d3d9_thread), `gettid` (threads, d3d9_device, d3d9_thread, s2r_gles), `clock_nanosleep` (system, d3d9_gl), `CLOCK_THREAD_CPUTIME_ID`/`CLOCK_PROCESS_CPUTIME_ID`, `pthread_getattr_np`, `getpriority`/`setpriority`, `mincore`, `timegm`, `sys/system_properties.h` (s2r_core, s2r_draw, s2r_gles, s2r_shaderlib), `android/native_window.h` (s2r_gles). | VERIFIED-RECON |
| 3 | Fail on things a header shim cannot supply (need guarded edits): newlib `struct tm` has no `tm_gmtoff`/`tm_zone` (kernel32, sims2_shims); newlib `struct sigaction` has no `sa_sigaction`, no `SA_SIGINFO`, no `siginfo_t.si_addr`, no `ucontext.h` (core fault handler, threads crash handler and hold-sample profiler); `g_mem_base` static initializer is not constant under `-DVOID_GUEST_BASE_RUNTIME` (core.c:25); JNI exports need `jni.h` (s2r_core, files); `UTIME_OMIT`, `FNM_CASEFOLD`, `statvfs` (files). | VERIFIED-RECON |
| 4 | Android-only, excluded on Switch: `android_main.c` (an empty TU without `VOID_ANDROID_APP`; JNI glue), `perf_hint.c`, `guest_mem_posix.c` (superseded by `guest_mem_switch`), the AAudio block of `audio.c` (compiled out without `VOID_ANDROID_APP`). | VERIFIED-RECON |
| 5 | Not covered by the recon: host `com.c`, `dinput8.c`, `sims2_patches.c`, `sims2_rgb24.c`, `sims2_loading.c`, `sims2_previews.c`, `sims2_tooltip.c`, `sims2_resource.c`, `sims2_safe_quit.c`, `sims2_castaway_lifetime.c`; render `s2r_ff.c`, `s2r_filter.c`, `s2r_present.c`, `s2r_process.c`, `s2r_uifilter.c`; `android/launcher/native/zipmount.c` (includes `sys/mman.h`); the MojoShader sources; `render_builtins()` output `s2r_builtins.inc`. Linking was not attempted by the recon. | VERIFIED-SRC (file list); UNVERIFIED (compile) |
| 6 | The Android build compiles **patched** generated sources: `override_source()` renames every `NATIVE_OVERRIDES` function to `<name>_lifted`, routes dispatch entry `0xA09AC040` to `sims2_resource_enumerate`, and applies extender, safe-quit and other patches that call `s2_*` host functions. `crt_native.c` defines `sub_A08264A0` and calls `sub_A08264A0_lifted`. The M2 Switch build compiles the raw sources, so linking the host would give duplicate and undefined symbols. `tools/build_desktop.py` reuses the same pipeline (`import build_android as B`, `B.override_source(origin, local_xmm=True)`, `B.resource_enumeration_source`, `B.render_builtins`) without the NDK. | VERIFIED-SRC; link failure INFERRED |
| 7 | `override_source()` reads the lifted image (`generated/input/Sims2EP9.exe`) for direct jump tables and checks it against `report.json`; it writes patched copies under `B.OUT/patched`. The image path is `B.ROOT / MODULE_IMAGES[...]` and the extra include flag is `source.parent.relative_to(B.ROOT)`, so the patch step must run with `B.ROOT` at the main checkout (where `generated/` lives) and `B.OUT` in the worktree; the resulting `-Igenerated/<module>` flag then resolves inside docker against the `/src/generated` mount. | VERIFIED-SRC; INFERRED (path plan) |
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
(same rule as the M2 fallback). A handle-count probe in the emulator records the real limit there;
the hardware limit stays UNVERIFIED.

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

### Markers (one line each, `svcOutputDebugString` and stdout)
- `SIMS2_SWITCH_BOOT_OK` (unchanged), `SIMS2_SWITCH_WINDOW_BASE 0x... span 0x...` (unchanged, from the port).
- `SIMS2_SWITCH_HOST_STAGE <name>` before each `void_game_main` step (`fault_handlers`, `log_open`,
  `extender`, `stat`, `guest_reserve`, `threads`, `dispatch`, `files`, `registry`, `settings`, `modules`,
  `machine_enter`).
- `SIMS2_SWITCH_MODULE <name> <base> <size>` per mapped image (from the existing `pe.c` log line).
- `SIMS2_SWITCH_GUEST_ENTRY <va>` immediately before `void_call_guest(entry)`.
- `SIMS2_SWITCH_IMPORT <dll!name>` for the first 64 distinct import thunks called after entry.
- `SIMS2_SWITCH_STOP <reason> <detail>`, exactly once, where reason is one of `unimplemented-import`,
  `trap`, `first-file-open`, `guest-exit`, `host-stage-failed`. The first terminal event wins;
  the guest thread then parks (heartbeat continues on the main thread so the runner can tell a hang
  from a stop).
- Every `void_log` line is also forwarded to `svcOutputDebugString` with the prefix `SIMS2_LOG ` (rate
  limit: first 2,000 lines), so failures between markers are visible.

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
  page aligned, `MAP_SHARED` rejected with `ENOTSUP`, `MAP_FIXED` rejected with `EINVAL`), `munmap`,
  `mprotect` (no-op, returns 0), `madvise(MADV_DONTNEED)` (zero-fill for anonymous), `mincore`
  (all resident), `pwritev`/`preadv` loops, `dlopen` (NULL, `dlerror` text), `dlsym`/`dladdr` (0),
  `syscall(SYS_getrandom|SYS_gettid)`, `gettid` (per-thread counter), `cpu_set_t` macros and
  `sched_setaffinity`/`sched_getaffinity` (cores 0-2), `clock_nanosleep` (relative sleep),
  `CLOCK_THREAD_CPUTIME_ID`/`CLOCK_PROCESS_CPUTIME_ID` (mapped to the monotonic clock, documented as
  not CPU time), `pthread_getattr_np`, `getpriority`/`setpriority` (0), `__system_property_get`
  (empty, 0), `timegm`, `switch_utc_offset_seconds`.
- `switch/runtime`: `switch_log_line(const char *)`, `switch_milestone_stage(const char *)`,
  `switch_milestone_entry(uint32_t va)`, `switch_milestone_import(const char *key)`,
  `switch_milestone_stop(const char *reason, const char *detail)` (first call wins, returns 1 then 0),
  platform stubs `s2r_vulkan_backend` (init fails with a note), `void_android_window_acquire` (NULL in
  M3), audio sink stub that drains the FIFO silently, `void_android_game_exited` (emits `STOP guest-exit`).
- `switch/m3/src/main.c`: `struct m3_boot_deps` (bind, thread start, game main, emit line) so the boot
  order is host-tested with fakes.

## Gates

### Host-testable (no emulator, no keys, no game files)
- Compat shims: mmap table (0/1/many mappings, unmap unknown pointer `EINVAL`, private file mapping
  reads exact bytes, anonymous zero), `pwritev` partial writes, `timegm` and UTC offset against fixed
  vectors, cpu-set macros, `clock_nanosleep` deadline conversion with a fake clock.
- Backend: re-commit preserves contents; protection-only commit makes no port call; chunked backing
  keeps the handle count under the budget when committing an image-sized range (4,556 pages); last-page
  decommit unmaps the chunk; mid-commit port failure rolls back; `map_file` private copy; reset
  zero-fills (deviation recorded).
- Milestones: line formats, first-STOP-wins latch, import trace bound and de-duplication, stage order.
- Boot sequence with fakes: BOOT_OK, bind, thread start with stack >= 64 MiB, game main, STOP on return.
- devkitA64 compile sweep of the full source list with a committed per-file snapshot; then zero failures.
- Full link of `sims2_m3.nro`; `nm -u` snapshot (`switch/m3_undefined_symbols.json`); a duplicate-symbol
  free link; NRO size recorded.
- Desktop-stand-in identity: every touched `android/` file preprocesses identically (with
  `-DVOID_DESKTOP_TEST` and `tools/desktop/include`) at the merge base and at HEAD. Android NDK identity
  is **NOT RUN** (no NDK here) and is reported as such, never as a pass.
- M2 regression: `check_switch_all.py` stays green; M2 NROs still build (M3 is a separate target).

### Emulator-only (Ryujinx, owner keys and owner sdmc directory mounted read-only)
- sdmc probe: the NRO sees `sdmc:/switch/sims2/game/EP9/TSBin/Sims2EP9.exe` with the expected size.
- Handle probe: number of code-memory handles creatable before failure (recorded, EMULATOR-ONLY).
- Gate: three fresh runs of `sims2_m3.nro` with `--marker SIMS2_SWITCH_STOP`; each log must show
  `BOOT_OK`, `WINDOW_BASE`, every `HOST_STAGE`, two `MODULE` lines, `GUEST_ENTRY`, and one `STOP` line;
  the STOP reason and detail must be identical across runs. If `GUEST_ENTRY` never appears, the row
  records `NOT REACHED` with the last stage marker, and the facts check stays RED.
- If keys or the sdmc directory are not supplied, the gate is **NOT RUN**, never passed.

### Hardware-only (not part of M3)
- Code-memory availability on real firmware (needs a loader that permits `svcControlCodeMemory` on
  the own process), the real handle-table limit, the memory budget with the image and pool committed,
  and placement. They join ADR 0003 when the owner runs the hardware gate. M3 adds no hardware claim.

## Go/no-go
**Status today: spike, not playable.**

M3 is reached (in the emulator only) if all hold:
1. All selected host, render, MojoShader, compat and Switch runtime sources compile with devkitA64 GCC
   (snapshot shows zero failures), with no edit to generated code.
2. `sims2_m3.nro` links with the patched generated set, no duplicate and no undefined symbols beyond
   the reviewed snapshot.
3. Host tests are green, and every touched `android/` file passes the desktop-stand-in identity check.
4. Emulator gate: three runs reach `SIMS2_SWITCH_GUEST_ENTRY` and end in the same `SIMS2_SWITCH_STOP`
   line, labelled EMULATOR-ONLY.
5. The owner has approved, or rejected with an alternative, the chunk-granular reset deviation.

NO-GO (stop and re-plan) if:
- The images cannot be backed: the chunked design still exceeds the emulator's handle or memory limit.
- The patched generated set does not compile under GCC without generated-code edits.
- The host cannot reach `void_modules_init` because a POSIX dependency has no workable shim
  (for example threads cannot be created with the needed stack) and no guarded alternative exists.
- Guarded edits would change desktop-stand-in preprocessed output of a touched file.

An emulator result alone is never reported as a hardware result.

## What the owner must supply
- **A private sdmc directory** (not in git, outside the repo or under the git-ignored `tmp/`) with the
  layout `EP9/TSBin/Sims2EP9.exe` and `EP9/TSBin/ijl15.dll`, made from `original/` by hard link (`ln`,
  no copy) or by the owner. The runner mounts it read-only with `--sdmc DIR`; it checks the two paths
  with `stat` only and never opens them. TSData (from `tmp/The-Sims-2-apkvision.zip`) is **not needed
  for M3**; extracting it is an M4 decision (into a new empty directory under `/tmp`, `python3 -I`).
- Keys directory for `--keys`, as in M2 (never read by agents).
- Decision: approve, or reject with an alternative, chunk-granular reset (contract deviation, see
  Approaches).
- Decision (optional): whether a WinMain marker is wanted beyond the PE-entry marker. M3 adds none;
  the emulator gate records a candidate WinMain VA only if the import trace gives evidence for it, marked
  INFERRED. A marker for it is a follow-up task.

## Risks
- **Handle limit (finding 13).** Even chunked, the guest working set may exceed the handle table or
  the 3.2 GiB budget. The handle probe and the pool size are recorded; a larger chunk size is the first
  lever.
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
  header and recorded in ADR 0004.
- Whether the STOP line for a missing import comes from a `pe.c` hook or from the log sink matching the
  `[void] unimplemented import` line, provided the host test pins the format.
