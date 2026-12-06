# Switch FS IPC buffer guard Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** No IPC request of the Switch NRO names a guest-window (code-memory) address in an A/B/W buffer.

**Architecture:** A pure C core (window predicate, chunked bounce read/write, counters) plus a libnx glue file that
`--wrap`s `fsFileRead`, `fsFileWrite` and `svcSendSyncRequest` at link time.

**Tech Stack:** C11, libnx (devkitA64 image), host `cc` for the unit test, Python check scripts.

**Spec:** `docs/superpowers/specs/2026-12-06-fs-ipc-buffer-guard-design.md`

## Global Constraints

- Hardware claims stay UNVERIFIED until a console run; emulator evidence is labelled EMULATOR-ONLY.
- No change to shared Android host code (`android/host/*`) and none to ams.mitm.
- Never commit keys, firmware, `.nro`, game data. New tracked paths must pass `git check-ignore`.
- Commits end with the Co-Authored-By and Claude-Session trailers.

## Review Focus

- A buffer that starts outside the window and ends inside it must be bounced (partial overlap, adjacent ranges do not count).
- A read past end-of-file must return the short count with result 0, and a zero-length call must send nothing.
- A read error after some chunks must report the bytes already copied.
- Two threads must never share the bounce (the glue holds one mutex around every bounce use).
- The safety net must never refuse a request that has only X descriptors or no window buffer.

---

### Task 1: Pure core `switch_ipc_guard`

**Files:**
- Create: `switch/tests/ipc_guard.c`, `tools/check_switch_ipc_guard.py`
- Create: `switch/runtime/switch_ipc_guard.h`, `switch/runtime/switch_ipc_guard.c`

**Interfaces:**
- Produces: `ipc_guard_overlaps`, `ipc_guard_read`, `ipc_guard_write`, `ipc_guard_note_bounced`,
  `ipc_guard_note_refused`, `ipc_guard_format`, `struct ipc_guard_window`, `struct ipc_guard_stats`,
  `IPC_GUARD_BOUNCE_BYTES`, `IPC_GUARD_RESULT_INVALID_CURRENT_MEMORY`, `IPC_GUARD_RESULT_BAD_ARGUMENT`.

- [ ] **Step 1: Write the failing test** `switch/tests/ipc_guard.c` (overlap table, chunking, EOF, errors, counters) and `tools/check_switch_ipc_guard.py` (compile + run it).
- [ ] **Step 2: Run `python3 tools/check_switch_ipc_guard.py`; expect FAIL (header missing). Record RED.**
- [ ] **Step 3: Implement the core in `switch/runtime/switch_ipc_guard.[ch]`.**
- [ ] **Step 4: Run the check; expect PASS. Record GREEN.**
- [ ] **Step 5: Commit.**

### Task 2: libnx glue, link flags, heartbeat

**Files:**
- Create: `switch/runtime/switch_ipc_guard_libnx.c`
- Modify: `switch/Makefile` (three `--wrap` flags), `switch/m3/src/main.c` (heartbeat line), `switch/m3_compile_sweep.json` (two new sources), `tools/check_switch_ipc_guard.py` (wiring checks)

**Interfaces:**
- Consumes: Task 1 core; `g_void_guest_base` (`switch/platform/guest_base.h`), `VOID_GUEST_SPAN` (`android/runtime/recomp_types.h`).
- Produces: `size_t switch_ipc_guard_format(char *out, size_t capacity)` for the heartbeat.

- [ ] **Step 1: Extend the check with wiring assertions (wrap flags, `__wrap_*` definitions calling `__real_*`, mutex around the bounce, heartbeat line, sweep snapshot entries); run it; expect FAIL. Record RED.**
- [ ] **Step 2: Implement the glue, the Makefile flags, the heartbeat line and the snapshot entries.**
- [ ] **Step 3: Run the check; expect PASS. Record GREEN.**
- [ ] **Step 4: Commit.**

### Task 3: Docs

**Files:**
- Modify: `docs/sot/switch.md`, `docs/adr/0004-switch-m3-host-runtime-facts.md`, `docs/sot/switch-android-parity.md`, `docs/README.md`

- [ ] **Step 1: Document the guard, the evidence and the UNVERIFIED status; link spec and plan from `docs/README.md`.**
- [ ] **Step 2: Run `python3 tools/check_switch_docs.py`; expect PASS.**
- [ ] **Step 3: Commit.**

### Task 4: Verify and hand over

- [ ] **Step 1: `python3 tools/check_switch_all.py` (queue `check_all` job), expect PASS.**
- [ ] **Step 2: Queue `build_nro`, then an emulator run on the `noaudio` sdmc alias; count `InvalidCurrentMemory` (expect 0) and read the `SIMS2_SWITCH_IPC_GUARD` line (expect `bounced>0`). EMULATOR-ONLY.**
- [ ] **Step 3: Merge with `--no-ff` into `main`, remove the worktree, package the console kit and tell the owner how to collect logs (`python3 tools/collect_hw_logs.py --sd <mounted_sd_root>`).**
