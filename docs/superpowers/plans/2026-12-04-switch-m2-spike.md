# Nintendo Switch M2 Spike Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the M2 spike's host-tested Switch guest-window backend, placement validator, probe NRO, synthetic generated-code unit and window self-test, then gather emulator evidence and a pre-registered hardware gate. The plan ends at "ready for the hardware gate". It does not claim that M2 passed.

**Architecture:** Pure logic (placement validator, page pool, guest_mem backend, checksum) is tested on the host against a fake svc port. Only `switch/platform/svc_port_libnx.c` includes libnx. A probe NRO reports the Horizon regions and maps one page at the candidate base. A synthetic generated-shape unit writes the window through `ADDR()`. The self-test NRO prints `SIMS2_SWITCH_WINDOW_OK <checksum>` only after commit, write, readback, checksum, decommit, reset and release succeed. Android and desktop code is not touched.

**Tech Stack:** C11 (host `cc` for `android/tools/*_check.c`), Python 3 stdlib (`tools/check_*.py`), Docker (`docker-dev` context, `docker/switch` image pinned by digest), devkitA64 GCC and libnx v4.12.0 headers, Ryujinx 1.3.31 in SoftwarePageTable mode (owner-approved, see ADR 0001).

**Spec:** `docs/superpowers/specs/2026-12-04-switch-m2-spike-design.md`

## Global Constraints
- Full-memory title takeover is the only supported Switch launch mode; applet mode is out of scope except as a negative test on hardware.
- Reuse the ARM64 generated code and GLES renderer; no Switch fork of `android/host` or `android/render`.
- Android and desktop output must not change. No task in this plan edits `android/host/*.c`, `android/render/*`, `android/runtime/*`, or `tools/build_android.py`. If the base-address fallback needs a shared-header change, stop and get owner approval first (spec, decision tree C).
- `VOID_GUEST_BASE` stays `0x2000000000` on Switch unless the probe result selects fallback B (a `-D` override, owner-approved) or C.
- Work happens in the worktree `.worktrees/switch-m2` on branch `switch-m2`. The main checkout is read-only for this spike.
- Compiles and runs happen in Docker with `--context docker-dev`, the repo mounted read-only at `/src`, and outputs under `/tmp/switch-m2-*`. Images stay pinned by digest.
- Never read, print, copy or extract `prod.keys`, firmware, or `tmp/The-Sims-2-apkvision.zip`. The emulator runner receives the keys directory path only.
- Checks match the `check_switch_all.py` discovery patterns (`check_switch_*.py`, `check_platform_*.py`, `check_guest_mem*.py`, `check_page_pool.py`). Host C tests live in `android/tools/*_check.c`.
- Object Calisthenics and fail-fast rules apply: functions at most 15 lines, no `else`, guards at function start, specific error returns (no swallowed errors), `snake_case`, `PascalCase` types, `UPPER_CASE` constants.
- Atomic commits, one logical change each. Attribution trailers on every commit are the ones supplied by the executing session's attribution instructions.
- `CLAUDE.md` is git-ignored and private. Do not edit it for this plan and never `git add -f` it.

## Review Focus
- The window marker (`SIMS2_SWITCH_WINDOW_OK`) prints only after the full sequence. A test or runner check must fail if it prints earlier (Tasks 9, 11).
- All-or-nothing rollback: a mid-range svc failure leaves the pool free count and the mapped set unchanged (Task 6).
- Placement claims come only from `svcMapPhysicalMemory` success and the probe's region values, never from `virtmemAddReservation` (Tasks 3, 12).
- The undefined-symbol allowlist (Task 10) is written from the observed `nm -u` output, not from assumption.
- No emulator result is reported as a hardware result. Every emulator result is labelled EMULATOR-ONLY (Task 11).
- No file in `android/` changes. `git diff --stat main -- android/` is empty at the end of the plan.

---

### Task 1: Runner extension for marker, log, heartbeat and soak

**Files:**
- Modify: `tools/run_switch_emulator.py`, `tools/check_switch_emulator.py`

**Interfaces:**
- Consumes: existing `watch(process, timeout)`, `EXIT_*` constants (`tools/run_switch_emulator.py:22-25`).
- Produces: CLI flags `--marker TEXT` (default `SIMS2_SWITCH_BOOT_OK`), `--log PATH` (tee the emulator stdout to a file under `/tmp`), `--soak SECONDS` (after the marker, keep reading until `SECONDS` elapse; pass only if at least `floor(0.9 * SECONDS)` lines start with `SIMS2_SWITCH_HEARTBEAT`). Function `watch(process, timeout, marker)`, and `count_heartbeats(lines) -> int`. Exit codes unchanged: 0 pass, 2 invalid input, 3 timeout, 4 emulator exited without the marker (or ended during soak).

- [ ] **Step 1: Write failing tests** in `tools/check_switch_emulator.py`: with `io.StringIO` as a fake `process.stdout`, `watch(fake, 5, "M")` returns 0 for a stream containing `M`, returns 4 for an empty stream (EOF without marker), and returns 3 when the timeout elapses on a stream that never ends (use a blocking stream with a short timeout of 0.2 s). `count_heartbeats` counts only lines beginning with `SIMS2_SWITCH_HEARTBEAT`. `--soak 10` on a stream with 8 heartbeats returns 4 (below 0.9 * 10 = 9); with 9 it returns 0. Existing `validate_inputs` tests must still pass.
- [ ] **Step 2: Run** `python3 tools/check_switch_emulator.py`. Expected: FAIL (`watch` has no `marker` argument; `count_heartbeats` missing).
- [ ] **Step 3: Implement** the marker parameter, `--log` tee, `--soak` loop and `count_heartbeats`. Keep each function under 15 lines; move soak accounting into a small class or function, not into `main`.
- [ ] **Step 4: Run** the check, expect PASS. Run `python3 tools/check_switch_all.py` and confirm the emulator check reports PASS or SKIPPED with a reason, never silently.
- [ ] **Step 5: Commit** "Add marker, log and soak modes to the Switch emulator runner".

### Task 2: Record the M2 facts and initialise the libnx worktree submodule

**Files:**
- Create: `docs/adr/0002-switch-m2-window-facts.md`, `tools/check_switch_m2_facts.py`
- Modify: none (the worktree's `reference/libnx` is initialised, not committed as a change)

**Interfaces:**
- Produces: `python3 tools/check_switch_m2_facts.py` (exit 0 only when the ADR and the pinned headers agree). The ADR is the fact table from spec findings 1-28, each row marked VERIFIED-HDR, VERIFIED-SRC, VERIFIED-RECON, INFERRED or UNVERIFIED.

- [ ] **Step 1: Initialise the submodule in the worktree**: `git -C .worktrees/switch-m2 submodule update --init reference/libnx`. Confirm `git -C .worktrees/switch-m2 rev-parse HEAD` in that submodule equals `7644c9b26099aa2d2145bc72a21ee24190e92085` (the `dependencies.json` revision). Do not initialise `reference/mojoshader` (M3).
- [ ] **Step 2: Write failing test** `tools/check_switch_m2_facts.py`: (a) `docs/adr/0002-switch-m2-window-facts.md` exists and contains each of the strings `virtmemAddReservation`, `svcMapPhysicalMemory`, `svcUnmapPhysicalMemory`, `SystemResourceSizeTotal`, `VERIFIED`, `INFERRED`, `UNVERIFIED`; (b) `reference/libnx/nx/include/switch/kernel/virtmem.h` declares `virtmemAddReservation`, and `reference/libnx/nx` contains no `virtmemReserve`; (c) `svc.h` declares `svcMapPhysicalMemory` and `svcUnmapPhysicalMemory`; (d) `git -C reference/libnx rev-parse HEAD` equals the `libnx` revision in `dependencies.json`.
- [ ] **Step 3: Run** it. Expected: FAIL (ADR missing).
- [ ] **Step 4: Implement** the ADR fact table from spec findings 1-28. Use the spec's exact marks. Add a "Unverified before GO" section listing findings 4, 7, 9 and 10 with the task that checks each one (Tasks 3, 11, 12).
- [ ] **Step 5: Run** the check, expect PASS. Run `python3 tools/check_switch_docs.py`, expect `switch docs OK`.
- [ ] **Step 6: Commit** "Record M2 window facts and the libnx pin check".

### Task 3: Probe NRO reports Horizon regions and maps one page

**Files:**
- Create: `switch/probe/src/probe_window.c`, `switch/probe/src/probe_format.h`, `switch/probe/src/probe_format.c`, `android/tools/probe_format_check.c`, `tools/check_switch_m2_probe.py`
- Modify: `switch/Makefile` (make `SOURCE_DIR` and `TARGET` overridable: change `:=` to `?=` for both), `tools/build_switch.py` (add `--source` (default `src`) and `--target` (default `sims2`), passed to make as `SOURCE_DIR` and `TARGET`)

**Interfaces:**
- Produces: `size_t probe_format_region(char *buffer, size_t capacity, const char *name, uint64_t base, uint64_t size);` returns characters written (0 on invalid input, never overflows `capacity`).
- Produces: probe output lines, each through `svcOutputDebugString` and `printf`: `PROBE aslr=<hex>+<hex>`, `PROBE alias=<hex>+<hex>`, `PROBE system_resource_total=<dec>`, `PROBE applet_type=<dec>`, `PROBE candidate_base=0x2000000000`, `PROBE reserve_bookkeeping=<0|1>`, `PROBE map_physical=<rc hex>`, `PROBE done`, then the boot marker `SIMS2_SWITCH_BOOT_OK`.
- Consumes: libnx `svcGetInfo`, `virtmemLock`/`virtmemUnlock`, `virtmemAddReservation`, `svcMapPhysicalMemory` (declared `svc.h:881`), `appletGetAppletType` (declared `services/applet.h:387`).

- [ ] **Step 1: Write failing tests**: `android/tools/probe_format_check.c` asserts `probe_format_region(buf, sizeof buf, "aslr", 0x8000000ull, 0x1000000000ull-0x8000000ull)` writes `PROBE aslr=0x8000000+0xf8000000`; capacity too small returns 0 without writing past the buffer; NULL name returns 0. `tools/check_switch_m2_probe.py` compiles and runs that test with host `cc`, and asserts `switch/probe/src/probe_window.c` contains each key string above. Expected: FAIL (files missing).
- [ ] **Step 2: Run** `python3 tools/check_switch_m2_probe.py`. Expected: FAIL.
- [ ] **Step 3: Read before writing the probe**: `reference/libnx/nx/source/kernel/virtmem.c:232-245` (confirmed: bookkeeping only, needs the lock) and `svc.h:881` (`svcMapPhysicalMemory(void *address, u64 size)`, 4 KiB aligned). Record any surprise in ADR 0002.
- [ ] **Step 4: Implement** `probe_format.c` and `probe_window.c`: lock, `virtmemAddReservation` on `0x2000000000` (size `0x100000000`), unlock; `svcMapPhysicalMemory` on one 4 KiB page at the candidate base; print each key; then print `PROBE done` and the boot marker. Do not treat `reserve_bookkeeping` as evidence (spec finding 1).
- [ ] **Step 5: Build the probe** in docker-dev: `python3 tools/build_switch.py --source probe/src --target sims2_probe --output /tmp/switch-m2-probe`. Expected: `/tmp/switch-m2-probe/sims2_probe.nro` exists and two builds give the same SHA-256 (repeat the existing determinism check).
- [ ] **Step 6: Run** the checks, expect PASS. Commit "Add probe NRO for Horizon window regions".
- [ ] **Step 7 (emulator, EMULATOR-ONLY)**: run once with the owner's keys directory: `python3 tools/run_switch_emulator.py --nro /tmp/switch-m2-probe/sims2_probe.nro --keys <DIR> --timeout 120 --marker SIMS2_SWITCH_BOOT_OK --log /tmp/switch-m2-probe/emu.log`. Read only the `PROBE` lines from the log. Record the values in ADR 0002 with "EMULATOR-ONLY" in the heading. If the keys directory is not supplied, record "NOT RUN" and stop this step.

### Task 4: Pure placement validator

**Files:**
- Create: `switch/platform/window_placement.h`, `switch/platform/window_placement.c`, `android/tools/window_placement_check.c`, `tools/check_guest_mem_placement.py`

**Interfaces:**
- Produces:
  ```c
  struct address_range { uint64_t base; uint64_t size; };
  enum window_placement_result {
      WINDOW_PLACEMENT_OK, WINDOW_PLACEMENT_ZERO_SIZE,
      WINDOW_PLACEMENT_OVERFLOW, WINDOW_PLACEMENT_OUTSIDE_REGION };
  enum window_placement_result window_placement_check(struct address_range window, struct address_range region);
  int window_ranges_overlap(struct address_range first, struct address_range second);
  ```
  `window_ranges_overlap` returns 1 for overlap, 0 for disjoint or touching ranges. Zero-size ranges never overlap.

- [ ] **Step 1: Write failing tests** `android/tools/window_placement_check.c`: window fully inside region → OK; window ending exactly at region end → OK; one byte past end → OUTSIDE_REGION; start below region → OUTSIDE_REGION; `size == 0` → ZERO_SIZE; `base + size` wrapping past 2^64 → OVERFLOW; the 4 GiB span `0x100000000` at `0x2000000000` inside a region `[0x2000000000, 0x2100000000)` → OK; 0/1/many regions are covered by calling the check over an array in the test; overlap: touching ranges → 0, one-byte overlap → 1, zero size → 0. `tools/check_guest_mem_placement.py` compiles and runs it with host `cc`. Expected: FAIL.
- [ ] **Step 2: Run** the check, expect FAIL.
- [ ] **Step 3: Implement** with guards at function start; no svc calls; each function at most 15 lines.
- [ ] **Step 4: Run**, expect PASS.
- [ ] **Step 5: Commit** "Add pure window placement validator for the Switch guest window".

### Task 5: Page pool comment fix and leak cycle

**Files:**
- Modify: `switch/platform/page_pool.h` (comment only), `android/tools/page_pool_check.c` (add a cycle test), `tools/check_page_pool.py` (add a comment assertion)

**Interfaces:**
- Consumes: existing `page_pool_create`, `page_pool_map`, `page_pool_unmap`, `page_pool_free_count`, `page_pool_destroy` (signatures in `switch/platform/page_pool.h`; unchanged).

- [ ] **Step 1: Write failing tests**: `tools/check_page_pool.py` asserts `switch/platform/page_pool.h` contains `svcMapPhysicalMemory` and does not contain `svcMapMemory` (spec finding 18). `page_pool_check.c` adds: a pool of 16 pages; 1000 iterations of map 16 pages then unmap 16 pages; after each cycle `page_pool_free_count == 16`; and a map of 0 pages returns `-EINVAL`. Expected: FAIL on the comment assertion only; the cycle test should already pass.
- [ ] **Step 2: Run** `python3 tools/check_page_pool.py`, expect FAIL (comment).
- [ ] **Step 3: Implement**: change the header comment to name `svcMapPhysicalMemory` and `svcUnmapPhysicalMemory`. Do not change the implementation.
- [ ] **Step 4: Run**, expect PASS.
- [ ] **Step 5: Commit** "Correct page pool comment to svcMapPhysicalMemory and add leak cycle test".

### Task 6: Switch guest_mem backend over a svc port

**Files:**
- Create: `switch/platform/svc_port.h`, `switch/platform/guest_mem_switch.h`, `switch/platform/guest_mem_switch.c`, `android/tools/guest_mem_switch_check.c`, `tools/check_guest_mem_switch.py`

**Interfaces:**
- Produces, `switch/platform/svc_port.h`:
  ```c
  struct svc_port {
      int (*reserve_va)(void *want, size_t span, void **out_base); /* libnx bookkeeping; 0 or -errno */
      int (*release_va)(void *base, size_t span);                  /* 0 or -errno */
      int (*map_pages)(void *address, size_t size);                /* svcMapPhysicalMemory; 0 or -errno */
      int (*unmap_pages)(void *address, size_t size);              /* svcUnmapPhysicalMemory; 0 or -errno */
      int (*set_rw)(void *address, size_t size);                   /* svcSetMemoryPermission; used only if the probe shows non-RW pages */
  };
  ```
- Produces, `switch/platform/guest_mem_switch.h`: `int guest_mem_switch_bind(const struct svc_port *port, size_t backing_pages);` (0, `-EINVAL` for NULL port or zero pages, `-ENOMEM` if the pool cannot be created). The seven functions of `android/host/guest_mem.h` are implemented unchanged: `guest_mem_reserve`, `guest_mem_commit`, `guest_mem_decommit`, `guest_mem_reset`, `guest_mem_release`, `guest_mem_map_file`, `guest_mem_page_size`. Behaviour the test pins: commit zero-fills (memset) each newly mapped page; `guest_mem_reset` memsets committed pages and keeps them mapped; decommit unmaps and treats `-ENOENT` from the port as success (idempotent); commit failure from the port rolls back every page already mapped in that call, and returns -1 with `errno = ENOMEM`; `map_file` with `shared != 0` returns -1 with `errno = EINVAL`; `GUEST_MEM_RX` and `GUEST_MEM_RWX` return -1 with `errno = ENOTSUP`. Module state is single-threaded in this spike.

- [ ] **Step 1: Write failing tests** `android/tools/guest_mem_switch_check.c` using a fake `svc_port` backed by a host buffer and a fail-after-N counter. Cases: commit 0 pages fails with `EINVAL`; commit 1 page; commit 4 pages; commit mid-range failure (fake fails on the 3rd map) rolls back the 2 already mapped pages (fake's mapped count returns to 0) and reports `ENOMEM`; decommit of an uncommitted range succeeds (ENOENT ignored); commit after reset reads zero even when the fake buffer held `0xAB`; `map_file` shared rejected; RX and RWX rejected; page size equals 4096; a commit that runs past the reservation end is rejected with `EINVAL`. `tools/check_guest_mem_switch.py` compiles and runs the test with host `cc`. Expected: FAIL.
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** `guest_mem_switch.c` on top of `page_pool.c` and the port. Validate arguments at function start. Propagate port errors as specific errno values; never swallow them.
- [ ] **Step 4: Run**, expect PASS.
- [ ] **Step 5: Commit** "Add Switch guest_mem backend over a svc port, host-tested".

### Task 7: libnx svc adapter compiles under devkitA64

**Files:**
- Create: `switch/platform/svc_port_libnx.c`, `tools/check_switch_m2_compile.py`

**Interfaces:**
- Produces: `const struct svc_port *svc_port_libnx(void);` returning a static port whose functions call `virtmemLock`, `virtmemAddReservation`, `virtmemRemoveReservation`, `svcMapPhysicalMemory`, `svcUnmapPhysicalMemory` and `svcSetMemoryPermission`. Each libnx `Result` is logged with its raw value (`R_VALUE`) to stderr before being converted to `-EIO`. Nothing is swallowed. Only this file includes libnx headers.
- Consumes: the `docker-dev` context and `docker/switch` image (`tools/switch_toolchain.py` `require_docker`).

- [ ] **Step 1: Write failing check** `tools/check_switch_m2_compile.py`: runs `docker --context docker-dev run --rm -v <repo>:/src:ro -v /tmp/switch-m2-compile:/out -e PATH=/opt/devkitpro/devkitA64/bin:/usr/bin:/bin <image> sh -c '...'` compiling `switch/platform/svc_port_libnx.c`, `switch/platform/guest_mem_switch.c`, `switch/platform/page_pool.c`, `switch/platform/window_placement.c` with `-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -O2 -Wall -Werror -D__SWITCH__ -I/opt/devkitpro/libnx/include -I/src/switch/platform`. Fails if any file is missing or compilation fails. Abort before docker if `require_docker` fails. Expected: FAIL (file missing).
- [ ] **Step 2: Run** it, expect FAIL.
- [ ] **Step 3: Implement** `svc_port_libnx.c`. Keep one `VirtmemReservation *` for the single M2 window; reject a second reservation with `-EBUSY`. `-Werror` must pass.
- [ ] **Step 4: Run**, expect PASS. Record the `aarch64-none-elf-gcc --version` line in ADR 0002.
- [ ] **Step 5: Commit** "Add libnx svc port adapter, compile-checked under devkitA64".

### Task 8: Synthetic generated-code unit links with devkitA64 GCC

**Files:**
- Create: `switch/gen_probe/recomp_funcs.h`, `switch/gen_probe/chunk_probe.c`, `tools/check_switch_m2_generated.py`

**Interfaces:**
- Produces: `uint64_t probe_chunk_fill_and_sum(uintptr_t guest_va, size_t length);` writes a fixed pattern through `ADDR(guest_va + i)` and returns the sum of the bytes read back. The unit is in lifter shape: `RECOMP_GENERATED_CODE` defined, includes `android/runtime/recomp_types.h`, no game data.
- Consumes: the generated-code compile flags from `tools/build_android.py` (`-O2 -w -DRECOMP_GENERATED_CODE -fno-strict-aliasing -fwrapv -fvisibility=hidden -ffp-contract=off -fno-math-errno -ffunction-sections`) plus `-fPIE -march=armv8-a+crc+crypto -mtp=soft`.

- [ ] **Step 1: Write failing check** `tools/check_switch_m2_generated.py`: docker-dev compile of `switch/gen_probe/chunk_probe.c` with `-I/src/android/runtime -I/src/switch/gen_probe` and the flags above using devkitA64 GCC. Then `aarch64-none-elf-nm -u` on the object, written to `/tmp/switch-m2-generated/undefined.txt`. Expected: FAIL (unit missing).
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** the unit. Add only the macros and typedefs it needs. If `recomp_types.h` fails to compile under GCC, record the first error in ADR 0002 and stop: that is a spec NO-GO input (generated-code change needed), not something to patch in place.
- [ ] **Step 4: Run**, expect PASS. Copy the `nm -u` list into ADR 0002 under "Observed undefined symbols of the synthetic unit". Do not guess the allowlist yet.
- [ ] **Step 5: Commit** "Add synthetic generated-shape unit compiled with devkitA64".

### Task 9: Window self-test and marker

**Files:**
- Create: `switch/src/window_selftest.h`, `switch/src/window_selftest.c`, `android/tools/window_checksum_check.c`, `tools/check_switch_m2_selftest.py`
- Modify: `switch/src/main.c` (keep the existing `SIMS2_SWITCH_BOOT_OK` line first; then call the self-test; print the result)

**Interfaces:**
- Produces: `uint64_t window_checksum(const uint8_t *data, size_t length);` (FNV-1a 64). `int window_selftest_run(void);` returns 0 or a stage code. Output lines: `SIMS2_SWITCH_WINDOW_OK <16 hex digits>` or `SIMS2_SWITCH_WINDOW_FAIL <stage name>`.
- Sequence (fixed in the code, in this order): bind the backend with the probe-chosen base and backing page count → commit 4 pages → write the pattern through `probe_chunk_fill_and_sum` → read back and checksum → decommit → confirm the next read is zero → commit again → reset → release. The window marker is printed only after the last step succeeds.

- [ ] **Step 1: Write failing test** `android/tools/window_checksum_check.c`: FNV-1a of the empty input equals `0xcbf29ce484222325`; of `"a"` equals `0xaf63dc4c8601ec8c`; a corrupted byte changes the result. `tools/check_switch_m2_selftest.py` runs it and asserts `main.c` still contains `SIMS2_SWITCH_BOOT_OK` before any call to `window_selftest_run`. Expected: FAIL.
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** the checksum and the self-test. The self-test takes the port from `svc_port_libnx()` and the base from a single constant `WINDOW_BASE` in `window_selftest.h`, set to the probe-chosen base (`0x2000000000` unless the decision tree says otherwise). Each stage returns its own failure name.
- [ ] **Step 4: Run** the host checks and `python3 tools/build_switch.py --output /tmp/switch-m2-nro`, expect PASS and a built NRO.
- [ ] **Step 5: Commit** "Add window self-test that prints its marker only after the sequence".

### Task 10: Link the NRO and allowlist undefined symbols

**Files:**
- Modify: `switch/Makefile` (add `EXTRA_SOURCES` listing `switch/platform/{svc_port_libnx,guest_mem_switch,page_pool,window_placement}.c`, `switch/gen_probe/chunk_probe.c` and `switch/src/window_selftest.c`; add `-I` paths for `switch/platform`, `switch/gen_probe` and `android/runtime`)
- Create: `switch/m2_undefined_symbols.txt`, `tools/check_switch_m2_link.py`

**Interfaces:**
- Produces: `python3 tools/check_switch_m2_link.py`: runs in docker-dev, runs `aarch64-none-elf-nm -u` on the ELF, and fails if any undefined symbol is not in `switch/m2_undefined_symbols.txt`. It also fails if any name starts with `void_`, `sub_`, or `s2_`.

- [ ] **Step 1: Write failing check** `tools/check_switch_m2_link.py`: needs the built ELF; fails if `switch/m2_undefined_symbols.txt` is missing; fails on any project-prefixed undefined symbol. Expected: FAIL (allowlist missing).
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** the Makefile change, build the NRO, run `nm -u` on the ELF, and write the allowlist from the observed list. Keep only libnx, newlib and libgcc symbols, and justify each group in a comment at the top of the file. If a `void_*` symbol appears, stop: the synthetic unit or the backend pulled in host runtime code, which is a finding to record in ADR 0002.
- [ ] **Step 4: Run** the link check and `python3 tools/check_switch_nro.py` (determinism), expect PASS.
- [ ] **Step 5: Commit** "Link the M2 window NRO and pin its undefined-symbol allowlist".

### Task 11: Emulator gate evidence (EMULATOR-ONLY)

**Files:**
- Modify: `docs/adr/0002-switch-m2-window-facts.md` (append the emulator results section)

**Interfaces:**
- Consumes: `tools/run_switch_emulator.py` with `--marker SIMS2_SWITCH_WINDOW_OK`, `--log`, `--soak`.

- [ ] **Step 1: Write the expected-result check first**: extend `tools/check_switch_m2_facts.py` to require an "Emulator results (EMULATOR-ONLY)" heading in ADR 0002, with a row per run (fresh `--root-data-dir`, run number, exit code, checksum line). Expected: FAIL (no section).
- [ ] **Step 2: Run** it, expect FAIL.
- [ ] **Step 3: Run** the emulator three times, each run with the owner's keys directory, `--timeout 240 --marker SIMS2_SWITCH_WINDOW_OK --log /tmp/switch-m2-emu/runN.log`. Then one soak: `--timeout 240 --marker SIMS2_SWITCH_WINDOW_OK --soak 180 --log /tmp/switch-m2-emu/soak.log`. Read only the `SIMS2_SWITCH_*` lines from each log. Do not read the keys directory.
- [ ] **Step 4: Record** the exit codes, the checksum lines and the soak heartbeat count in ADR 0002. If the keys are not supplied, record "NOT RUN (keys not supplied)" and do not mark the check as passed.
- [ ] **Step 5: Run** the facts check, expect PASS when all four rows exist. Commit "Record M2 emulator gate results (EMULATOR-ONLY)".

### Task 12: Pre-registered hardware gate (owner-run)

**Files:**
- Create: `docs/adr/0003-switch-m2-hardware-gate.md`, `tools/check_switch_m2_hardware_gate.py`

**Interfaces:**
- Produces: `python3 tools/check_switch_m2_hardware_gate.py` (exit 0 only when ADR 0003 lists the pass criteria, the run-log template fields `nro_sha256`, `launch_path`, `applet_type`, `aslr`, `alias`, `system_resource_total`, `map_physical`, `window_marker`, and a result section marked `PENDING OWNER`).

- [ ] **Step 1: Write failing check**: the ADR must contain each field name above and the phrase `PENDING OWNER`; it must list the six GO criteria from the spec verbatim in meaning. Expected: FAIL.
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Write ADR 0003** with the pre-registered criteria written before any hardware run. Record the base decision tree (spec, "Base-address decision tree"). State that the agent does not run the hardware gate.
- [ ] **Step 4: Run**, expect PASS.
- [ ] **Step 5: Commit** "Pre-register the Switch M2 hardware gate".

### Task 13: Docs, indexes and the plan link

**Files:**
- Modify: `docs/sot/switch.md` (M2 status, commands for the new checks, known gaps), `docs/adr/README.md` (index entries for 0002 and 0003). The `docs/README.md` plan link is added with this plan commit, not here.

**Interfaces:**
- Consumes: `tools/check_switch_docs.py` (requires the strings it lists in `docs/sot/switch.md`, and every link in the indexes to resolve).

- [ ] **Step 1: Write failing check**: add to `tools/check_switch_docs.py` the requirement that `docs/README.md` links `2026-12-04-switch-m2-spike.md` and `2026-12-04-switch-m2-spike-design.md`, and that `docs/adr/README.md` links 0002 and 0003. Expected: FAIL.
- [ ] **Step 2: Run** `python3 tools/check_switch_docs.py`, expect FAIL.
- [ ] **Step 3: Update** the docs. Say "M2 spike, not playable" in `docs/sot/switch.md`, and label every emulator result EMULATOR-ONLY. Keep the required strings (`VOID_GUEST_BASE`, `guest_mem`, `page_pool`, `title-takeover`, `NOT verified`, `third-party`, and the Android behaviour-change lines).
- [ ] **Step 4: Run** `python3 tools/check_switch_docs.py` and `python3 tools/check_switch_all.py`, expect PASS (Docker-dependent checks reported as SKIPPED with a reason if Docker is unavailable).
- [ ] **Step 5: Commit** "Document the M2 spike status and link the plan".

---

## Self-Review
- Spec coverage: intent and goals map to Tasks 2-11. Anti-goals are enforced by the constraint that no `android/` file changes (Review Focus). The three gates map to host (Tasks 1, 4, 5, 6, 9), emulator (Tasks 3, 11) and hardware (Task 12). The go/no-go is in the spec. Fallbacks B and C are decision-tree items with owner approval (spec), not plan tasks; the plan stops at the probe result.
- Verified facts used in signatures: `guest_mem.h` (seven functions including `guest_mem_reset`), `page_pool.h` signatures, `run_switch_emulator.py` exit codes and `watch`, `virtmemAddReservation` (bookkeeping, needs lock), `svcMapPhysicalMemory(void *, u64)`, `svcUnmapPhysicalMemory`, `appletGetAppletType`, `R_VALUE`.
- Unverified facts are checked, not assumed: findings 4, 7, 9 and 10 are checked by Tasks 3, 11 and 12. Finding 16 (GCC on generated code) is checked by Task 8.
- Deliberately deferred to M3 with reasons: per-file compile sweep of `android/host` and `android/render` (the M2 slice does not link them), Android-only exclusion filter (no M2 link of them), ENOSYS stub for the host layer, `reference/mojoshader` init (renderer only).
- Placeholders: none left. The probe's exact layout, the svc port's internal state, and the heartbeat interval are left to the builder (spec "Left to the builder").
