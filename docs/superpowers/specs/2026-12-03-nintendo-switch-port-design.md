# Nintendo Switch port (homebrew `.nro`) — design

Status: **draft, awaiting approval**. Date: 2026-12-03.

## Intent
Add Nintendo Switch as a build target of this port, so the statically recompiled
The Sims 2 Legacy Collection runs as a native homebrew application (`.nro`, libnx,
custom firmware such as Atmosphère) with the user's own game data on the SD card.

## Goals
- A `.nro` that boots, reaches the main menu and renders, then grows toward playable.
- Reuse the ARM64 (aarch64) recompiled code and the existing GLES renderer; do not fork them.
- Spec-driven, test-first: every platform seam has a host-runnable check before a Switch binary exists.
- Reproducible toolchain in Docker (`docker-dev` context), no host-wide installs.
- Docs, `CLAUDE.md` and tooling describe Switch as a first-class target.

## Non-goals
- Shipping game data, keys, firmware or the original EXE/DLL (same rule as Android).
- Vulkan on Switch, Castaway Stories module (Legacy only, as in 0.4-dev), installable NSP/title.
- Linux-on-Switch (L4T) route.

## Anti-goals
- A Switch fork of `android/host` or `android/render` that diverges from Android.
- Changes that regress the Android or Linux desktop build.

## Constraints and findings (from the code)
- `android/host/main.c`, `android_main.c`, `core.c` and `tools/desktop/platform.c` show the
  existing pattern: a platform shim satisfies symbols the renderer/host expect
  (`void_android_window_acquire`, Vulkan stubs). The Switch shim follows this pattern.
- Code uses `__ANDROID__` in `core.c`, `d3d9_shader.c`, `sims2_touch.c`, `sims2_settings.c`,
  `sims2_cheats.c`, `sims2_normalmap.c`, `sims2_shaderasm.c`; these need a platform macro layer.
- **Top risk — guest memory commit model.** On aarch64 the guest is *not* identity-mapped:
  `ADDR(va) = (uint32_t)va + VOID_GUEST_BASE` with a constant `VOID_GUEST_BASE = 0x2000000000` and a
  4 GiB window (`VOID_GUEST_SPAN`), see `android/runtime/recomp_types.h` and `android/host/memory.c`
  (`void_guest_reserve`). So the base-offset design already exists and generated code needs no change.
  The problem is the *backing*: the window is reserved with `mmap(PROT_NONE, MAP_NORESERVE)` and
  committed/decommitted page-by-page with `mprotect`/`madvise(MADV_DONTNEED)`/`MAP_FIXED` remaps
  (`memory.c` lines ~118-612, plus dlmalloc hooks `guest_sys_alloc/free`). Horizon has none of these
  semantics. libnx offers `virtmemReserve` for address space and `svcMapMemory` from the process heap
  (`svcSetHeapSize`), so a Switch backend must own a page pool and map/unmap pages into the window.
  Must be proven in the M2 spike. `void_vm_map_file` (file-backed `MAP_FIXED`) needs a read-into-pages fallback.
- **Memory budget.** 4 GB shared. Decision (owner): **title-takeover (full memory) is the supported mode**;
  applet mode is out of scope. Measure real limits in the emulator.
- **Threads.** The runtime uses real pthreads and suspend counts (`check_thread_suspend.py`);
  newlib/libnx thread suspend support must be verified (`svcSetThreadActivity`).
- **Compiler.** Generated C is built with clang; devkitA64 ships GCC. Prefer clang targeting
  `aarch64-none-elf` with the libnx sysroot; verify generated code builds.
- **Graphics.** Use EGL/GLES via switch-mesa (nouveau) from devkitPro portlibs; confirm GLES 3
  feature level the renderer needs. Fallback: deko3d backend (large; out of scope).
- Audio: `audren`/`audout`; input: `hid` (pads, touch); storage: `sdmc:/switch/sims2/`.

- **Publication allowlist.** `.gitignore` ignores everything except an explicit list (`/*`, then `!/android/`...).
  `docs/`, `CLAUDE.md`, `/switch/`, `docker/` and `README.md` (the allowlist names lowercase `readme.md`) are
  currently ignored. The plan must add allowlist entries for whatever should be published; `CLAUDE.md` and
  `docs/` stay private unless the owner says otherwise.

## Approaches considered
1. **Native homebrew `.nro` on top of the ARM64 build (chosen by the user).** Shim + new
   platform layer, reuse generated code and GLES renderer. Highest effort, best result.
2. Run the Linux aarch64 desktop build under L4T Ubuntu. Cheapest, but requires installing
   Linux; rejected by the user.
3. Rewrite the renderer on deko3d. Best performance, far larger; deferred.

## Design
```
switch/                      new platform layer (no logic duplicated from android/)
  platform/                  libnx glue: window/EGL, hid, audio, fs, memory, threads
  include/                   switch-only headers, platform macro header
  Makefile or CMake          devkitPro toolchain file (clang aarch64-none-elf)
tools/build_switch.py        mirrors build_android.py/build_desktop.py, reuses B.* helpers
tools/check_switch_*.py      host-runnable specs (fake libnx) + emulator smoke
docs/superpowers/specs/      specs (this file); docs/adr/ for decisions
reference/libnx              submodule (pinned, ISC), headers/sysroot reference
docker/switch/Dockerfile     devkitpro/devkita64 image + clang, build in docker-dev
```
- Introduce `android/host/platform.h` (name TBD) mapping `VOID_PLATFORM_{ANDROID,DESKTOP,SWITCH}`
  and replace raw `__ANDROID__` checks one file per commit, keeping Android output identical.
- Guest memory behind an abstraction (`guest_mem_reserve/commit/protect`) with an mmap
  backend (Android/desktop) and a libnx backend.
- Process: each seam gets a spec in `docs/superpowers/specs`, a failing host check first (TDD),
  then the implementation, then atomic commits (one logical change each).

## Milestones
- M0 Scaffolding: Docker toolchain, `reference/libnx` submodule, `build_switch.py` hello-world `.nro`
  that runs in an emulator, `dependencies.json` entry, `CLAUDE.md`/docs updates.
- M1 Platform macro layer and memory abstraction (host-tested, Android unchanged).
- M2 Spike: guest address space + generated code linking for aarch64 newlib.
- M3 Renderer on EGL/GLES, black-screen to first frame.
- M4 Audio, input (pads, touch), SD-card storage.
- M5 Menu reachable, performance/memory tuning, packaging, docs.
This design's first plan covers **M0 and M1 only**; M2 is a spike with its own go/no-go.

## Left to the builder
Exact directory names, build system (Make vs Python-only), emulator choice for smoke tests,
macro naming, and the guest-base strategy chosen by M2 evidence.

## Decisions by the owner
- Full-memory title-takeover is the supported launch mode.
- Acceptance runs on an emulator inside Docker, for idempotent and deterministic runs
  (emulator choice pending recon, see `docker/switch/`).
- `.gitignore` allowlist adjusted (Switch sources, docker, docs, README.md); `CLAUDE.md` stays private.

## Platform seams (recon)
`android_main.c` mixes JNI, `ANativeWindow` and lifecycle: first split. Window is already a seam
(`void_android_window_acquire`, used by `s2r_gles.c`/`s2r_vulkan.c`). Audio is AAudio-only (`audio.c`):
needs an `audout`/`audren` backend. Logging in `core.c`, perf hints in `perf_hint.c`, texconv via
`dlopen("libs2texconv.so")` in `d3d9_texcache.c` (static link on Switch), `s2r_vkdriver.c` is Vulkan-only
(skipped). `__ANDROID__` blocks in `sims2_touch.c`, `sims2_settings.c`, `sims2_normalmap.c`,
`sims2_shaderasm.c`, `d3d9_shader.c` still need a closer read.

## Emulator-in-Docker acceptance (recon, mostly unverified)
- Build image: `devkitpro/devkita64` (confirmed to exist; ships devkitA64, switch-tools, libnx and portlibs
  per its overview). Whether `switch-mesa` and `clang` are included is **unverified**: M0 starts with
  `docker run --rm devkitpro/devkita64 dkp-pacman -Q | grep -Ei 'mesa|libnx|clang'`. Pin the image by digest.
- Run image: Eden (active, GPLv3; LinuxServer publishes a Docker image). No source confirmed headless
  `.nro` launch, screenshot or exit-code support; Ryubing/Citron/Sudachi status unverified.
  Emulator needs user-supplied firmware/`prod.keys`: mounted secret, never committed or baked into an image.
- So **headless emulator acceptance is a spike (M0b), not an assumption.** Fallback gate in CI:
  build-only checks (compile, ELF/NRO validation, host-run specs with fake libnx); emulator run local.
- Determinism candidates: software Vulkan (lavapipe) and a fixed seed/clock; unproven.
