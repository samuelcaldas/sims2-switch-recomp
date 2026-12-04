# Nintendo Switch M2 Spike Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the M2 spike's host-tested Switch guest-window backend, placement validator, probe NRO, real generated-code compile and link, window self-test and heartbeat, then gather emulator evidence and a pre-registered hardware gate. The plan ends at "ready for the hardware gate". It does not claim that M2 passed.

**Architecture:** Pure logic (placement validator, page pool, guest_mem backend, checksum) is tested on the host against a fake svc port. Only `switch/platform/svc_port_libnx.c` includes libnx. A probe NRO reports the Horizon regions and maps one page at the candidate base. The REAL generated code (`generated/`, local, git-ignored, never committed) is compiled with devkitA64 GCC by `tools/build_switch_generated.py`; a tiny window exerciser writes the window through `ADDR()`. The self-test NRO prints `SIMS2_SWITCH_WINDOW_OK <checksum>` only after commit, write, readback, checksum, decommit, recommit, zero check, reset and release succeed, then a heartbeat loop runs for the soak. Android and desktop code is not touched.

**Tech Stack:** C11 (host `cc` for `android/tools/*_check.c`), Python 3 stdlib (`tools/check_*.py`), Docker (`docker-dev` context, `docker/switch` image pinned by digest), devkitA64 GCC and libnx v4.12.0 headers, Ryujinx 1.3.31 in SoftwarePageTable mode (owner-approved, see ADR 0001).

**Spec:** `docs/superpowers/specs/2026-12-04-switch-m2-spike-design.md`

## Global Constraints
- Full-memory title takeover is the only supported Switch launch mode; applet mode is out of scope except as a negative test on hardware.
- Reuse the ARM64 generated code and GLES renderer; no Switch fork of `android/host` or `android/render`.
- Android and desktop output must not change. No task in this plan edits `android/host/*.c`, `android/render/*`, `android/runtime/*`, or `tools/build_android.py`. If the base-address fallback needs a shared-header change, stop and get owner approval first (spec, decision tree C).
- `WINDOW_BASE` and `VOID_GUEST_BASE` are fixed at `0x2000000000` for every host, compile and emulator task. A different base needs a recorded hardware probe result plus owner approval (fallback B or C) and is changed only after the hardware gate.
- Generated code is local-only. Worktrees reach the main checkout's `generated/` through a read-only docker bind mount at `/src/generated` (`tools/build_switch_generated.py --generated-dir`, default: the parent of `git rev-parse --git-common-dir`, i.e. the main checkout). A git-ignored `generated` symlink in the worktree is allowed for host-side inspection only and is never what docker mounts. No generated file, object or log is ever committed; `build/` and `generated/` are git-ignored and `git status` must stay clean of them.
- The 4 GiB window is virtual only. Demand-committed memory must stay within the ~3.2 GB application budget (INFERRED) minus ~120 MB of generated code.
- Work happens in the worktree `.worktrees/switch-m2` on branch `switch-m2`. The main checkout is read-only for this spike.
- Compiles and runs happen in Docker with `--context docker-dev`, the repo mounted read-only at `/src`, and outputs under `/tmp/switch-m2-*`. Images stay pinned by digest.
- Never read, print, copy or extract `prod.keys`, firmware, or `tmp/The-Sims-2-apkvision.zip`. The emulator runner receives the keys directory path only.
- Checks match the `check_switch_all.py` discovery patterns (`check_switch_*.py`, `check_platform_*.py`, `check_guest_mem*.py`, `check_page_pool.py`). Host C tests live in `android/tools/*_check.c`.
- Object Calisthenics and fail-fast rules apply: functions at most 15 lines, no `else`, guards at function start, specific error returns (no swallowed errors), `snake_case`, `PascalCase` types, `UPPER_CASE` constants.
- Atomic commits, one logical change each. Attribution trailers on every commit are the ones supplied by the executing session's attribution instructions.
- `CLAUDE.md` is git-ignored and private. Do not edit it for this plan and never `git add -f` it.

## Review Focus
- The window marker (`SIMS2_SWITCH_WINDOW_OK`) prints only after the full sequence. A fake-port test records the stage order, asserts the marker is the last output, appears only on full success, and that every mid-sequence failure prints `WINDOW_FAIL` and never `WINDOW_OK` (Task 9). The emulator gate requires the real marker (Task 12).
- `guest_mem_reset` returns memory to the host as `guest_mem.h` says: decommit then recommit, no contract deviation (Task 6). Zero-after-decommit is checked only after recommit (Tasks 6, 9).
- All-or-nothing rollback: a mid-range svc failure leaves the pool free count and the mapped set unchanged (Task 6).
- Placement claims come only from `svcMapPhysicalMemory` success and the probe's region values, never from `virtmemAddReservation` (Tasks 3, 13).
- The undefined-symbol list (Task 11) is a snapshot of the observed `nm -u` output, not an assumption; only the prefix rule and the diff against the committed snapshot gate changes.
- No emulator result is reported as a hardware result. Every emulator result is labelled EMULATOR-ONLY (Task 12). A NOT RUN emulator row keeps the facts check red.
- No file in `android/` changes. `git diff --stat main -- android/` is empty at the end of the plan.

---

### Task 1: Runner extension for marker, log, heartbeat and soak

**Files:**
- Modify: `tools/run_switch_emulator.py`, `tools/check_switch_emulator.py`

**Interfaces:**
- Consumes: existing `watch(process, timeout)`, `EXIT_*` constants (`tools/run_switch_emulator.py:22-25`).
- Produces: CLI flags `--marker TEXT` (default `SIMS2_SWITCH_BOOT_OK`), `--log PATH` (tee the emulator stdout to a file under `/tmp`), `--soak SECONDS` (after the marker, keep reading until `SECONDS` elapse; pass only if at least `floor(0.9 * SECONDS)` lines start with `SIMS2_SWITCH_HEARTBEAT`). Function `watch(process, timeout, marker, clock=time.monotonic)`, and `count_heartbeats(lines) -> int`. Exit codes unchanged: 0 pass, 2 invalid input, 3 timeout, 4 emulator exited without the marker (or ended during soak).
- Timeout mechanism (fixed): `watch` reads through a `LineSource` with `next_line(wait_seconds) -> str | EOF | TIMEOUT`. The real source is a reader thread feeding a `queue.Queue`, read with `queue.get(timeout=wait_seconds)`; the thread is joined with a 2 s join timeout on exit. Tests use a non-blocking fake `LineSource` (a list of lines and sentinels, no sleeping) plus a fake `clock`, so no in-thread blocking read can hang a test.

- [ ] **Step 1: Write failing tests** in `tools/check_switch_emulator.py`, one timeout value per test: (a) fake source `["boot", "M"]`, `watch(fake, 5, "M", fake_clock)` returns 0; (b) fake source that yields `EOF` immediately returns 4; (c) fake source that yields `TIMEOUT` forever with a fake clock that advances 1 s per call, `timeout` 3, returns 3; (d) one real-thread test: a reader thread over a pipe that never writes, `timeout` 0.2, returns 3 within 2 s wall time (the test fails if it takes longer, via the join timeout); (e) `count_heartbeats` counts only lines beginning with `SIMS2_SWITCH_HEARTBEAT`; (f) `--soak 10`: after the marker the fake source yields 8 heartbeat lines then `TIMEOUT` until the fake clock passes 10 s, result 4 (below `floor(0.9 * 10) = 9`); with 9 heartbeat lines the result is 0; EOF before 10 s elapses returns 4. Existing `validate_inputs` tests must still pass.
- [ ] **Step 2: Run** `python3 tools/check_switch_emulator.py`. Expected: FAIL (`watch` has no `marker` argument; `LineSource`, `count_heartbeats` missing).
- [ ] **Step 3: Implement** the marker parameter, `LineSource` (reader thread plus queue), `--log` tee, `--soak` loop and `count_heartbeats`. Keep each function under 15 lines; move soak accounting into a small class or function, not into `main`.
- [ ] **Step 4: Run** the check, expect PASS. Run `python3 tools/check_switch_all.py` and confirm the emulator check reports PASS or SKIPPED with a reason, never silently.
- [ ] **Step 5: Commit** "Add marker, log and soak modes to the Switch emulator runner".

### Task 2: Record the M2 facts and initialise the libnx worktree submodule

**Files:**
- Create: `docs/adr/0002-switch-m2-window-facts.md`, `tools/check_switch_m2_facts.py`
- Modify: none (the worktree's `reference/libnx` is initialised, not committed as a change)

**Interfaces:**
- Produces: `python3 tools/check_switch_m2_facts.py` (exit 0 only when the ADR and the pinned headers agree). The ADR is the fact table from spec findings 1-32, each row marked VERIFIED-HDR, VERIFIED-SRC, VERIFIED-RECON, VERIFIED-MEASURED, INFERRED or UNVERIFIED, plus the sections "Contract conformance" (the reset decision: decommit then recommit, no deviation; the NOT approved fallback is the written deviation: reset = zero-fill, pages stay mapped, memory NOT returned to the host, needs owner approval before M2 is declared a pass), "Backend decisions" (commit of size 0 returns -1 with `EINVAL`; the header does not specify it), "Generated build measurements" (Task 8), "Link results" (Task 11).

- [ ] **Step 1: Initialise the submodule in the worktree**: `git -C .worktrees/switch-m2 submodule update --init reference/libnx`. No owner approval is needed: `reference/libnx` is a committed submodule that the owner already approved and that is merged to main; initialising it in a worktree is not a new decision. Confirm `git -C .worktrees/switch-m2/reference/libnx rev-parse HEAD` equals `7644c9b26099aa2d2145bc72a21ee24190e92085` (the `dependencies.json` revision). Do not initialise `reference/mojoshader` (M3).
- [ ] **Step 2: Write failing test** `tools/check_switch_m2_facts.py`: (a) `docs/adr/0002-switch-m2-window-facts.md` exists and contains each of the strings `virtmemAddReservation`, `svcMapPhysicalMemory`, `svcUnmapPhysicalMemory`, `SystemResourceSizeTotal`, `VERIFIED`, `INFERRED`, `UNVERIFIED`, `Contract conformance`, `decommit then recommit`; (b) `reference/libnx/nx/include/switch/kernel/virtmem.h` declares `virtmemAddReservation`, and `reference/libnx/nx` contains no `virtmemReserve`; (c) `svc.h` declares `svcMapPhysicalMemory` and `svcUnmapPhysicalMemory`; (d) `git -C reference/libnx rev-parse HEAD` equals the `libnx` revision in `dependencies.json`.
- [ ] **Step 3: Run** it. Expected: FAIL (ADR missing).
- [ ] **Step 4: Implement** the ADR fact table from spec findings 1-32. Use the spec's exact marks. Add a "Unverified before GO" section listing findings 4, 7, 9, 10 and 32 with the task that checks each one (Tasks 3, 11, 12, 13).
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
- [ ] **Step 5: Build the probe** in docker-dev. The `--source` value is a path relative to the `switch/` directory, so the full repo-relative path is `switch/probe/src`. Command: `docker --context docker-dev` is selected by the tool itself (`SIMS2_DOCKER_CONTEXT` overrides), so run `python3 tools/build_switch.py --source probe/src --target sims2_probe --output /tmp/switch-m2-probe`. Expected: `/tmp/switch-m2-probe/sims2_probe.nro` exists and two builds give the same SHA-256 (repeat the existing determinism check).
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
  /* OK if the window fits inside at least one of the count regions; count 0 -> OUTSIDE_REGION;
     NULL regions with count > 0 -> OUTSIDE_REGION. Returns the first non-OUTSIDE_REGION error
     (ZERO_SIZE, OVERFLOW) before scanning. */
  enum window_placement_result window_placement_check_any(struct address_range window,
                                                          const struct address_range *regions, size_t count);
  int window_ranges_overlap(struct address_range first, struct address_range second);
  ```
  `window_ranges_overlap` returns 1 for overlap, 0 for disjoint or touching ranges. Zero-size ranges never overlap.

- [ ] **Step 1: Write failing tests** `android/tools/window_placement_check.c`: window fully inside region -> OK; window ending exactly at region end -> OK; one byte past end -> OUTSIDE_REGION; start below region -> OUTSIDE_REGION; `size == 0` -> ZERO_SIZE; `base + size` wrapping past 2^64 -> OVERFLOW; the 4 GiB span `0x100000000` at `0x2000000000` inside a region `[0x2000000000, 0x2100000000)` -> OK. 0/1/many regions through `window_placement_check_any`: count 0 -> OUTSIDE_REGION; one region that fits -> OK; one that does not -> OUTSIDE_REGION; three regions where only the last fits -> OK; three where none fits -> OUTSIDE_REGION. Overlap: touching ranges -> 0, one-byte overlap -> 1, zero size -> 0. `tools/check_guest_mem_placement.py` compiles and runs it with host `cc`. Expected: FAIL.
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
- Produces, `switch/platform/guest_mem_switch.h`: `int guest_mem_switch_bind(const struct svc_port *port, size_t backing_pages);` (0, `-EINVAL` for NULL port or zero pages, `-ENOMEM` if the pool cannot be created). Bind takes NO base. `WINDOW_BASE` goes only to `guest_mem_reserve`. Fixed call order, pinned by the tests: `guest_mem_switch_bind(port, backing_pages)` then `guest_mem_reserve(WINDOW_BASE, 4 GiB)`, then commit, decommit, recommit, reset, `guest_mem_release`. `guest_mem_reserve` before bind returns NULL with `errno = EINVAL`; a second bind is rejected with `-EBUSY`.
- The seven functions of `android/host/guest_mem.h` are implemented as the header specifies, with no contract deviation: `guest_mem_reserve`, `guest_mem_commit`, `guest_mem_decommit`, `guest_mem_reset`, `guest_mem_release`, `guest_mem_map_file`, `guest_mem_page_size`. Behaviour the tests pin:
  - commit zero-fills (memset) each newly mapped page; commit of size 0 returns -1 with `errno = EINVAL` (a backend decision recorded in ADR 0002; the header does not specify it);
  - decommit unmaps and treats `-ENOENT` from the port as success (idempotent). A read of a decommitted page faults and Horizon has no fault handler, so the zero guarantee holds only after RECOMMIT (header: "reads zero once recommitted");
  - `guest_mem_reset` (header: zero committed pages and return their memory to the host, protection unchanged) is decommit then recommit of the same range with the same protection: the memory goes back through `unmap_pages`, the recommit memsets, so zero does not rely on zero-on-remap (finding 10). If the recommit fails after the unmap, reset returns -1 with `errno` set and the range stays decommitted (documented, tested);
  - commit failure from the port rolls back every page already mapped in that call, and returns -1 with `errno = ENOMEM`;
  - `map_file` with `shared != 0` returns -1 with `errno = EINVAL`; `GUEST_MEM_RX` and `GUEST_MEM_RWX` return -1 with `errno = ENOTSUP`. Module state is single-threaded in this spike.

- [ ] **Step 1: Write failing tests** `android/tools/guest_mem_switch_check.c` using a fake `svc_port` backed by a host buffer, a fail-after-N counter and a call log. Cases: commit 0 pages fails with `EINVAL`; commit 1 page; commit 4 pages; commit mid-range failure (fake fails on the 3rd map) rolls back the 2 already mapped pages (fake's mapped count returns to 0) and reports `ENOMEM`; decommit of an uncommitted range succeeds (ENOENT ignored); call-order test: bind, then `guest_mem_reserve(WINDOW_BASE, 4 GiB)` (the fake records that `reserve_va` got `WINDOW_BASE`), and reserve before bind fails with `EINVAL`; zero-after-decommit order test: commit, write `0xAB`, decommit (assert the fake saw `unmap_pages`, and that the test does NOT read the range here), recommit, then read and assert every byte is zero even though the fake buffer held `0xAB`; reset test: commit, write `0xAB`, reset, assert the call log is unmap then map over the same range, contents zero, protection unchanged, pool free count unchanged; reset recommit-failure test (fake fails the map after the unmap) returns -1 with `ENOMEM` and the range reads as decommitted (a second decommit still succeeds); `map_file` shared rejected; RX and RWX rejected; page size equals 4096; a commit that runs past the reservation end is rejected with `EINVAL`. `tools/check_guest_mem_switch.py` compiles and runs the test with host `cc`. Expected: FAIL.
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** `guest_mem_switch.c` on top of `page_pool.c` and the port. Validate arguments at function start. Propagate port errors as specific errno values; never swallow them.
- [ ] **Step 4: Run**, expect PASS.
- [ ] **Step 5: Commit** "Add Switch guest_mem backend over a svc port, host-tested".

### Task 7: libnx svc adapter compiles under devkitA64

**Files:**
- Create: `switch/platform/svc_port_libnx.c`, `tools/check_switch_m2_compile.py`

**Interfaces:**
- Produces: `const struct svc_port *svc_port_libnx(void);` returning a static port whose functions call `virtmemLock`, `virtmemAddReservation`, `virtmemRemoveReservation`, `svcMapPhysicalMemory`, `svcUnmapPhysicalMemory` and `svcSetMemoryPermission`. Each libnx `Result` is logged with its raw value (`R_VALUE`) and the operation name through `svcOutputDebugString` (the same channel as the markers, the one the runner watches), never stderr, before being converted to `-EIO`. Nothing is swallowed. Only this file includes libnx headers. The log line goes through an injectable `log_line(const char *)` function pointer so a host test can assert it.
- Consumes: the `docker-dev` context and `docker/switch` image (`tools/switch_toolchain.py` `require_docker`).

- [ ] **Step 1: Write failing check** `tools/check_switch_m2_compile.py`: (a) a host test (host `cc`, libnx faked by a stub header set under `android/tools/` test fixtures) asserts that a failing fake `svcMapPhysicalMemory` produces exactly one log line containing the operation name and the raw result in hex, delivered to the injected log function (the stand-in for `svcOutputDebugString`), and that the source file does not reference `stderr` or `fprintf`; (b) runs `docker --context docker-dev run --rm -v <repo>:/src:ro -v /tmp/switch-m2-compile:/out -e PATH=/opt/devkitpro/devkitA64/bin:/usr/bin:/bin <image> sh -c '...'` compiling `switch/platform/svc_port_libnx.c`, `switch/platform/guest_mem_switch.c`, `switch/platform/page_pool.c`, `switch/platform/window_placement.c` with `-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -O2 -Wall -Werror -D__SWITCH__ -I/opt/devkitpro/libnx/include -I/src/switch/platform`. Fails if any file is missing or compilation fails. Abort before docker if `require_docker` fails. Expected: FAIL (file missing).
- [ ] **Step 2: Run** it, expect FAIL.
- [ ] **Step 3: Implement** `svc_port_libnx.c`. Keep one `VirtmemReservation *` for the single M2 window; reject a second reservation with `-EBUSY`. `-Werror` must pass.
- [ ] **Step 4: Run**, expect PASS. Record the `aarch64-none-elf-gcc --version` line in ADR 0002.
- [ ] **Step 5: Commit** "Add libnx svc port adapter, compile-checked under devkitA64".

### Task 8: Compile real generated files with devkitA64 GCC, and the window exerciser

**Files:**
- Create: `tools/build_switch_generated.py`, `switch/gen_probe/window_exerciser.c`, `switch/gen_probe/window_exerciser.h`, `tools/check_switch_m2_generated.py`
- Modify: `docs/adr/0002-switch-m2-window-facts.md` ("Generated build measurements")

**Interfaces:**
- Produces: `python3 tools/build_switch_generated.py [--sample N | --all] [--generated-dir DIR] [--jobs J] [--cache-dir DIR] [--out DIR]`. It compiles `generated/**/*.c` inside the Docker toolchain image (`docker-dev`) with the recorded flags: `-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -specs=/opt/devkitpro/libnx/switch.specs -D__SWITCH__ -fno-strict-aliasing -fwrapv -fvisibility=hidden -ffp-contract=off -fno-math-errno -g0 -ffunction-sections -w -O2 -DRECOMP_GENERATED_CODE -DRECOMP_LOCAL_REGS -DRECOMP_PLAIN_MEMORY -I/src/android/runtime -I/opt/devkitpro/libnx/include`. Parallel jobs (default: CPU count, capped by an estimated 0.6 GB RSS per job against available RAM). Object cache keyed by SHA-256 of (source bytes, flag string, compiler version line); objects under `build/switch/gen/obj`, cache under `build/switch/gen/cache`, all git-ignored. `--generated-dir` defaults to `<parent of git rev-parse --git-common-dir>/generated` (the main checkout) and is bind-mounted read-only at `/src/generated` next to the read-only repo mount; the tool aborts before docker if the directory is missing or empty. It prints per-file wall time, peak RSS where available, and `.text` size, and a total. Pure helper functions (no docker): `cache_key(source_bytes, flags, compiler_version) -> str`, `build_command(source_path, flags) -> list[str]`, `select_sample(paths, count) -> list[str]` (deterministic: smallest, median, largest, then evenly spaced).
- Produces: `uint64_t window_exerciser_fill_and_sum(uintptr_t guest_va, size_t length);` (writes a fixed pattern through `ADDR(guest_va + i)` and returns the sum of the bytes read back; no game data; `RECOMP_GENERATED_CODE` defined, includes `android/runtime/recomp_types.h`).
- Consumes: measured facts (spec findings 29 and 30).

- [ ] **Step 1: Write failing check** `tools/check_switch_m2_generated.py`: (a) host unit tests for `cache_key` (same input same key; changed flag, changed source byte, changed compiler line each change the key), `build_command` (contains every flag above, the source path and `-c`), `select_sample` (count 3 returns smallest, median, largest of a fixture list; count larger than the list returns all; empty list raises); (b) the tool aborts with a clear message when `--generated-dir` is missing or empty, before any docker call (tested with a temporary empty directory); (c) docker-dev compile of `switch/gen_probe/window_exerciser.c` and `tools/build_switch_generated.py --sample 4` (the three measured files plus one more, 3 to 5 real files, never the whole set here) with zero compiler errors; then `aarch64-none-elf-nm -u` for each object, written to `build/switch/gen/undefined-sample.txt`. Expected: FAIL (tool missing).
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** the tool and the exerciser. How worktrees reach the data: read-only bind mount of the main checkout's `generated/` (see Global Constraints). Add no generated file to git; confirm with `git status --short` showing nothing under `generated/` or `build/`. Run an embedded-literal grep over the sampled generated files for `0x2000000000` and record the result (finding 15 follow-up). If `recomp_types.h` or a sampled file fails to compile under GCC, record the first error in ADR 0002 and stop: that is a spec NO-GO input, not something to patch in place.
- [ ] **Step 4: Run**, expect PASS. Record in ADR 0002 under "Generated build measurements": the exact command, measured wall time, peak RSS, `.text` size and object cache hit/miss counts for the sampled files, the `nm -u` list (VERIFIED-MEASURED) and, separately, the INFERRED full-build estimate (finding 31). Do not guess the allowlist yet.
- [ ] **Step 5: Commit** "Compile real generated code with devkitA64 and add the window exerciser" (tool, check and exerciser together; ADR update with the same commit).

### Task 9: Window self-test and marker

**Files:**
- Create: `switch/src/window_selftest.h`, `switch/src/window_selftest.c`, `android/tools/window_checksum_check.c`, `android/tools/window_selftest_check.c`, `tools/check_switch_m2_selftest.py`
- Modify: `switch/src/main.c` (keep the existing `SIMS2_SWITCH_BOOT_OK` line first; then call the self-test; print the result)

**Interfaces:**
- Produces: `uint64_t window_checksum(const uint8_t *data, size_t length);` (FNV-1a 64). `#define WINDOW_BASE 0x2000000000ull` in `window_selftest.h` (fixed; see Global Constraints). Dependencies injected so host tests need no Horizon:
  ```c
  struct selftest_deps {
      const struct svc_port *port;
      uint64_t (*fill_and_sum)(uintptr_t guest_va, size_t length); /* window_exerciser_fill_and_sum on device, a fake on host */
      void (*emit_line)(const char *line);                          /* svcOutputDebugString on device */
  };
  int window_selftest_run(const struct selftest_deps *deps); /* 0 or a stage code */
  ```
  Output lines: `SIMS2_SWITCH_WINDOW_OK <16 hex digits>` or `SIMS2_SWITCH_WINDOW_FAIL <stage name>`.
- Sequence (fixed in the code, in this order, call order pinned by tests): `guest_mem_switch_bind(port, backing_pages)` -> `guest_mem_reserve(WINDOW_BASE, 4 GiB)` -> commit 4 pages -> write the pattern through `fill_and_sum` -> read back and checksum -> decommit -> RECOMMIT the same 4 pages -> read and check every byte is zero (a read between decommit and recommit is never made: it would fault) -> write again and checksum -> reset (decommit then recommit inside the backend) -> check zero again -> decommit -> `guest_mem_release`. The window marker is the last line and is emitted only after the last step succeeds.

- [ ] **Step 1: Write failing tests**. (a) `android/tools/window_checksum_check.c`: FNV-1a of the empty input equals `0xcbf29ce484222325`; of `"a"` equals `0xaf63dc4c8601ec8c`; a corrupted byte changes the result. (b) `android/tools/window_selftest_check.c`, with a fake port that records the order of stage calls into a log and a fake `emit_line` that records output lines: on full success the call log equals exactly the sequence above (bind, reserve with `WINDOW_BASE`, commit, fill, decommit, commit, check-zero, ..., release), the recorded output is exactly one line, it is `SIMS2_SWITCH_WINDOW_OK <checksum>` and it is the last output; for each stage in turn the fake port or fake exerciser is made to fail at that stage (one run per stage, including reserve, commit, decommit, recommit, reset, release and a non-zero byte after recommit): the output is exactly one `SIMS2_SWITCH_WINDOW_FAIL <that stage name>` line, `SIMS2_SWITCH_WINDOW_OK` never appears, and no later stage call is made; a test pins that no zero-read is attempted between decommit and recommit. (c) `tools/check_switch_m2_selftest.py` compiles and runs both tests and asserts `main.c` contains `SIMS2_SWITCH_BOOT_OK` before any call to `window_selftest_run`. Expected: FAIL.
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** the checksum and the self-test. `main.c` builds `selftest_deps` from `svc_port_libnx()`, `window_exerciser_fill_and_sum` and a `svcOutputDebugString` writer. Each stage returns its own failure name.
- [ ] **Step 4: Run** the host checks and `python3 tools/build_switch.py --output /tmp/switch-m2-nro`, expect PASS and a built NRO.
- [ ] **Step 5: Commit** "Add window self-test that prints its marker only after the sequence".

### Task 10: Heartbeat loop for the soak

**Files:**
- Create: `switch/src/heartbeat.h`, `switch/src/heartbeat.c`, `android/tools/heartbeat_check.c`, `tools/check_switch_m2_heartbeat.py`
- Modify: `switch/src/main.c` (after a successful `window_selftest_run`, call `heartbeat_run`)

**Interfaces:**
- Produces, in `switch/src/heartbeat.c`: `size_t heartbeat_format_line(char *buffer, size_t capacity, uint32_t sequence);` writes exactly `SIMS2_SWITCH_HEARTBEAT <sequence>` (decimal sequence, starting at 1, no trailing newline; 0 on NULL buffer or too small capacity). `void heartbeat_run(const struct heartbeat_deps *deps, uint32_t count);` where `struct heartbeat_deps { void (*sleep_milliseconds)(uint32_t); void (*emit_line)(const char *); }`; it emits one line then calls `sleep_milliseconds(HEARTBEAT_INTERVAL_MS)` for each of `count` iterations; `HEARTBEAT_INTERVAL_MS` is fixed at 1000. On device `main.c` passes `count = UINT32_MAX` (runs until the emulator is stopped), `svcSleepThread` and `svcOutputDebugString`. 180 s at 1 s gives about 180 lines; the runner needs at least 162. It runs only after `SIMS2_SWITCH_WINDOW_OK` was emitted, and never after a `WINDOW_FAIL`.
- Consumes: the runner's `--soak` rule (Task 1).

- [ ] **Step 1: Write failing tests** `android/tools/heartbeat_check.c`: `heartbeat_format_line` for sequence 1 yields `SIMS2_SWITCH_HEARTBEAT 1`, for `UINT32_MAX` yields `SIMS2_SWITCH_HEARTBEAT 4294967295`, too-small capacity returns 0 without overflow, NULL buffer returns 0; with fake deps, `heartbeat_run(deps, 3)` emits sequences 1, 2, 3 in order and calls `sleep_milliseconds(1000)` three times; `heartbeat_run(deps, 0)` emits nothing. `tools/check_switch_m2_heartbeat.py` compiles and runs it with host `cc`, and asserts `main.c` calls `heartbeat_run` only after `window_selftest_run` returned 0 (source-order check and a guard on the return value). Expected: FAIL.
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** `heartbeat.c` and wire it into `main.c`.
- [ ] **Step 4: Run** the check and `python3 tools/build_switch.py --output /tmp/switch-m2-nro`, expect PASS.
- [ ] **Step 5: Commit** "Add heartbeat loop for the Switch soak".

### Task 11: Link the full real object set with host-runtime stubs and snapshot undefined symbols

**Files:**
- Modify: `switch/Makefile` (add `EXTRA_SOURCES` listing `switch/platform/{svc_port_libnx,guest_mem_switch,page_pool,window_placement}.c`, `switch/gen_probe/window_exerciser.c`, `switch/gen_probe/host_runtime_stubs.c`, `switch/src/window_selftest.c`, `switch/src/heartbeat.c`; add an `EXTRA_OBJECTS` list taking the objects from `build/switch/gen/obj`; add `-I` paths for `switch/platform`, `switch/gen_probe` and `android/runtime`)
- Create: `switch/gen_probe/host_runtime_stubs.c`, `switch/m2_undefined_symbols.txt`, `tools/check_switch_m2_link.py`
- Modify: `docs/adr/0002-switch-m2-window-facts.md` ("Link results")

**Interfaces:**
- Produces: `switch/gen_probe/host_runtime_stubs.c` defining the host-runtime symbols observed undefined in Task 8 (`g_m`, `g_x87`, `g_fp_bias`, `g_icall_trace`, `g_icall_from`, `recomp_yield_hook`, `void_lift_trap`, `void_resolve`, plus every other `android/runtime` extern the full set needs). Globals use the types from `android/runtime` headers; the functions trap (they call `svcBreak`), because M2 never executes generated code. They are stubs of host code that M3 replaces, not Switch forks of `android/host`.
- Produces: `python3 tools/check_switch_m2_link.py`: needs the full real object set from `python3 tools/build_switch_generated.py --all` (parallel, cached, about 5 minutes on 16 cores and about 10 GB RAM at 16 jobs, INFERRED), links the NRO in docker-dev, runs `aarch64-none-elf-nm -u` on the ELF and fails if (1) any undefined symbol starts with `void_`, `sub_` or `s2_` (cross-file generated references must all resolve; host-runtime functions must be defined by the stubs), or (2) the undefined list differs from `switch/m2_undefined_symbols.txt`.
- The undefined-symbol file is a SNAPSHOT of the observed `nm -u` list, not an allowlist of approved behaviour. Only the forbidden-prefix rule and the diff against the committed snapshot gate changes: a new undefined symbol makes the check red until someone deliberately updates the snapshot in a reviewed commit.
- Consumes: `build/switch/gen/obj` (local, git-ignored), the read-only `generated/` mount (Task 8).

- [ ] **Step 1: Write failing check** `tools/check_switch_m2_link.py`: fails if `switch/m2_undefined_symbols.txt` is missing; fails on any project-prefixed undefined symbol; fails when the observed list differs from the snapshot; aborts before the heavy build if the generated directory or docker is unusable. Add host unit tests of the comparison and prefix functions (fake `nm` output). Expected: FAIL (snapshot missing).
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** the stubs and Makefile change, build the full object set, link, run `nm -u` on the ELF and write the snapshot from the observed list. Keep only libnx, newlib and libgcc symbols, and justify each group in a comment at the top of the file. Record in ADR 0002 "Link results" (VERIFIED-MEASURED): total compile time and size of `build/switch/gen/obj`, the ELF and NRO sizes, whether the linker needed veneers or reported relocation overflow (`relocation truncated to fit` or `veneer` in the link output; finding 32), peak RAM, and the NRO load result in the emulator if the keys are available (EMULATOR-ONLY). If a relocation overflow cannot be resolved by `-Wl,--no-relax` or a linker script change, stop and record NO-GO input; do not edit generated code. If a `void_*` symbol is undefined, stop: the backend pulled in host runtime code or a stub is missing, which is a finding to record.
- [ ] **Step 4: Run** the link check and `python3 tools/check_switch_nro.py` (determinism), expect PASS. Confirm `git status --short` shows no generated file or object.
- [ ] **Step 5: Commit** "Link the full real generated set with host-runtime stubs and snapshot undefined symbols".

### Task 12: Emulator gate evidence (EMULATOR-ONLY)

**Files:**
- Modify: `docs/adr/0002-switch-m2-window-facts.md` (append the emulator results section), `tools/check_switch_m2_facts.py`

**Interfaces:**
- Consumes: `tools/run_switch_emulator.py` with `--marker SIMS2_SWITCH_WINDOW_OK`, `--log`, `--soak`; the heartbeat lines from Task 10.

- [ ] **Step 1: Write the expected-result check first**: extend `tools/check_switch_m2_facts.py` to require an "Emulator results (EMULATOR-ONLY)" heading in ADR 0002 with exactly four rows (runs 1 to 3 and the soak; each run uses a fresh `--root-data-dir`). Each row must carry a real exit code (an integer 0 to 4) and either a `SIMS2_SWITCH_WINDOW_OK <16 hex digits>` checksum line or the value `PASS` (for the soak, `PASS` plus the heartbeat count, at least 162). A row reading `NOT RUN` (for example `NOT RUN (keys not supplied)`), an empty cell, or an exit code other than 0 keeps the check RED. Add fixture tests: four complete rows pass; four rows where one says `NOT RUN (keys not supplied)` fail; a row without an exit code fails; a soak row with 100 heartbeats fails. Expected: FAIL (no section).
- [ ] **Step 2: Run** it, expect FAIL.
- [ ] **Step 3: Run** the emulator three times, each run with the owner's keys directory, `--timeout 240 --marker SIMS2_SWITCH_WINDOW_OK --log /tmp/switch-m2-emu/runN.log`. Then one soak: `--timeout 240 --marker SIMS2_SWITCH_WINDOW_OK --soak 180 --log /tmp/switch-m2-emu/soak.log`. Read only the `SIMS2_SWITCH_*` lines from each log. Do not read the keys directory.
- [ ] **Step 4: Record** the exit codes, the checksum lines and the soak heartbeat count in ADR 0002. If the keys are not supplied, record the rows as `NOT RUN (keys not supplied)`: the facts check then stays RED, which is the correct outcome (the emulator gate is not passed), and the final report states the gate as NOT RUN.
- [ ] **Step 5: Run** the facts check, expect PASS only when all four rows are real results. Commit "Record M2 emulator gate results (EMULATOR-ONLY)". If keys were not supplied, commit the rows and the red state is reported, not hidden: do not weaken the check.

### Task 13: Pre-registered hardware gate (owner-run)

**Files:**
- Create: `docs/adr/0003-switch-m2-hardware-gate.md`, `tools/check_switch_m2_hardware_gate.py`

**Interfaces:**
- Produces: `python3 tools/check_switch_m2_hardware_gate.py` (exit 0 only when ADR 0003 lists the pass criteria, the run-log template fields `nro_sha256`, `launch_path`, `applet_type`, `aslr`, `alias`, `system_resource_total`, `map_physical`, `window_marker`, `committed_bytes`, a "Hardware run procedure" section marked `PENDING OWNER`, and a result section marked `PENDING OWNER`).

- [ ] **Step 1: Write failing check**: the ADR must contain each field name above and the phrase `PENDING OWNER`, and a "Hardware run procedure" section; it must list the six GO criteria from the spec verbatim in meaning. Expected: FAIL.
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Write ADR 0003** with the pre-registered criteria written before any hardware run, and the hardware run procedure marked PENDING OWNER. The procedure lists what only the owner can fill in: how the NRO is launched as a title takeover (the host title, the NPDM involved, the Album R-launch path or another path), how SVC debug output is captured on hardware (the channel behind `svcOutputDebugString`), the order of runs (probe NRO, then the self-test NRO), the SHA-256 of each NRO recorded before launch, and the log files returned. The agent does not guess these. Record the base decision tree (spec, "Base-address decision tree"); state that `WINDOW_BASE` stays `0x2000000000` until the result is recorded and that a different base needs owner approval. State that the agent does not run the hardware gate.
- [ ] **Step 4: Run**, expect PASS.
- [ ] **Step 5: Commit** "Pre-register the Switch M2 hardware gate".

### Task 14: Docs, indexes and the plan link

**Files:**
- Modify: `docs/sot/switch.md` (M2 status, commands for the new checks, known gaps), `docs/adr/README.md` (index entries for 0002 and 0003), `docs/README.md` (the plan and spec links)

**Interfaces:**
- Consumes: `tools/check_switch_docs.py` (requires the strings it lists in `docs/sot/switch.md`, and every link in the indexes to resolve).

- [ ] **Step 1: Write failing check**: add to `tools/check_switch_docs.py` the requirement that `docs/README.md` links `2026-12-04-switch-m2-spike.md` and `2026-12-04-switch-m2-spike-design.md`, and that `docs/adr/README.md` links `0002-switch-m2-window-facts.md` and `0003-switch-m2-hardware-gate.md`. Expected: FAIL for the ADR index (the two `docs/README.md` links were added with the spec and plan commits and already pass; the check pins them so they cannot be dropped).
- [ ] **Step 2: Run** `python3 tools/check_switch_docs.py`, expect FAIL.
- [ ] **Step 3: Add the links** in `docs/adr/README.md` (entries for 0002 and 0003) and confirm `docs/README.md` lists both M2 links; if either is missing, add the line in this step. This step owns the `docs/README.md` links so the docs check can pass.
- [ ] **Step 4: Update** `docs/sot/switch.md`. Say "M2 spike, not playable" and label every emulator result EMULATOR-ONLY. Keep the required strings (`VOID_GUEST_BASE`, `guest_mem`, `page_pool`, `title-takeover`, `NOT verified`, `third-party`, and the Android behaviour-change lines).
- [ ] **Step 5: Run** `python3 tools/check_switch_docs.py` and `python3 tools/check_switch_all.py`, expect PASS (Docker-dependent checks reported as SKIPPED with a reason if Docker is unavailable).
- [ ] **Step 6: Commit** "Document the M2 spike status and link the plan".

---

## Self-Review
- Spec coverage: intent and goals map to Tasks 2-12. Anti-goals are enforced by the constraint that no `android/` file changes (Review Focus) and that generated code is never committed. The three gates map to host (Tasks 1, 4, 5, 6, 9, 10), emulator (Tasks 3, 12) and hardware (Task 13). The go/no-go is in the spec. Fallbacks B and C are decision-tree items with owner approval (spec), not plan tasks; the plan stops at the probe result.
- Verified facts used in signatures: `guest_mem.h` (seven functions including `guest_mem_reset`, whose contract is honoured by decommit then recommit), `page_pool.h` signatures, `run_switch_emulator.py` exit codes and `watch`, `virtmemAddReservation` (bookkeeping, needs lock), `svcMapPhysicalMemory(void *, u64)`, `svcUnmapPhysicalMemory`, `appletGetAppletType`, `R_VALUE`.
- Unverified facts are checked, not assumed: findings 4, 7, 9, 10 and 32 are checked by Tasks 3, 11, 12 and 13. Finding 16 (GCC on generated code) is measured for 3 files and re-checked by Tasks 8 (3 to 5 files) and 11 (full set).
- Deliberately deferred to M3 with reasons: per-file compile sweep of `android/host` and `android/render` (the M2 slice does not link them; host-runtime symbols are stubs), Android-only exclusion filter, ENOSYS stub for the host layer, `reference/mojoshader` init (renderer only).
- Placeholders: none left. The probe's exact layout and the svc port's internal state are left to the builder (spec "Left to the builder"); the heartbeat interval (1000 ms) and line format are fixed in Task 10.
