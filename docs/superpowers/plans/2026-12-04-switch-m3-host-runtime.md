# Nintendo Switch M3 Host Runtime Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Compile the existing Win32 compat host runtime (`android/host`, `android/render`, MojoShader) for Horizon with devkitA64 GCC through a `switch/compat` shim layer and a few guarded edits, link it with the 445 generated objects built from Android's patched sources into one NRO (`sims2_m3.nro`), map `Sims2EP9.exe` and `ijl15.dll` from the emulator SD card into the runtime guest window, run the Windows startup on a 64 MiB guest thread, and record in the emulator the first milestone: `SIMS2_SWITCH_GUEST_ENTRY` followed by one `SIMS2_SWITCH_STOP <reason>` line. The plan ends there. It does not claim gameplay, rendering, audio, input or any hardware result.

**Architecture:** POSIX gaps are filled by headers under `switch/compat/include` (first on the include path) and shims under `switch/compat/*.c`; the portable shim logic is host-tested with `cc`, and only `compat_nx.c` touches libnx. What a header cannot fix is a `#if VOID_PLATFORM_IS_SWITCH` block in `android/host`, each checked by a desktop-stand-in preprocessed identity check. The guest window backend keeps the M2 `svc_port` seam, but backs memory with 2 MiB code-memory chunks (one handle per chunk) and preserves contents on re-commit. The generated set is compiled from `build_android.override_source()` output, as `tools/build_desktop.py` does. Switch glue (`switch/runtime`) sends `void_log` lines and milestone markers to `svcOutputDebugString`. A new NRO source dir (`switch/m3/src`) binds the backend, starts the game thread and calls the host's `void_game_main` with `sdmc:/switch/sims2/...` paths. M2 targets and checks stay as they are.

**Tech Stack:** C11 (host `cc` for `android/tools/*_check.c`), Python 3 stdlib (`tools/check_*.py`, `tools/build_switch_*.py`, importing `tools/build_android.py` as a library the way `build_desktop.py` does), Docker (`docker-dev`, image `sims2-switch-toolchain`, digest-pinned), devkitA64 GCC 15.2.0, libnx v4.12.0, portlibs Mesa (`libEGL.a`, `libglapi.a`, `libGLESv2.a`, `libdrm_nouveau.a`) and `libz.a`, Ryujinx 1.3.31 `SoftwarePageTable` (owner-approved, ADR 0001).

**Spec:** `docs/superpowers/specs/2026-12-04-switch-m3-host-runtime-design.md`

## Global Constraints
- Full-memory title takeover is the only Switch launch mode. M3 is a spike: every status line says "spike, not playable".
- Work only in the worktree `.worktrees/switch-m3` (branch `switch-m3`). The main checkout is read-only.
- `android/` edits are allowed only as `#if VOID_PLATFORM_IS_SWITCH` / `#if !VOID_PLATFORM_IS_SWITCH` blocks (or inside existing `VOID_PLATFORM_IS_ANDROID` blocks), only where a `switch/compat` header or shim cannot help, and every touched file must pass `tools/check_switch_m3_identity.py` (Task 9). `tools/build_android.py` and `tools/build_desktop.py` are not edited; Switch tools import `build_android` and override module globals in their own process only.
- Generated code is local-only and never edited. Docker reaches the main checkout's `generated/` through the read-only mount at `/src/generated`; the worktree's `generated/` stays a real empty mountpoint (`ensure_mountpoint`). Host-side Python reads the main checkout's `generated/` by absolute path and writes only under the worktree's `build/switch/`. Nothing under `generated/` or `build/` is ever committed; `git status --short` must stay clean of them.
- The original EXE and DLL, TSData, keys and firmware are never committed, never baked into an NRO or romfs, and never read or printed by the runner. Keys reach the emulator only through `--keys`; game files only through `--sdmc` (read-only mount, stat-only validation). Never `git add -f`. `tmp/The-Sims-2-apkvision.zip` is not opened in M3.
- Compiles and runs happen in Docker with `--context docker-dev` (override `SIMS2_DOCKER_CONTEXT`), the repo mounted read-only at `/src`, outputs under `build/switch/` or `/tmp/switch-m3-*`.
- Every change to the generated build's flags or patches forces a full rebuild (about 13 minutes at 16 jobs, about 7.6 GB host RAM, up to 1.3 GB per job). All generated-side changes are in Task 11 only.
- New tracked paths must pass `git check-ignore -v`. Under `switch/` only `*.c *.h *.inc *.py *.md *.json Makefile` are allowlisted; snapshots are `.json`.
- Checks match the `check_switch_all.py` discovery patterns (`check_switch_*.py`, `check_platform_*.py`, `check_guest_mem*.py`, `check_page_pool.py`). Host C tests live in `android/tools/*_check.c`.
- Object Calisthenics and fail-fast rules apply to new code in `switch/` and `tools/`: functions at most 15 lines, no `else`, guards first, specific errors (never swallowed), `snake_case`, `PascalCase` types, `UPPER_CASE` constants. Guarded blocks inside `android/` follow the surrounding file's style.
- Atomic commits, one logical change each. Attribution trailers on every commit are the ones supplied by the executing session's attribution instructions.
- `CLAUDE.md` is git-ignored and private. Do not edit it for this plan.

## Review Focus
- Android and desktop output do not change: every touched `android/` file passes the desktop-stand-in identity check, and the Android NDK identity is reported as NOT RUN, never as a pass (Tasks 9, 10, 16).
- The handle count of the backing stays under the budget for an image-sized commit, and re-commit never zeroes live pages (Tasks 4, 5). The chunk-granular reset is written down as a contract deviation that needs owner approval (Task 5, ADR 0004).
- The generated objects come from the same patched sources as Android: the native-override check shows `sub_A08264A0_lifted` defined in generated code and `sub_A08264A0` defined only by `crt_native.c` (Tasks 11, 14).
- `SIMS2_SWITCH_STOP` is printed exactly once, by the first terminal event, and `SIMS2_SWITCH_GUEST_ENTRY` only immediately before `void_call_guest(entry)` (Tasks 12, 13).
- The runner never opens anything under `--sdmc` or `--keys` (Task 2).
- No emulator result is reported as a hardware result; NOT RUN and NOT REACHED rows keep the facts check red (Task 15).
- M2 stays green: `check_switch_all.py` passes, and the M2 self-test NRO still prints `SIMS2_SWITCH_WINDOW_OK` after the backing change (Tasks 5, 14).

---

### Task 1: Record the M3 facts

**Files:**
- Create: `docs/adr/0004-switch-m3-host-runtime-facts.md`, `tools/check_switch_m3_facts.py`
- Modify: `docs/adr/README.md` (index entry for 0004)

**Interfaces:**
- Produces: `python3 tools/check_switch_m3_facts.py` (exit 0 only when the ADR and the sources agree). The ADR holds the spec's findings 1-21 with their marks (VERIFIED-SRC, VERIFIED-MEASURED, VERIFIED-RECON, INFERRED, UNVERIFIED) and the sections "Contract conformance" (chunk-granular reset deviation, PENDING OWNER approval), "Compile sweep" (Tasks 6-10), "Generated build" (Task 11), "Link results" (Task 14), "Probe results (EMULATOR-ONLY)" (Task 3), "Emulator results (EMULATOR-ONLY)" (Task 15). Later tasks extend the check.

- [ ] **Step 1: Write failing test** `tools/check_switch_m3_facts.py`: (a) the ADR exists and contains `EMULATOR-ONLY`, `VERIFIED-SRC`, `VERIFIED-RECON`, `INFERRED`, `UNVERIFIED`, `Contract conformance`, `chunk`, `PENDING OWNER`, `NOT RUN`, and 21 fact rows (lines starting `| <n> |` for n = 1..21); (b) source facts hold: `switch/platform/svc_port_libnx.c` contains `svcCreateCodeMemory`; `android/host/pe.c` contains `0x503BF839u` and `0x63A7E008u`; `android/host/main.c` contains `void_call_guest(entry`; `reference/libnx/nx/source/runtime/init.c` contains `fsdevMountSdmc`; `tools/build_android.py` contains `def override_source(`; (c) `docs/adr/README.md` links `0004-switch-m3-host-runtime-facts.md`.
- [ ] **Step 2: Run** it. Expected: FAIL (ADR missing).
- [ ] **Step 3: Implement** the ADR from the spec's recon table (same marks, no new claims) and the index entry. Add a "Unverified before M3 is reached" table: findings 13 (Tasks 3, 5), 17 (Task 6), 18 (Task 3), 20 and 21 (Task 15), 5 (Tasks 6-10).
- [ ] **Step 4: Run** the check, expect PASS. Run `python3 tools/check_switch_docs.py`, expect `switch docs OK`.
- [ ] **Step 5: Commit** "Record Switch M3 host runtime facts".

### Task 2: Runner mounts an owner sdmc directory read-only

**Files:**
- Modify: `tools/run_switch_emulator.py`, `tools/check_switch_emulator.py`

**Interfaces:**
- Produces: `SDMC_REQUIRED = ("EP9/TSBin/Sims2EP9.exe", "EP9/TSBin/ijl15.dll")`; `validate_sdmc(directory: Path, repo_root: Path) -> None` raises `ValueError` if `directory` is not a directory, if any required path is not a regular file or is a symlink (`Path.is_symlink()` and `Path.is_file()` only; no file is opened; a symlink would dangle inside the container, hard links are fine), or if `directory` is inside `repo_root` and `git check-ignore -q` says it is not ignored. `emulator_script(with_sdmc: bool) -> str`; with sdmc it adds, before Ryujinx starts, `mkdir -p /tmp/ryu/sdcard/switch/sims2/userdata /tmp/ryu/sdcard/switch/sims2/images; ln -s /sdmc-game /tmp/ryu/sdcard/switch/sims2/game`. `docker_command(context, image, name, nro, keys, sdmc=None)` adds `-v <sdmc>:/sdmc-game:ro` (a neutral path: mounting inside `--root-data-dir` would create root-owned parents the non-root Ryujinx cannot write). CLI flag `--sdmc DIR` (optional). Without `--sdmc` the command and script are byte-identical to today's.
- Owner workflow (documented in the runner docstring and ADR 0004, not automated): create a private directory outside git (for example under the git-ignored `tmp/`) with `EP9/TSBin/` and hard-link `original/Sims2EP9.exe` and `original/ijl15.dll` into it (`ln`, no copy). TSData is not needed in M3.

- [ ] **Step 1: Write failing tests** in `tools/check_switch_emulator.py` using a temporary directory with empty placeholder files (no game content): valid layout passes; missing directory, missing `ijl15.dll`, a directory named `Sims2EP9.exe`, and a symlinked `Sims2EP9.exe` each raise `ValueError`; a directory inside the repo that is not git-ignored raises; `docker_command(..., sdmc=path)` contains exactly one `-v` argument ending in `:/sdmc-game:ro`; `docker_command` without sdmc equals the current list; `emulator_script(True)` contains the `ln -s /sdmc-game` line and `emulator_script(False)` equals the current `EMULATOR_SCRIPT`; a source scan of `tools/run_switch_emulator.py` finds exactly one `open(` call (the log file) and no `read_bytes`/`read_text`.
- [ ] **Step 2: Run** `python3 tools/check_switch_emulator.py`. Expected: FAIL (`validate_sdmc`, `emulator_script` missing).
- [ ] **Step 3: Implement** the flag, validation (called from `main` before `run`), mount and script. Keep each function under 15 lines.
- [ ] **Step 4: Run** the check, expect PASS; existing `validate_inputs`, soak and heartbeat tests still pass. Run `python3 tools/check_switch_all.py`.
- [ ] **Step 5: Commit** "Add read-only --sdmc mount to the Switch emulator runner".

### Task 3: M3 probe NRO: SD card visibility and the code-memory handle limit

**Files:**
- Create: `switch/probe_m3/src/probe_m3.c`, `switch/probe_m3/src/probe_m3_format.h`, `switch/probe_m3/src/probe_m3_format.c`, `android/tools/probe_m3_format_check.c`, `tools/check_switch_m3_probe.py`
- Modify: `docs/adr/0004-switch-m3-host-runtime-facts.md` ("Probe results (EMULATOR-ONLY)")

**Interfaces:**
- Produces: `size_t probe3_format_value(char *buffer, size_t capacity, const char *key, int64_t value);` writes `PROBE3 <key>=<value>` (decimal, negative allowed); returns characters written, 0 on NULL key, NULL buffer or too small capacity, never overflows.
- Produces probe output lines (`svcOutputDebugString` and `printf`): `PROBE3 sdmc_exe_size=<bytes or -errno>`, `PROBE3 sdmc_dll_size=<bytes or -errno>` (via `stat` on `sdmc:/switch/sims2/game/EP9/TSBin/...`; contents are never read), `PROBE3 userdata_writable=<0|1>` (create, write 1 byte to, and delete `sdmc:/switch/sims2/userdata/.probe`), `PROBE3 code_memory_handles=<n>` and `PROBE3 code_memory_first_fail=<rc>` (create up to 8192 one-page code-memory objects, each over a distinct page of a 32 MiB page-aligned buffer, `svcCreateCodeMemory` only, no mapping; close every handle afterwards), `PROBE3 chunk_map=<rc>` (one 2 MiB code-memory object over a 2 MiB-aligned source, `MapOwner(Perm_Rw)` at a 2 MiB-aligned address found with `virtmemFindAslr`, write and read back one byte per page, `UnmapOwner`, close; 0 only if every step succeeded), `PROBE3 done`, then `SIMS2_SWITCH_BOOT_OK`. Task 5's design depends on `chunk_map=0`.

- [ ] **Step 1: Write failing tests**: `android/tools/probe_m3_format_check.c` checks `PROBE3 sdmc_exe_size=18662744`, a negative value `PROBE3 sdmc_dll_size=-2`, too-small capacity returns 0 without writing past the buffer (guard byte), NULL key returns 0. `tools/check_switch_m3_probe.py` compiles and runs it with host `cc`, and asserts `probe_m3.c` contains each key above, contains no `fopen`/`open(` on the `game` path (stat only), closes handles in a loop, and contains `chunk_map`. Expected: FAIL (files missing).
- [ ] **Step 2: Run** `python3 tools/check_switch_m3_probe.py`. Expected: FAIL.
- [ ] **Step 3: Implement** the formatter and the probe. Build: `python3 tools/build_switch.py --source probe_m3/src --target sims2_probe_m3 --output /tmp/switch-m3-probe`; two builds give the same SHA-256.
- [ ] **Step 4: Run** the check, expect PASS. Commit "Add M3 probe NRO for SD card visibility and code-memory handles".
- [ ] **Step 5 (emulator, EMULATOR-ONLY)**: `python3 tools/run_switch_emulator.py --nro /tmp/switch-m3-probe/sims2_probe_m3.nro --keys <KEYS_DIR> --sdmc <PRIVATE_SDMC_DIR> --timeout 180 --marker SIMS2_SWITCH_BOOT_OK --log /tmp/switch-m3-probe/emu.log`. Read only the `PROBE3` lines. Record them in ADR 0004 under "Probe results (EMULATOR-ONLY)", including whether `sdmc_exe_size` equals 18662744 (finding 18), the handle count (finding 13, emulator only) and `chunk_map`. If `chunk_map` is not 0, stop before Task 5 and re-plan the backing (record it as a NO-GO input). If keys or the sdmc directory are not supplied, record `NOT RUN` and stop this step. Commit "Record M3 probe results (EMULATOR-ONLY)".

### Task 4: Backend re-commit keeps contents, and private file mapping

**Files:**
- Modify: `switch/platform/page_pool.h`, `switch/platform/page_pool.c`, `switch/platform/guest_mem_switch.c`, `android/tools/page_pool_check.c`, `android/tools/guest_mem_switch_check.c`

**Interfaces:**
- Produces: `int page_pool_is_mapped(const page_pool *pool, uint64_t virtual_page);` returns 1 or 0 (0 for NULL pool).
- Changes `guest_mem_commit` to the header's contract as `memory.c` uses it (finding 12): pages already committed keep their contents and cause no port call; only newly committed pages are mapped and zero-filled. `GUEST_MEM_NONE`, `GUEST_MEM_R` and `GUEST_MEM_RW` are accepted; Horizon pages stay read-write (no fault handler, no hardware protection; recorded in ADR 0004 as a backend decision). `GUEST_MEM_RX`/`GUEST_MEM_RWX` stay `ENOTSUP` (`memory.c` never passes them: `host_prot` maps execute to read).
- Changes `guest_mem_map_file(addr, size, fd, offset, prot, shared)`: `shared != 0` returns -1 with `EINVAL`; otherwise commit the range, `pread` the file into it from `offset`, leave the tail past end-of-file zero; on a read error decommit the range and return -1 with the `pread` errno.

- [ ] **Step 1: Write failing tests**: `page_pool_check.c`: `page_pool_is_mapped` is 1 inside a mapped run, 0 outside, 0 after unmap, 0 for NULL. `guest_mem_switch_check.c` (fake port with a map counter): commit 4 pages, write `0xAB`, commit the same range with `GUEST_MEM_R`: map count unchanged and bytes still `0xAB`; commit `[0, 8)` pages while `[2, 4)` is committed and holds `0xCD`: exactly 6 new maps, `[2, 4)` still `0xCD`, the rest zero; mid-run port failure on the 3rd new page rolls back only the pages mapped by this call; `map_file` with a 5000-byte temporary file into 2 pages: first 5000 bytes equal the file, the remaining 3192 bytes are zero; `fd = -1` returns -1 with `EBADF` and the range is decommitted; `shared = 1` returns `EINVAL`. Expected: FAIL.
- [ ] **Step 2: Run** `python3 tools/check_page_pool.py` and `python3 tools/check_guest_mem_switch.py`. Expected: FAIL.
- [ ] **Step 3: Implement**: split the commit range into runs of not-yet-mapped pages; book and map each run; roll back only this call's runs on failure. Keep functions under 15 lines.
- [ ] **Step 4: Run** both checks and `python3 tools/check_switch_m2_selftest.py`, expect PASS.
- [ ] **Step 5: Commit** "Keep contents on re-commit and copy private file views in the Switch guest_mem backend".

### Task 5: 2 MiB code-memory chunks under a handle budget

**Files:**
- Create: `switch/platform/backing_config.h`
- Modify: `switch/platform/svc_port.h` (comment: `map_pages`/`unmap_pages` now receive whole chunks), `switch/platform/svc_port_libnx.c` (one code-memory object per `map_pages` call, any page-aligned size; base aligned to `SWITCH_CHUNK_BYTES` in `virtmemFindAslr`), `switch/platform/guest_mem_switch.c`, `android/tools/guest_mem_switch_check.c`, `android/tools/window_selftest_check.c` (port call expectations only), `docs/adr/0004-switch-m3-host-runtime-facts.md` ("Contract conformance")

**Interfaces:**
- Produces, `backing_config.h`: `#define SWITCH_CHUNK_BYTES (2u << 20)`, `#define SWITCH_BACKING_POOL_BYTES (768ull << 20)`, `#define SWITCH_HANDLE_BUDGET 512u`.
- Backend behaviour: the page pool is created with `SWITCH_CHUNK_BYTES` pages (chunk granularity); a per-page committed bitmap (`struct page_bitmap`, first-class collection) tracks guest pages. Commit of a page in an unmapped chunk maps the whole chunk with one `map_pages(chunk_base, SWITCH_CHUNK_BYTES)` call; newly committed pages are zero-filled; already committed pages keep contents (Task 4). Decommit clears bits; when a chunk has no committed page left, it is unmapped (`unmap_pages`, handle closed) and its memory returns to the host. Reset zero-fills the range; a chunk that becomes fully reset is unmapped and remapped (memory returned); a partially reset chunk keeps its memory (the written deviation). More than `SWITCH_HANDLE_BUDGET` live chunks returns -1 with `ENOMEM` and logs `SVC_FAIL handle budget`. `guest_mem_reserve` rejects a base not aligned to `SWITCH_CHUNK_BYTES` with `EINVAL`. `guest_mem_switch_bind(port, backing_pages)` keeps its signature and rounds the 4 KiB page count up to whole chunks.

- [ ] **Step 1: Write failing tests** (fake port counting live handles): commit 4,556 pages (the `Sims2EP9.exe` image size) at a chunk-aligned guest address: at most 10 `map_pages` calls, live handles at most 10, all bytes zero; commit then decommit one page of a chunk that holds other committed pages: no `unmap_pages`, and after recommit the page reads zero; decommit the last committed page of a chunk: exactly one `unmap_pages(chunk_base, SWITCH_CHUNK_BYTES)`; commit past the pool size: -1 with `ENOMEM`, live handles unchanged; a fake budget of 2 chunks and a commit spanning 3 chunks: -1 with `ENOMEM`, the log contains `SVC_FAIL handle budget`, and no chunk from this call stays mapped; reset of a full chunk: one unmap then one map, contents zero; reset of a half chunk: zero, no port call; reserve at an unaligned base: `EINVAL`. Update `window_selftest_check.c` call-log expectations to chunk calls; its output assertions (`WINDOW_OK` last and only on success, `WINDOW_FAIL <stage>` otherwise) do not change. Expected: FAIL.
- [ ] **Step 2: Run** `python3 tools/check_guest_mem_switch.py` and `python3 tools/check_switch_m2_selftest.py`. Expected: FAIL.
- [ ] **Step 3: Implement** the backend and the libnx port change (`map_pages` creates one code-memory object over the pool chunk and maps it with `CodeMapOperation_MapOwner`, `Perm_Rw`). Run `python3 tools/check_switch_m2_compile.py` (devkitA64 `-Werror`). Record in ADR 0004 "Contract conformance": reset returns memory only for whole chunks; this deviates from `guest_mem.h` ("return their memory to the host") and is **PENDING OWNER** approval before M3 is declared reached.
- [ ] **Step 4: Run** the checks, expect PASS. Rebuild the M2 self-test NRO (`python3 tools/build_switch.py --output /tmp/switch-m3-selftest`) and, if keys are available, run it once with `--marker SIMS2_SWITCH_WINDOW_OK --timeout 120` (EMULATOR-ONLY); record the exit code in ADR 0004, or `NOT RUN`.
- [ ] **Step 5: Commit** "Back the Switch guest window with 2 MiB code-memory chunks under a handle budget".

### Task 6: Runtime compile sweep and baseline snapshot

**Files:**
- Create: `tools/build_switch_runtime.py`, `tools/check_switch_m3_sweep.py`, `switch/m3_compile_sweep.json`
- Modify: `docs/adr/0004-switch-m3-host-runtime-facts.md` ("Compile sweep")

**Interfaces:**
- Produces: `python3 tools/build_switch_runtime.py [--compile-only] [--report PATH] [--require-clean] [--jobs J] [--link]` (`--link` arrives in Task 14). It imports `build_android as B` like `build_desktop.py`, sets `B.OUT = <worktree>/build/switch`, and selects sources with pure helpers: `runtime_sources() -> list[Path]` = `B.host_sources()` minus `{android_main.c, perf_hint.c, guest_mem_posix.c}` (Castaway stays excluded because the Castaway report is absent), plus `android/render/*.c` minus `{s2r_vulkan.c, s2r_vkdriver.c}`, plus `B.MOJO_SOURCES` under `reference/mojoshader`, plus `switch/compat/*.c` and `switch/runtime/*.c` when present. `host_flags() -> list[str]`: `-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -D__SWITCH__ -DVOID_GUEST_BASE_RUNTIME -O2 -std=gnu11 -Wall -Wno-unused-function -Wno-unused-variable -DRECOMP_TRACE -D_setjmp=setjmp -D_longjmp=longjmp -fno-strict-aliasing -fwrapv -fvisibility=hidden -ffp-contract=off -fno-math-errno -ffunction-sections -Iswitch/compat/include -Iandroid/runtime -Iandroid/host -I/opt/devkitpro/libnx/include -isystem /opt/devkitpro/portlibs/switch/include`; render files add `-Iandroid/render -Ireference/mojoshader -Ibuild/switch/gen`; MojoShader files take only the `-D` flags of `B.MOJO_FLAGS` plus `-w -Ireference/mojoshader`. `B.render_builtins()` writes `build/switch/gen/s2r_builtins.inc` before the render compile. Object cache keyed like `build_switch_generated.py`; objects in `build/switch/runtime/obj`. `--report` writes `{"<repo-relative path>": "pass" | "fail: <first error line>"}`.
- Produces: `switch/m3_compile_sweep.json`, the committed snapshot of pass/fail per file (the first-error text is informational; the check compares only the pass/fail map). `--require-clean` fails on any `fail`.
- MojoShader patch: before compiling, compare the SHA-256 of `reference/mojoshader/profiles/mojoshader_profile_glsl.c` with `dependencies.json` `patched_files`; if it differs, run the repo's `prepare_dependencies.prepare("mojoshader", "dlmalloc")` (it changes only the submodule working tree; never commit a submodule pointer change) and record that in ADR 0004 (finding 17).

- [ ] **Step 1: Write failing tests** `tools/check_switch_m3_sweep.py`: host unit tests for `runtime_sources()` (contains `android/host/core.c`, `android/render/s2r_gles.c`, `reference/mojoshader/mojoshader.c`; excludes the six excluded files) and `host_flags()` (contains every flag above, `-Iswitch/compat/include` before `-Iandroid/host`); then the docker sweep compares the observed pass/fail map with `switch/m3_compile_sweep.json`, failing on any difference or a missing snapshot. If docker is unusable, the docker part prints `SKIPPED <reason>` (as the M2 link check does) so `check_switch_all.py` reports it as skipped, never as passed. Expected: FAIL (tool and snapshot missing).
- [ ] **Step 2: Run** `python3 tools/check_switch_m3_sweep.py`. Expected: FAIL.
- [ ] **Step 3: Implement** the tool; run `python3 tools/build_switch_runtime.py --compile-only --report build/switch/runtime/sweep.json`, then write the snapshot from the observed map. Record in ADR 0004: file count, pass and fail counts, and, for each file the recon did not cover (spec finding 5), its result (VERIFIED-MEASURED).
- [ ] **Step 4: Run** the check, expect PASS (snapshot equals observation; failures are expected at this point and listed).
- [ ] **Step 5: Commit** "Add Switch runtime compile sweep with a baseline snapshot".

### Task 7: Compat shims for memory mappings and vectored I/O

**Files:**
- Create: `switch/compat/include/sys/mman.h`, `switch/compat/include/sys/uio.h`, `switch/compat/compat_mman.c`, `switch/compat/compat_uio.c`, `android/tools/compat_mman_check.c`, `tools/check_switch_compat_mman.py`
- Modify: `switch/m3_compile_sweep.json`

**Interfaces:**
- Produces, `sys/mman.h`: `PROT_*`, `MAP_*` (`MAP_SHARED`, `MAP_PRIVATE`, `MAP_ANONYMOUS`, `MAP_ANON`, `MAP_FIXED`, `MAP_NORESERVE`, `MAP_FAILED`), `MADV_DONTNEED`, `MADV_WILLNEED`, `MADV_SEQUENTIAL`, `MADV_RANDOM`, and `compat_mmap`, `compat_munmap`, `compat_mprotect`, `compat_madvise`, `compat_mincore` with `#define mmap compat_mmap` (and the same for the others) so host tests can include the header without clashing with the host libc. Behaviour: anonymous private mappings are page-aligned zeroed heap blocks; private file mappings are heap blocks filled with `pread` (tail zero); `MAP_SHARED` returns `MAP_FAILED` with `ENOTSUP`; `MAP_FIXED` returns `MAP_FAILED` with `EINVAL` (guest memory never goes through this shim: `memory.c` uses `guest_mem`, Task 4); a fixed-capacity mapping table (1024 entries; full returns `ENOMEM`); `munmap` of an unknown pointer returns -1 with `EINVAL`; `mprotect` returns 0 (no protection on heap blocks; documented); `madvise(MADV_DONTNEED)` zero-fills anonymous blocks; `mincore` reports every page resident. `sys/uio.h`: `struct iovec`, `compat_pwritev`, `compat_preadv` as loops over `pwrite`/`pread` that stop at the first short transfer.

- [ ] **Step 1: Write failing tests** `android/tools/compat_mman_check.c` (host `cc`, `-Iswitch/compat/include` only for this test): 0, 1 and many anonymous mappings are page aligned and zero; a private mapping of a 5000-byte temporary file reads its bytes and a zero tail; `MAP_SHARED` fails with `ENOTSUP`; `MAP_FIXED` fails with `EINVAL`; the 1025th live mapping fails with `ENOMEM`; `munmap` of a stack pointer fails with `EINVAL` and of a live mapping returns 0; `madvise(MADV_DONTNEED)` zeroes; `mincore` fills 1s; `pwritev` of three segments to a temporary file writes them in order and returns the total; a short write stops the loop. `tools/check_switch_compat_mman.py` compiles and runs it. Then update `switch/m3_compile_sweep.json` to expect `pass` for the files whose only recon blocker was `sys/mman.h`, `sys/uio.h` or `mincore` (`readcache.c` keeps its affinity blocker until Task 8): `zip_files.c`, `android/launcher/native/zipmount.c`. Expected: FAIL on both. In Step 3, after the shims exist, set the snapshot to the observed map (a file that flips to pass without being listed here is recorded, not a failure).
- [ ] **Step 2: Run** `python3 tools/check_switch_compat_mman.py` and `python3 tools/check_switch_m3_sweep.py`. Expected: FAIL.
- [ ] **Step 3: Implement** the headers and shims, then set the snapshot to the observed map. If a listed file still fails for another reason, note it in ADR 0004 (do not hide it).
- [ ] **Step 4: Run** both checks, expect PASS.
- [ ] **Step 5: Commit** "Add Switch compat shims for mmap and vectored I/O".

### Task 8: Compat shims for process, thread, time and Android properties

**Files:**
- Create: `switch/compat/include/dlfcn.h`, `switch/compat/include/sys/syscall.h`, `switch/compat/include/sys/prctl.h`, `switch/compat/include/sys/system_properties.h`, `switch/compat/include/android/native_window.h`, `switch/compat/include/sched.h`, `switch/compat/include/time.h`, `switch/compat/include/unistd.h`, `switch/compat/include/fnmatch.h`, `switch/compat/include/pthread.h`, `switch/compat/include/sys/resource.h` (each wrapper uses `#include_next`), `switch/compat/compat_process.c` (portable), `switch/compat/compat_nx.c` (the only compat file that includes libnx), `android/tools/compat_process_check.c`, `tools/check_switch_compat_process.py`
- Modify: `switch/m3_compile_sweep.json`

**Interfaces:**
- Produces: `dlopen` returns NULL and `dlerror()` returns `"dlopen unavailable on Switch"`; `dlsym` returns NULL; `dladdr` returns 0; `RTLD_*` and `Dl_info`. `syscall(long number, ...)` supports `SYS_getrandom` (calls `compat_random_fill`) and `SYS_gettid`; other numbers return -1 with `ENOSYS`. `pid_t gettid(void)` returns a stable per-thread id from an atomic counter. `cpu_set_t`, `CPU_SETSIZE`, `CPU_ZERO/SET/CLR/ISSET/COUNT`, `sched_getaffinity` (cores 0-2) and `sched_setaffinity` (calls `compat_set_core_mask`; other cores `EINVAL`). `clock_nanosleep(clock, flags, request, remain)` converts `TIMER_ABSTIME` deadlines to a relative sleep through `compat_sleep_ns`. `CLOCK_THREAD_CPUTIME_ID` and `CLOCK_PROCESS_CPUTIME_ID` are defined as `CLOCK_MONOTONIC` (documented: wall time, not CPU time). `pthread_getattr_np` fills stack address and size from `compat_thread_stack`; `pthread_setname_np` returns 0 (no thread names on Horizon). `getpriority`/`setpriority` return 0. `__system_property_get` empties the buffer and returns 0. `ANativeWindow` is an opaque type; `ANativeWindow_acquire/release/getWidth/getHeight` are inert stubs (the M3 renderer never gets a window). `timegm(struct tm *)` (days-from-civil, no time zone). `long switch_utc_offset_seconds(time_t t)` returns 0 (Horizon newlib has no zone data; recorded as a decision). `FNM_CASEFOLD` defined and handled by a `compat_fnmatch` that lowercases both strings before calling newlib's `fnmatch`. `UTIME_OMIT`/`UTIME_NOW` defined. `sysconf(_SC_PAGESIZE)` must return 4096 (`void_guest_reserve` refuses -1); if newlib/libnx does not, the `unistd.h` wrapper routes it to `compat_sysconf`. libnx seams in `compat_nx.c`: `compat_random_fill` (`randomGet`), `compat_sleep_ns` (`svcSleepThread`), `compat_set_core_mask` (`svcSetThreadCoreMask`), `compat_thread_stack` (`threadGetSelf()->stack_mem`/`stack_sz`); host tests supply fakes.

- [ ] **Step 1: Write failing tests** `android/tools/compat_process_check.c` (host `cc`, fake seams): `timegm` for 1970-01-01 is 0, for 2000-02-29 12:00:00 is 951825600, for 2038-01-19 03:14:08 is 2147483648; `switch_utc_offset_seconds` is 0; `CPU_SET(1)` then `CPU_ISSET(1)` and `CPU_COUNT == 1`; `sched_setaffinity` with core 3 fails with `EINVAL`; `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, now + 5 ms)` asks the fake for about 5,000,000 ns, and a past deadline sleeps 0; two threads get different `gettid` values and one thread gets the same value twice; `syscall(SYS_getrandom, buf, 16, 0)` returns 16 through the fake; an unknown syscall gives `ENOSYS`; `sysconf(_SC_PAGESIZE)` through the wrapper is 4096; `dlopen` is NULL with the documented `dlerror`; `__system_property_get` returns 0 with an empty string; `compat_fnmatch("*.PACKAGE", "a.package", FNM_CASEFOLD)` matches. `tools/check_switch_compat_process.py` compiles and runs it, and checks that only `compat_nx.c` includes `switch.h`. Update `switch/m3_compile_sweep.json` to expect `pass` for files whose recon blockers are all covered by these shims: `system.c`, `readcache.c`, `sims2_extender.c`, `d3d9_device.c`, `d3d9_thread.c`, `d3d9_gl.c`, `d3d9_texcache.c`, `s2r_draw.c`, `s2r_gles.c`, `s2r_shaderlib.c`. Expected: FAIL.
- [ ] **Step 2: Run** both checks. Expected: FAIL.
- [ ] **Step 3: Implement** the headers and shims, then set the snapshot to the observed map; note in ADR 0004 any listed file that still fails and why.
- [ ] **Step 4: Run** both checks, expect PASS.
- [ ] **Step 5: Commit** "Add Switch compat shims for process, thread, time and property APIs".

### Task 9: Guarded edits in core, threads and main, with the identity check

**Files:**
- Create: `tools/check_switch_m3_identity.py`
- Modify: `android/host/core.c`, `android/host/threads.c`, `android/host/main.c`, `switch/m3_compile_sweep.json`

**Interfaces:**
- Produces: `python3 tools/check_switch_m3_identity.py [--base REV]` (default base `git merge-base HEAD main`). For each `android/**/*.c` file changed since the base it preprocesses the base and HEAD versions with host `cc -E -P -DVOID_DESKTOP_TEST -D_GNU_SOURCE -Itools/desktop/include -Iandroid/runtime -Iandroid/host -Iandroid/render -Ireference/mojoshader`, and fails on any difference. Headers this host lacks are supplied as empty stub files from one fixed temporary directory, used identically for the base and HEAD sides (the comparison is relative, so a guard change still shows); the tool prints the stubbed header names. VERIFIED-MEASURED this session: with those flags, `core.c`, `threads.c`, `main.c`, `files.c`, `audio.c`, `kernel32.c`, `sims2_shims.c`, `pe.c` and `s2r_gles.c` preprocess on this host; `s2r_core.c` fails only on `jni.h`, which the stub covers. A file that still cannot be preprocessed is reported `SKIPPED` and makes the check exit non-zero (a skip is never a pass here). It always prints `Android NDK identity: NOT RUN (no NDK on this host)`. Pure helpers: `changed_android_files(base) -> list[str]`, `normalise(text) -> str` (drops blank lines and line markers).
- Guarded edits (all inside `#if VOID_PLATFORM_IS_SWITCH` / `#if !VOID_PLATFORM_IS_SWITCH`):
  - `core.c`: `g_mem_base` is assigned at runtime on Switch (static initializer kept off Switch); `log_va` calls `switch_log_line(line)`; the signal fault handler and `sigaltstack` are compiled out and `void_install_fault_handlers` calls `switch_install_exception_hook()`; the `dladdr` block is compiled out; `void_lift_trap` calls `switch_milestone_stop("trap", <va and reason>)` before trapping; the host thunk dispatch calls `switch_milestone_import(<thunk name>)`. The Switch functions are declared in `switch/runtime/switch_hooks.h` and defined in Task 12; until then the sweep compiles against the header only.
  - `threads.c`: the `ucontext` crash handler and the `SIGRTMIN` hold-sample profiler are compiled out (the profiler's query returns "unavailable"); everything else uses the Task 8 shims.
  - `main.c`: `main()` is compiled out on Switch; `void_game_main` calls `switch_milestone_stage("<name>")` before each step (names in the spec) and `switch_milestone_entry(entry)` immediately before `void_call_guest(entry, 0, NULL, 1)`; a failed step calls `switch_milestone_stop("host-stage-failed", "<name>")` before its existing `return`.

- [ ] **Step 1: Write failing tests**: `tools/check_switch_m3_identity.py` unit tests with fixture texts (two texts that differ only in line markers and blank lines are equal; a changed token is unequal; an unpreprocessable fixture yields `SKIPPED` and a non-zero exit). Update `switch/m3_compile_sweep.json` to expect `pass` for `core.c`, `threads.c` and `main.c` (in Step 3, set the snapshot to the observed map). Add to `tools/check_switch_m3_sweep.py` a source assertion that `main.c` calls `switch_milestone_entry(entry)` on the line before `void_call_guest(entry`. Expected: FAIL (the sweep still fails these files; the identity tool is missing).
- [ ] **Step 2: Run** `python3 tools/check_switch_m3_identity.py` and `python3 tools/check_switch_m3_sweep.py`. Expected: FAIL.
- [ ] **Step 3: Implement** the identity tool, `switch/runtime/switch_hooks.h`, and the guarded edits. Run `python3 tools/check_platform_guards.py` (raw-guard scan must still pass).
- [ ] **Step 4: Run** both checks, expect PASS: identity shows no difference for the three files and no SKIPPED; the sweep shows them passing.
- [ ] **Step 5: Commit** "Guard Switch-only paths in core, threads and main, with a desktop identity check".

### Task 10: Guarded edits in the remaining host and render files; clean sweep

**Files:**
- Modify: `android/host/kernel32.c`, `android/host/sims2_shims.c`, `android/host/files.c`, `android/host/audio.c`, `android/render/s2r_core.c`, `android/render/s2r_gles.c` (only if the Task 8 shims do not already make it compile), plus any file the Task 6 snapshot still lists as failing; `switch/m3_compile_sweep.json`, `tools/check_switch_m3_sweep.py`, `docs/adr/0004-switch-m3-host-runtime-facts.md`

**Interfaces:**
- Guarded edits: `kernel32.c`, `sims2_shims.c`: `tm_gmtoff`/`tm_zone` read through `switch_utc_offset_seconds(t)` and the constant `"UTC"` on Switch. `files.c`: JNI exports compiled out on Switch; `statvfs` free-space query returns a large constant on Switch (documented); `UTIME_OMIT` and `FNM_CASEFOLD` come from compat; the guest-facing CreateFile shim path (`create_file` in `files.c`, about line 1137) calls `switch_milestone_stop("first-file-open", <guest path>)` after a successful open (Switch only). Host-internal reads (`s2_read_file` in `zip_files.c`, used by `pe.c` for the images; log, registry and settings files) are not hooked, and the milestone module ignores `first-file-open` until `switch_milestone_entry` has fired (Task 12). `audio.c`: the `dlfcn.h` include and the `dlsym(RTLD_DEFAULT, ...)` path are guarded; Switch uses plain `sem_timedwait`. `s2r_core.c`: JNI exports compiled out on Switch; the renderer mode is GLES.
- After this task `python3 tools/build_switch_runtime.py --compile-only --require-clean` passes, and `tools/check_switch_m3_sweep.py` requires every entry of the snapshot to be `pass`.

- [ ] **Step 1: Write failing tests**: set every entry of `switch/m3_compile_sweep.json` to `pass`, and make `tools/check_switch_m3_sweep.py` assert that the snapshot holds no `fail` entry. Expected: FAIL (files still fail).
- [ ] **Step 2: Run** `python3 tools/check_switch_m3_sweep.py`. Expected: FAIL, listing the remaining files.
- [ ] **Step 3: Implement** the guarded edits, one file at a time, re-running the sweep after each. A failure that needs a generated-code edit or a change outside the allowed guard rule stops the task and is recorded in ADR 0004 as a NO-GO input.
- [ ] **Step 4: Run** `python3 tools/check_switch_m3_sweep.py`, `python3 tools/check_switch_m3_identity.py` (no difference, no SKIPPED, NDK NOT RUN line present) and `python3 tools/check_platform_guards.py`, expect PASS. Record in ADR 0004 "Compile sweep": final file count, every guarded edit by file and line range, and the identity result (VERIFIED-MEASURED, desktop stand-in only).
- [ ] **Step 5: Commit** "Compile every Switch runtime source with devkitA64".

### Task 11: Generated objects from Android's patched sources

**Files:**
- Modify: `tools/build_switch_generated.py`, `tools/check_switch_m2_generated.py` (new unit tests only), `docs/adr/0004-switch-m3-host-runtime-facts.md` ("Generated build")
- Create: `tools/check_switch_m3_generated.py`

**Interfaces:**
- Produces: `--variant raw|patched` (default `raw`, so M2 behaviour and the M2 cache in `build/switch/gen` are unchanged). `patched` writes objects to `build/switch/gen-patched/obj` with its own cache. Pure helper `patched_sources(builder, main_root: Path, out_dir: Path) -> list[tuple[Path, Path, list[str]]]` returning `(origin, source_to_compile, extra_flags)`: inside a context manager `main_checkout_root(builder, main_root)` it sets `builder.ROOT = main_root`, `builder.GENERATED = main_root / "generated"`, `builder.OUT = out_dir` (the worktree's `build/switch`), calls `builder.generated_sources()` and `builder.override_source(origin, local_xmm=True)` for each, appends `builder.resource_enumeration_source(local_xmm=True)` (with no extra flags), and restores the globals on exit. The returned `-Igenerated/<module>` flags resolve against `/src/generated` in docker. `outline_staged` is not called (spec: optimisation only; the full link in Task 14 is the check). The extra `-Iandroid/host` flag some patches need resolves against the worktree at `/src`.
- The patched sources live only under the worktree's `build/switch/patched` (git-ignored); the main checkout is only read.

- [ ] **Step 1: Write failing tests**: `tools/check_switch_m3_generated.py`: (a) host unit test of `patched_sources` with a fake builder object (records the `ROOT` it saw during `override_source`, returns a patched path for one origin and the origin for another): the fake saw `main_root`, the result keeps order, the native enum source is appended, and the builder's globals are restored after the call, also when `override_source` raises; (b) docker: find the generated file that defines `void sub_A08264A0(void) {`, compile its patched source with `--variant patched`, and assert `aarch64-none-elf-nm` shows `sub_A08264A0_lifted` defined (`T`) and no definition of `sub_A08264A0`; (c) `git status --short` shows nothing under `generated/` or `build/`. The docker part prints `SKIPPED <reason>` when docker or the main checkout's `generated/` is unusable, and never starts the full build itself. Expected: FAIL (`--variant` missing).
- [ ] **Step 2: Run** it. Expected: FAIL.
- [ ] **Step 3: Implement** the variant. Then run the full patched build once: `python3 tools/build_switch_generated.py --all --variant patched --jobs 16` (about 13 minutes, about 7.6 GB RAM; reduce `--jobs` if MemAvailable is low). If GCC rejects a patched file (for example `localize_registers` or `msvc_jumps` output), record the first error in ADR 0004 and stop: that is a NO-GO input, not a patch site.
- [ ] **Step 4: Run** the check, expect PASS. Record in ADR 0004 "Generated build" (VERIFIED-MEASURED): command, wall time, peak RSS, object count and total size, the number of patched files, and the native-override evidence.
- [ ] **Step 5: Commit** "Build Switch generated objects from Android's patched sources".

### Task 12: Switch runtime glue: log sink, milestones and platform stubs

**Files:**
- Create: `switch/runtime/switch_milestone.h`, `switch/runtime/switch_milestone.c`, `switch/runtime/switch_platform.c`, `switch/runtime/switch_exception.c`, `android/tools/switch_milestone_check.c`, `tools/check_switch_m3_milestones.py`
- Modify: `switch/runtime/switch_hooks.h` (if a signature needs finishing), `switch/m3_compile_sweep.json` (new files `pass`)

**Interfaces:**
- Produces:
  ```c
  struct milestone_sink { void (*emit_line)(const char *line); };
  void switch_milestone_bind(const struct milestone_sink *sink);
  size_t switch_milestone_format(char *buffer, size_t capacity, const char *tag,
                                 const char *first, const char *second); /* "<tag> <first>[ <second>]", 0 on overflow */
  void switch_milestone_stage(const char *name);          /* SIMS2_SWITCH_HOST_STAGE <name> */
  void switch_milestone_entry(uint32_t va);               /* SIMS2_SWITCH_GUEST_ENTRY 0x%08X */
  void switch_milestone_import(const char *key);          /* SIMS2_SWITCH_IMPORT <key>, first 64 distinct keys */
  int  switch_milestone_stop(const char *reason, const char *detail); /* SIMS2_SWITCH_STOP ..., 1 first call, 0 later;
                                                             "first-file-open" before entry returns 0 and prints nothing */
  int  switch_milestone_stopped(void);
  void switch_log_line(const char *line);                 /* SIMS2_LOG <line>: 500 lines before entry, then 2000 more after entry; also matches
                                                             "[void] unimplemented import <key>" -> stop("unimplemented-import", key)
                                                             and "[void] mapped <name> at <base> size <size>" -> SIMS2_SWITCH_MODULE */
  ```
  The module is thread-safe (one libnx `Mutex`, or a pthread mutex on the host test). On device the sink is `svcOutputDebugString` plus `printf`.
- Produces, `switch_platform.c`: `const s2r_backend s2r_vulkan_backend` whose `init` fails with `s2r_fail_note("Vulkan is not built for Switch")`, the other Vulkan selectors as in `tools/desktop/platform.c`; `void_android_window_acquire` returns NULL; `void_perf_hint_*` no-ops; an audio sink stub thread that drains the FIFO silently through `audio.c`'s consume path; `void_android_game_exited(int code)` calls `switch_milestone_stop("guest-exit", <code>)`. `switch_exception.c`: `switch_install_exception_hook()` and a `__libnx_exception_handler` that emits `SIMS2_SWITCH_STOP trap exception pc=<hex> far=<hex>` (reason `trap`, from the spec's list; best effort; delivery under Ryujinx UNVERIFIED).

- [ ] **Step 1: Write failing tests** `android/tools/switch_milestone_check.c` with a recording sink: stage, entry (`0xA0826B4B` prints `SIMS2_SWITCH_GUEST_ENTRY 0xA0826B4B`), the import trace prints 64 distinct keys then nothing more, a repeated key prints once; the first `stop` returns 1 and prints one line, a second `stop` returns 0 and prints nothing; `stop("first-file-open", ...)` before `entry` returns 0 and prints nothing, and after `entry` returns 1; `switch_log_line("[void] unimplemented import kernel32.dll!Foo called from A0001234")` prints a `SIMS2_LOG` line and `SIMS2_SWITCH_STOP unimplemented-import kernel32.dll!Foo`; the mapped-module line yields `SIMS2_SWITCH_MODULE Sims2EP9.exe A0000000 <size>`; 500 log lines before entry stop the pre-entry `SIMS2_LOG` output but the post-entry budget of 2000 lines is still available; after it no more `SIMS2_LOG` lines appear but a later unimplemented-import still produces the STOP line; `switch_milestone_format` with too small a buffer returns 0 without overflow. `tools/check_switch_m3_milestones.py` compiles and runs it, and asserts `switch_platform.c` defines `void_android_game_exited` and `s2r_vulkan_backend`. Expected: FAIL.
- [ ] **Step 2: Run** `python3 tools/check_switch_m3_milestones.py`. Expected: FAIL.
- [ ] **Step 3: Implement** the three files. Run `python3 tools/check_switch_m3_sweep.py` with the new files expected `pass`.
- [ ] **Step 4: Run** both checks, expect PASS.
- [ ] **Step 5: Commit** "Add Switch runtime log sink, milestones and platform stubs".

### Task 13: M3 NRO entry: bind memory, start the game thread, call the host

**Files:**
- Create: `switch/m3/src/main.c`, `switch/m3/src/m3_boot.h`, `switch/m3/src/m3_boot.c`, `android/tools/m3_boot_check.c`, `tools/check_switch_m3_boot.py`

**Interfaces:**
- Produces:
  ```c
  #define M3_GAME_STACK_BYTES (64u << 20)
  #define M3_GAME_ROOT "sdmc:/switch/sims2/game"
  #define M3_USER_DATA "sdmc:/switch/sims2/userdata"
  #define M3_IMAGES "sdmc:/switch/sims2/images"
  struct m3_boot_deps {
      void (*emit_line)(const char *line);
      int (*bind_memory)(void);                                   /* guest_mem_switch_bind(svc_port_libnx(), pool pages) */
      int (*start_game_thread)(void (*entry)(void *), void *arg, size_t stack_bytes); /* 0 or -errno */
      int (*game_main)(const char *game, const char *data, const char *images, int selftest);
      void (*after_start)(void);                                  /* heartbeat on device; no-op in tests */
  };
  int m3_boot_run(const struct m3_boot_deps *deps);  /* 0, or a negative errno from the failed step */
  void m3_boot_game_entry(void *deps);               /* thread body: game_main, then STOP guest-exit <code> */
  ```
  Order: `SIMS2_SWITCH_BOOT_OK`; `bind_memory` (failure: `SIMS2_SWITCH_STOP host-stage-failed bind`); `start_game_thread(m3_boot_game_entry, deps, M3_GAME_STACK_BYTES)` (failure: `STOP host-stage-failed game-thread`); `after_start`. The thread calls `game_main(M3_GAME_ROOT, M3_USER_DATA, M3_IMAGES, 0)` with `void_command_line` set to the Android form (`"<s2_game_image_path()>" `) and, on return, `switch_milestone_stop("guest-exit", <code>)`. On device `main.c` binds the milestone sink, uses `threadCreate(..., NULL, M3_GAME_STACK_BYTES, 0x2C, -2)` plus `threadStart`, and runs `heartbeat_run` (M2, 1000 ms) on the main thread so a hang is told apart from a stop.

- [ ] **Step 1: Write failing tests** `android/tools/m3_boot_check.c` with fakes recording calls: success path order is `BOOT_OK`, bind, thread start with `stack_bytes == 64 MiB`, `after_start`; running the captured thread body calls `game_main` with the three `sdmc:` paths and `selftest == 0`, then prints `SIMS2_SWITCH_STOP guest-exit 0` (or the returned code); a bind failure prints `STOP host-stage-failed bind` and never starts the thread; a thread-start failure prints `STOP host-stage-failed game-thread` and returns the negative errno; `BOOT_OK` is always the first line. `tools/check_switch_m3_boot.py` compiles and runs it, and asserts `main.c` passes `M3_GAME_STACK_BYTES` to `threadCreate`. Expected: FAIL.
- [ ] **Step 2: Run** `python3 tools/check_switch_m3_boot.py`. Expected: FAIL.
- [ ] **Step 3: Implement** `m3_boot.c` and `main.c`.
- [ ] **Step 4: Run** the check, expect PASS.
- [ ] **Step 5: Commit** "Add the M3 NRO entry that starts the game thread on the host runtime".

### Task 14: Link everything into `sims2_m3.nro` and snapshot undefined symbols

**Files:**
- Modify: `switch/Makefile` (an `M3_LINK=1` branch: `SOURCE_DIR=m3/src`, `TARGET=sims2_m3`, the `switch/platform`, `switch/runtime` and `switch/compat` sources, `EXTRA_OBJECTS` from `build/switch/runtime/obj` and `build/switch/gen-patched/obj`, include paths as in Task 6, `LIBS := -L$(PORTLIBS)/lib -lEGL -lglapi -ldrm_nouveau -lGLESv2 -lz -lm -lnx`; `host_runtime_stubs.c` is never in this branch), `tools/build_switch_runtime.py` (`--link`), `docs/adr/0004-switch-m3-host-runtime-facts.md` ("Link results")
- Create: `tools/check_switch_m3_link.py`, `switch/m3_undefined_symbols.json`

**Interfaces:**
- Produces: `python3 tools/build_switch_runtime.py --link` builds `build/switch/m3/sims2_m3.nro` (needs the Task 10 objects and the Task 11 patched objects; aborts before docker if either set is missing). `python3 tools/check_switch_m3_link.py`: fails if the link reports `multiple definition` or `undefined reference`; runs `aarch64-none-elf-nm -u` on the ELF and fails if any undefined symbol starts with `void_`, `sub_`, `s2_`, `s2r_`, `guest_mem_`, `switch_` or `compat_`, or if the list differs from `switch/m3_undefined_symbols.json` (a reviewed snapshot, not an allowlist); fails if `host_runtime_stubs` appears in the link map; checks that `sub_A08264A0` is defined by the `crt_native` object and `sub_A08264A0_lifted` by a generated object (link map). Pure helpers with fake `nm` output: `forbidden_undefined(symbols) -> list[str]`, `snapshot_diff(observed, snapshot) -> tuple[list, list]`.

- [ ] **Step 1: Write failing check** `tools/check_switch_m3_link.py` with host unit tests for the helpers; the docker part fails while the snapshot is missing, and prints `SKIPPED <reason>` (never building objects itself) when docker or the object sets are absent. Expected: FAIL.
- [ ] **Step 2: Run** it. Expected: FAIL.
- [ ] **Step 3: Implement** the Makefile branch and `--link`; link; write the snapshot from the observed `nm -u` list (only libnx, newlib, libgcc or Mesa symbols are acceptable; each group justified in a `"comment"` field). If a host-runtime symbol is undefined, provide it in `switch/runtime` or `switch/compat` (never by editing generated code), or stop and record it. Record in ADR 0004 "Link results" (VERIFIED-MEASURED): link wall time, ELF `.text`/data/bss, ELF and NRO sizes, the count of AArch64 long-branch veneers (`nm` symbols containing `veneer`), and any relocation overflow (none expected; a `relocation truncated to fit` that `-Wl,--no-relax` or a linker script cannot fix is a NO-GO input).
- [ ] **Step 4: Run** the link check and the M2 regression: `python3 tools/check_switch_all.py` (M2 rows still PASS or SKIPPED with a reason) and `python3 tools/check_switch_nro.py`. Confirm `git status --short` shows no generated file, object or NRO.
- [ ] **Step 5: Commit** "Link the Switch host runtime with the patched generated set into sims2_m3.nro".

### Task 15: Emulator gate: reach the guest entry point (EMULATOR-ONLY)

**Files:**
- Modify: `docs/adr/0004-switch-m3-host-runtime-facts.md` ("Emulator results (EMULATOR-ONLY)"), `tools/check_switch_m3_facts.py`

**Interfaces:**
- Consumes: `tools/run_switch_emulator.py --sdmc` (Task 2), `sims2_m3.nro` (Task 14), the markers of Tasks 12 and 13.
- Produces: an ADR table with exactly three rows (`run1`, `run2`, `run3`, each with a fresh container and so a fresh `--root-data-dir`): runner exit code, NRO SHA-256, `GUEST_ENTRY` value or `NOT REACHED`, the last `HOST_STAGE`, the `STOP` line, and the count of `IMPORT` lines.

- [ ] **Step 1: Write the expected-result check first**: extend `tools/check_switch_m3_facts.py` to require the "Emulator results (EMULATOR-ONLY)" heading and three rows; each row needs an integer exit code 0, a `SIMS2_SWITCH_GUEST_ENTRY 0x<8 hex>` value, and a `SIMS2_SWITCH_STOP <reason> ...` line with a reason from the spec's list; the three STOP lines must be identical. A row with `NOT RUN` (for example `NOT RUN (sdmc not supplied)`), `NOT REACHED`, an empty cell, or a non-zero exit code keeps the check RED. Fixture tests: three complete identical rows pass; one `NOT RUN` row fails; one `NOT REACHED` row fails; differing STOP lines fail.
- [ ] **Step 2: Run** it, expect FAIL (no section).
- [ ] **Step 3: Run** the emulator three times: `python3 tools/run_switch_emulator.py --nro build/switch/m3/sims2_m3.nro --keys <KEYS_DIR> --sdmc <PRIVATE_SDMC_DIR> --timeout 600 --marker SIMS2_SWITCH_STOP --log /tmp/switch-m3-emu/runN.log`. Read only lines containing `SIMS2_` from each log (they may include guest file paths; never keys). Do not read the keys or the sdmc directory.
- [ ] **Step 4: Record** the rows. If `GUEST_ENTRY` is missing, write `NOT REACHED` plus the last `HOST_STAGE` and any `STOP` line; if inputs are missing, write `NOT RUN (<what>)`. If the import trace shows the CRT hand-over (`GetStartupInfoA`, then `GetModuleHandleA` with a NULL name), record a candidate WinMain VA only with that evidence, marked INFERRED; no WinMain marker is added in M3.
- [ ] **Step 5: Run** the facts check; expect PASS only for three real, identical rows. Commit "Record M3 emulator gate results (EMULATOR-ONLY)". A red state is committed and reported as is; the check is never weakened.

### Task 16: Docs, indexes and status

**Files:**
- Modify: `docs/sot/switch.md` (M3 section: status "M3 spike, not playable", architecture of `switch/compat`, `switch/runtime`, `switch/m3`, the chunked backing, the sdmc workflow, new commands, known gaps), `docs/README.md` (confirm the M3 spec and plan links), `docs/adr/README.md` (confirm the 0004 entry), `tools/check_switch_docs.py`

**Interfaces:**
- Consumes: `tools/check_switch_docs.py` (required strings and link resolution).

- [ ] **Step 1: Write failing check**: add to `tools/check_switch_docs.py` that `docs/README.md` links `2026-12-04-switch-m3-host-runtime.md` and `2026-12-04-switch-m3-host-runtime-design.md`, `docs/adr/README.md` links `0004-switch-m3-host-runtime-facts.md`, and `docs/sot/switch.md` contains `M3 spike, not playable`, `--sdmc`, `chunk` and `Android NDK identity: NOT RUN`. Expected: FAIL on the source-of-truth strings (the links were added by the spec, plan and Task 1 commits and already pass; the check pins them).
- [ ] **Step 2: Run** `python3 tools/check_switch_docs.py`, expect FAIL.
- [ ] **Step 3: Update** `docs/sot/switch.md`: keep every existing required string (`VOID_GUEST_BASE`, `guest_mem`, `page_pool`, `title-takeover`, `NOT verified`, `third-party`, the Android behaviour-change lines, `M2 spike, not playable`, `EMULATOR-ONLY`, `PENDING OWNER`); label every emulator result EMULATOR-ONLY; state the chunk-granular reset deviation and its PENDING OWNER approval; list the commands of Tasks 2-15.
- [ ] **Step 4: Run** `python3 tools/check_switch_docs.py` and `python3 tools/check_switch_all.py`, expect PASS (Docker-dependent checks SKIPPED with a reason when Docker is unavailable).
- [ ] **Step 5: Commit** "Document the Switch M3 host runtime status".

---

## Self-Review
- Spec coverage: compile of all host, render and MojoShader sources (Tasks 6-10, 12), patched generated parity (Task 11), one NRO (Task 14), PE images read from sdmc and never baked in (Tasks 2, 3, 13), guest thread with a 64 MiB stack (Task 13), the guest-entry milestone with import trace and STOP line (Tasks 9, 12, 13), and the emulator gate (Task 15). The three gate classes map to host (Tasks 1, 2, 4-14, 16), emulator (Tasks 3, 5 step 4, 15) and hardware (none in M3; ADR 0003 stays PENDING OWNER).
- Verified facts used in signatures: `guest_mem.h` (seven functions, re-commit keeps contents, reset returns memory), `memory.c` `guest_protect`/`host_prot`, `page_pool.h`, `svc_port.h`, `svc_port_libnx.c` per-page handles, `pe.c` sizes and CRCs and the missing-import log text, `main.c` `void_game_main` order and `void_call_guest(entry`, `build_android.py` `override_source`, `resource_enumeration_source`, `render_builtins`, `host_sources`, `MOJO_SOURCES`, `MOJO_FLAGS`, `build_switch_generated.py` `ensure_mountpoint`, libnx `fsdevMountSdmc`, `threadCreate`, `__libnx_exception_handler`, the portlibs Mesa and zlib archives, `run_switch_emulator.py` script and mounts.
- Unverified facts are checked, not assumed: SD card path in Ryujinx and handle limit (Task 3), MojoShader patch state (Task 6), compile of the files the recon skipped (Task 6), GCC on patched generated code (Task 11), link and veneers (Task 14), threads, stack size, TLS and exception delivery (Task 15, emulator only).
- Owner decisions: the chunk-granular reset deviation (Task 5, PENDING OWNER before M3 is declared reached); the sdmc directory and keys (Tasks 3, 5, 15; NOT RUN without them); TSData extraction is not needed in M3.
- Deferred with reasons: TSData and file loading (M4), D3D9 to GLES first frame (needs an `NWindow` and Mesa under Ryujinx, unverified), the libnx `audout` sink and pad/touch input (M4/M5), a WinMain marker (needs evidence from the Task 15 import trace), hardware runs (ADR 0003).
- Placeholders: `<KEYS_DIR>` and `<PRIVATE_SDMC_DIR>` are owner-supplied paths by design; no other placeholder is left. Internal layouts of `switch/compat` and `switch/runtime` beyond the named interfaces are left to the builder (spec "Left to the builder").
