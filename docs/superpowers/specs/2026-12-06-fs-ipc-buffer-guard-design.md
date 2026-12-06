# Switch FS IPC buffer guard design (2026-12-06)

Status: approved by the owner's standing instruction ("Não quero corrigir ams.mitm, quero corrigir o jogo
para que ams.mitm não quebre", "O problema está em nosso código, não no título. Continue o raciocínio e
correção do nosso port."). Console behaviour after this change is UNVERIFIED until the owner runs it.

## Intent

Every console run of the NRO ends with the Atmosphère fatal screen `ams.mitm`, `std::abort() called (0xffe)`.
Fix the cause inside our port so ams.mitm is never driven into that abort. Nothing in ams.mitm, the CFW or
the launch title is changed.

## Evidence

Established (sources in `tmp/atmosphere-research`, console report `hw-run-20261206-005609`):

- The AFE2 report and the disassembly of the console's ams.mitm (CNX 23.5.0-3) put the abort in
  `ServerManagerBase::ProcessForSession` on a thread of the **fs_mitm** server manager: `ReceiveRequest`
  (`svc::ReplyAndReceive`) returned `ResultCancelled` and `R_ABORT_UNLESS` aborted. The code is stock
  libstratosphere/mesosphere.
- Mesosphere: when mapping a request's A/B/W buffers fails in the **server's** receive, the client gets the
  error (here `0xD401` InvalidCurrentMemory) and the server thread gets `NotFound`, so it waits again for a
  request that no longer exists. A pending cancel flag on that thread (routine: `NotifyAndWakeupThread`
  cancels the waiter of a multi-wait shared by 5 threads) turns that wait into `Cancelled`.
- libnx converts `fsp-srv` to a domain (`reference/libnx/nx/source/services/fs.c:81`), so every `IFile`
  read/write of our process is received by fs_mitm, not by `fs`.
- The guest window is built from code memory (`MapOwner`, state CodeOut `0x15`, no IPC permission;
  `SIMS2_SWITCH_TRACE query view-page ... type=15`). `android/host/files.c` (lines 1403, 1451, 1456, 1530,
  1532, 2388) and `zipmount.c` hand window pointers to `read`/`pread`/`write`/`pwrite`, which reach
  `fsFileRead`/`fsFileWrite` with a map-alias buffer inside the window.
- Emulator job `20261206-003321-578344`: 253 008 `SendSyncRequest() = InvalidCurrentMemory` (the job log holds the
  run twice, 253 008 + 253 010, so `grep -c` over the whole file says 506 018, which is wrong; count one part, see
  `docs/sot/test-queue.md`), the first one 6.2 s after `HEARTBEAT 1`. The first 655 are all on game thread 48. libnx hides each one by retrying through
  `fsdev_read_safe`/`fsdev_write_safe`, so the game never sees an error.

UNVERIFIED on hardware: that these failed receives are what aborts ams.mitm. Every other port that uses the
same launch title keeps IPC buffers in heap, stack or `.bss`.

## Goals, non-goals

- Goal: no IPC request of our process names a window address in an A, B or W buffer.
- Goal: file data keeps flowing (reads and writes into the window), now through a host bounce buffer.
- Goal: the next console log proves whether the guard ran (`SIMS2_SWITCH_IPC_GUARD` line in the heartbeat).
- Non-goal: changing ams.mitm, Atmosphère configuration, the launch title, or shared Android host code.
- Non-goal: claiming the abort is gone before a console run shows it.

## Approaches

| | Approach | Verdict |
|---|---|---|
| A | Wrap the libnx boundary at link time: `--wrap=fsFileRead`, `--wrap=fsFileWrite` (bounce) and `--wrap=svcSendSyncRequest` (safety net) | **chosen**: one choke point for read, pread, fread, zip and any later caller; no `#ifdef` in shared Android code |
| B | Route each direct `GPTR` call in `android/host/files.c` and `zipmount.c` through a bounce | rejected: six call sites today, silently wrong again with the next one; stdio and readv are missed |
| C | Make the window IPC-capable | rejected: CodeOut is fixed by the kernel and no svc changes the state |
| D | Wrap newlib `read`/`write`/`pread`/`pwrite` | rejected: misses `readv` and any direct `fsFile*` caller; fsdev's own retry would still send the failing request first |

## Design

- `switch/runtime/switch_ipc_guard.[ch]` (pure C, host-tested): `ipc_guard_overlaps` (window predicate),
  `ipc_guard_read` / `ipc_guard_write` (chunked copy through a bounce, short-read and error aware), thread-safe
  counters and the `SIMS2_SWITCH_IPC_GUARD` line formatter.
- `switch/runtime/switch_ipc_guard_libnx.c`: `__wrap_fsFileRead`, `__wrap_fsFileWrite` (bounce only when the
  buffer overlaps the window, one 64 KiB `.bss` bounce under a mutex) and `__wrap_svcSendSyncRequest` (parses the
  request in the TLS buffer with libnx's `hipcParseRequest`; if any A/B/W buffer overlaps the window it returns
  `0xD401` without sending, which is exactly the client-visible verdict the kernel would give, minus the
  damage to the server). X (pointer) descriptors are copied by the kernel and stay allowed.
- Window = `[g_void_guest_base, g_void_guest_base + VOID_GUEST_SPAN)`; an unset base disables the guard.
- `switch/Makefile`: the three `--wrap` flags next to `--wrap=fatalThrow` (M3 link only).
- `switch/m3/src/main.c`: one more heartbeat line, `SIMS2_SWITCH_IPC_GUARD tick=T bounced=N bytes=B refused=R
  first_cmd=.. first_addr=.. first_size=..` (`tick` = `armGetSystemTick()`).

## Verification

1. RED then GREEN: `python3 tools/check_switch_ipc_guard.py` (host unit test of the core plus wiring checks).
2. `python3 tools/check_switch_all.py` and the test-queue `build_nro` job.
3. Emulator proxy (EMULATOR-ONLY): the same run that logged 253 008 `InvalidCurrentMemory` must log 0 and a
   `bounced>0` guard line.
4. Console (owner): move the old fatal reports and logs aside, run from the same title, collect `sims2-log.txt` and
   the new report. With the guard in place a window request never reaches fs_mitm, so any fatal means window I/O
   is not the (only) trigger, whatever else the log says:

   | last `bounced` | ams.mitm fatal | meaning |
   |---|---|---|
   | > 0 | none | supports the cause: the guard ran and nothing aborted |
   | > 0 | yes | refuted as the (only) trigger: the guard ran and the abort remains; next is the staged bisect |
   | 0 | yes | refuted for that run: the process died before any window I/O |
   | 0 | none | inconclusive: no window I/O happened yet |

   The report file name is the system tick at the abort; the guard line carries `tick=` from the same counter.

## Risks

- The bounce is 64 KiB: big reads cost more IPC round trips (SD bandwidth dominates; measured only in the
  emulator).
- The safety net trusts libnx's parser; it never refuses a request that has no window buffer.
