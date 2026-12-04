# Nintendo Switch M2 spike: guest window and generated-code link (design)

Status: **spike design, draft for owner review**. Date: 2026-12-04.
Parent spec: [Nintendo Switch port design](2026-12-03-nintendo-switch-port-design.md) (M2 milestone).
Companion plan: [M2 spike implementation plan](../plans/2026-12-04-switch-m2-spike.md).

M2 is a **spike, not a playable build**. Nothing in this document claims that the Switch
target runs the game, renders, or has passed any hardware gate. No hardware run has been made.
The M2 verdict is blocked on an owner-run hardware gate (see Go/no-go).

## Intent
Answer the one question that can kill the Switch port early: can the 4 GiB guest window at
`VOID_GUEST_BASE = 0x2000000000` be reserved, committed, decommitted and reset on Horizon
title takeover through libnx supervisor calls (svc), with the generated C linking and running
against it? M2 answers that question with the smallest code that can be shown to work.

## Goals
- A host-tested Switch backend behind the existing `android/host/guest_mem.h` contract,
  driven through a small svc port so the logic runs without devkitA64.
- A pure placement validator for the window against the ASLR and Alias regions.
- A probe NRO that reports the Horizon regions and tries the window, to settle the base-address facts.
- The REAL lifter output (`generated/`, local and git-ignored, never committed) compiled with devkitA64
  GCC through a repo tool, then linked with host-runtime stubs against an undefined-symbol allowlist
  snapshot. A tiny synthetic window exerciser (`ADDR()` writes, no game data) drives the self-test.
- A self-test that prints `SIMS2_SWITCH_WINDOW_OK <checksum>` only after commit, write,
  readback and checksum inside the window succeed.
- Evidence labelled by gate: host-testable, emulator-only, hardware-only.

## Non-goals
- Renderer, audio, input, storage, menu or any gameplay (M3 to M5).
- The per-file host compile sweep of `android/host` and `android/render` (deferred to M3; see Grafts).
- Shipping or committing game data, keys, firmware, the original EXE, or any generated file.
- Making the emulator the source of truth for memory behaviour.

## Anti-goals
- A Switch fork of `android/host` or `android/render`.
- Any change to the shared runtime header (`android/runtime/recomp_types.h`) in the default path.
  A header change is an owner-approved fallback only.
- Any change that alters Android or desktop preprocessed output.
- Reading or printing `prod.keys`, firmware, or `tmp/The-Sims-2-apkvision.zip` contents.
- Committing anything under `generated/` or `build/`. The `.gitignore` allowlist permits `docs/**/*.md`
  and the listed source types only; generated C and objects stay local.

## Constraints
- The main checkout is read-only for the spike. All work happens in the `switch-m2` worktree.
- Generated code lives only in the MAIN checkout (`generated/`, 519 MB, git-ignored). Worktrees reach it
  through a read-only docker bind mount of the main checkout's `generated/` at `/src/generated`
  (primary; `tools/build_switch_generated.py --generated-dir`, default resolved from
  `git rev-parse --git-common-dir`). A git-ignored `generated` symlink in the worktree is allowed for
  host-side inspection only; it is never mounted (a symlink dangles inside the container). No generated
  file is ever committed.
- Memory budget: the 4 GiB guest window is virtual address space only. Demand-committed memory must fit
  the ~3.2 GB application budget (INFERRED, nx-hbloader v2.0.0 figure; untested) minus the ~110-125 MB
  of generated `.text` (INFERRED; code size counts against application memory).
- Compiles and runs happen in Docker (`docker-dev` context), repo mounted read-only, outputs
  under `/tmp/switch-m2-*`. Images are pinned by digest (`docker/switch`).
- Full-memory title takeover is the only supported launch mode (owner decision, parent spec).
- Checks are discovered by `tools/check_switch_all.py` by name pattern (`check_switch_*.py`,
  `check_platform_*.py`, `check_guest_mem*.py`, `check_page_pool.py`). New checks must match a pattern.
- Host C probes live in `android/tools/*_check.c` (existing convention, e.g. `page_pool_check.c`).
- Object Calisthenics and fail-fast rules from the user's global instructions apply to new C and Python.

## Recon findings

Marks: **VERIFIED-HDR** (read in the pinned headers in this session), **VERIFIED-SRC** (read in repo
or libnx source this session), **VERIFIED-RECON** (primary doc or source read by the recon, not
re-read here), **INFERRED** (reasoned from verified facts, not checked), **UNVERIFIED** (not checked;
must be verified before it is relied on).

| # | Finding | Mark | Source |
|---|---|---|---|
| 1 | The name `virtmemReserve` is not declared in the pinned libnx. The API is `virtmemAddReservation(void *mem, size_t size)`, returning `VirtmemReservation *`, with `virtmemRemoveReservation` and `virtmemFindAslr`. `virtmemAddReservation` makes no svc call: it appends `[mem, mem+size)` to libnx's own list so libnx's allocator skips that range. It returns NULL unless `virtmemLock` is held by the caller. A non-NULL result proves nothing about kernel placement. | VERIFIED-HDR and VERIFIED-SRC | `reference/libnx/nx/include/switch/kernel/virtmem.h:26,54,61`; `reference/libnx/nx/source/kernel/virtmem.c:232-245`; grep for `virtmemReserve` in `reference/libnx/nx` found nothing |
| 2 | `svcMapPhysicalMemory(void *address, u64 size)` and `svcUnmapPhysicalMemory(void *address, u64 size)` exist (`[3.0.0+]`). | VERIFIED-HDR | `svc.h:881,888` |
| 3 | `InfoType_SystemResourceSizeTotal` exists (`[3.0.0+]`). No libnx source sets a SystemResource size, so the NRO's pool size is not controlled by the NRO. | VERIFIED-HDR (enum); VERIFIED-SRC (no setter found in `reference/libnx/nx`) | `svc.h:201`; grep |
| 4 | Where the SystemResource size and address width come from. The most likely source is the host title's NPDM, not the NRO. | INFERRED | Not checked |
| 5 | libnx reads the Alias region at startup and subtracts `AliasRegionExtraSize`. | VERIFIED-SRC | `reference/libnx/nx/source/kernel/virtmem.c:157-167` |
| 6 | The 36-bit ASLR fallback ends at `0x1000000000`, below the window base `0x2000000000`. | VERIFIED-RECON | `virtmem.c` fallback (recon read) |
| 7 | Whether `0x2000000000` lies inside the 39-bit ASLR region, and inside the Alias region, on the target firmware. | UNVERIFIED | No primary source read; switchbrew Memory_layout 2.0.0+ numbers not fetched |
| 8 | `svcMapMemory` cannot back the window (2.0.0+ destination limited to the Stack region). | VERIFIED-RECON | switchbrew SVC page, fetched by recon; not re-read here |
| 9 | `svcMapPhysicalMemory` can map pages at a chosen address only inside the Alias range, 4 KiB aligned, drawing SystemResource. | VERIFIED-RECON for the restrictions; UNVERIFIED that the Alias range reaches the window | switchbrew SVC page (recon) |
| 10 | Whether a remapped page reads zero, and whether the default permission of mapped pages is RW. | UNVERIFIED | Not checked |
| 11 | No svc maps a file. File views must become read-into-committed-pages copies. | INFERRED | Absence in `svc.h` list |
| 12 | `svcSetMemoryPermission` cannot express RX or W-only and does not free backing. | VERIFIED-RECON (svc semantics); INFERRED (no page-discard svc) | recon |
| 13 | `VOID_GUEST_BASE` is `#ifndef`-guarded (on aarch64). A Switch build can override it with `-D` without editing the shared header. | VERIFIED-HDR | `android/runtime/recomp_types.h:43-46` |
| 14 | `ADDR(va)` is `(uintptr_t)(uint32_t)(va) + (uintptr_t)VOID_GUEST_BASE`, a compile-time constant. A runtime base needs a per-access global load and a header change. | VERIFIED-HDR | `recomp_types.h:290` |
| 15 | The lifter tools (`tools/liftlib.py`, `tools/lift_sims2.py`) contain no literal `0x2000000000` and no `VOID_GUEST_BASE`. Several `tools/check_*.py` harnesses hard-code `0x2000000000` as a host test base. `generated/` now exists in the main checkout (finding 29); an embedded-literal grep of it is a Task 8 step. | VERIFIED-SRC (tools); UNVERIFIED (generated output literal grep) | grep of `tools/` |
| 16 | Generated code uses GNU-compatible constructs (`__builtin_expect`, statement expressions, `__attribute__`, labels and goto, setjmp), with no x86 intrinsics or inline asm. GCC compilation of 3 real generated files succeeded (finding 30); the full set is not yet compiled. | VERIFIED-RECON (grep); VERIFIED-MEASURED (3 files); UNVERIFIED (full set) | recon grep of `recomp_types.h` and `recomp_sse_ext.h` |
| 17 | The generated runtime uses no thread-local storage. | VERIFIED-RECON | grep of `android/runtime` and `memory.c` |
| 18 | `switch/platform/page_pool.h` says the M2 backend drives `svcMapMemory`. That conflicts with finding 8. The comment must change to `svcMapPhysicalMemory`. | VERIFIED-HDR | `page_pool.h` lines 5-8 |
| 19 | `android/host/guest_mem.h` declares `guest_mem_reset`. The M0-M1 plan's interface list omits it; the header is authoritative. | VERIFIED-HDR | `guest_mem.h` |
| 20 | Runner exit codes: 0 marker, 2 invalid input, 3 timeout, 4 emulator exited without marker. `watch(process, timeout)` is a pure stream reader and can be tested with a fake process. | VERIFIED-SRC | `tools/run_switch_emulator.py:22-25,66-80` |
| 21 | Exit 4 has never been reproduced end to end. | VERIFIED-SRC (ADR 0001 "Unverified") | `docs/adr/0001-switch-emulator-acceptance.md` |
| 22 | The current NRO prints `SIMS2_SWITCH_BOOT_OK` from `main()` before any window code runs, so it proves boot and the SVC log channel only. | VERIFIED-SRC | `switch/src/main.c` |
| 23 | The emulator runs in Ryujinx `SoftwarePageTable` mode. Its svc fidelity (`svcMapPhysicalMemory`, virtmem placement, ASLR, `0x2000000000`) is unverified. | VERIFIED-SRC (mode); UNVERIFIED (fidelity) | ADR 0001; `tools/run_switch_emulator.py` |
| 24 | `reference/libnx` is pinned at `7644c9b2`, which is tag `v4.12.0` in the main checkout (`git describe --tags`). The earlier recon reading of `v4.10.0-12` is not reproduced here; it is treated as a checkout or tag artifact (INFERRED). The worktree's `reference/libnx` is not initialised; it is a committed submodule already approved and merged to main, so initialising it in the worktree needs no new approval. | VERIFIED-SRC (pin and tag); INFERRED (cause of the earlier reading) | `dependencies.json`; `git -C reference/libnx describe --tags` |
| 25 | `reference/mojoshader` is not initialised in the main checkout. Its 25 dependent files are an M3 concern, not M2. | VERIFIED-SRC | `git submodule status` (leading `-`) |
| 26 | Compile recon: 37 of 77 host and render sources compile clean with stub headers; 40 fail on POSIX, dl, signal, unwind, Android, Vulkan and Linux-only APIs. Those counts are the M3 backlog. | VERIFIED-RECON (stub run, no link) | recon logs in `/tmp/switch-m2-recon-compile` (ephemeral, not committed) |
| 27 | The M2 slice does not compile or link `android/host` or `android/render`; the host runtime globals and functions that generated code needs are provided as stubs (Task 11). | VERIFIED-SRC (scope of the plan) | plan Tasks 1-14 |
| 28 | The owner supplied the original EXE and `ijl15.dll` (`original/Sims2EP9.exe`, SHA-256 verified); the lifter has produced `generated/` from them. M2 never reads the EXE itself. | VERIFIED-RECON | owner-supplied, hashes checked by the controller |
| 29 | `generated/` in the main checkout: 434 `.c` files in `sims2-x86` (~489 MB), plus `dispatch/` (3.8 MB) and `ijl15-x86/` (8.6 MB); 519 MB total; local and git-ignored. | VERIFIED-MEASURED | `/tmp/switch-gen-measure/REPORT.md` (ephemeral) |
| 30 | devkitA64 GCC 15.2.0 compiled 3 sampled real generated files (150 KB, 1.1 MB, 2.7 MB) with no errors and no clang-isms, using the Android `GENERATED_FLAGS` translated for GCC (`-fno-strict-aliasing -fwrapv -ffp-contract=off -fno-math-errno -fvisibility=hidden -ffunction-sections -O2 -w -DRECOMP_GENERATED_CODE -DRECOMP_LOCAL_REGS -DRECOMP_PLAIN_MEMORY -Iandroid/runtime` plus `-fPIE -mtp=soft -march=armv8-a+crc+crypto -mtune=cortex-a57 -specs=switch.specs -D__SWITCH__`). Undefined symbols seen: `sub_*`, host globals (`g_m g_x87 g_fp_bias g_icall_trace g_icall_from recomp_yield_hook`), `void_lift_trap`, `void_resolve`, `memset`. | VERIFIED-MEASURED (3 of 434 files) | same report, `run.sh` |
| 31 | Full build estimate: ~3400 CPU-s (~5 min on 16 cores, ~10 GB RAM at 16 jobs); `.text` ~110-125 MB; data and bss ~5 MB. | INFERRED (extrapolated from 3 samples) | same report |
| 32 | AArch64 direct branches reach +-128 MB, so a ~125 MB `.text` may need linker veneers; not tested. An NRO this large is plausible only in application / title-takeover mode (nx-hbloader v2.0.0 ~3.2 GB; library applet ~442 MB), and code size counts against application memory. | INFERRED; UNVERIFIED (veneers, loader limits) | not checked |

Open items that block any GO: findings 4, 7, 9, 10 and 32. The plan checks them in Tasks 2, 3, 11 (veneers, link), 12 and 13.

## Approaches considered

Three designs were drafted and scored 1 to 10 by three judge lenses (placement and commit risk;
gate honesty and reliance on unverified facts; reviewable, atomic, TDD-able tasks).

| Design | Lens 1 | Lens 2 | Lens 3 | Total |
|---|---|---|---|---|
| A. Memory-first: backend, placement validator, probe, then hardware gate | 7 | 8 | 7 | 22 |
| B. Compile-first: host runtime compiles and links, memory backend in a second half | 4 | 7 | 5 | 16 |
| C. Vertical slice: probe first, host-tested backend, synthetic unit, marker, gates | 8 | 7 | 8 | **23** |

**Winner: C, the vertical slice.** It runs the cheapest decisive probe first, compiles the
real generated code early (GCC question, now answered for 3 files), and keeps a pre-approved fallback (C-b below) for a
failed placement. The margin over A is one point, so the grafts from A and B are part of the design,
not optional extras.

Why not B: it defers the memory question to a second half, so a placement failure would be found
only after the 40-file host sweep was done. Its sweep and Android-only exclusion are real work, but
they are M3 work and would make M2 large.

Why not A as the lead: its backend tasks land before the placement probe, so a probe failure could
invalidate finished work. Its validator, fake-svc tests and leak check are kept as grafts.

### Grafts taken into the winner
- From A: the pure placement validator (overflow, overlap, zero size, boundaries); fake-svc tests for
  mid-range rollback, idempotent ENOENT decommit, zero-fill and RX/RWX rejection; a 1000-cycle leak
  check; SHA-256 recorded with each hardware run.
- From B: the exit-class taxonomy (marker, timeout, exited-without-marker, crash) with the exit-4 path
  reproduced on purpose; the rule that the window marker must not print before the sequence completes;
  an undefined-symbol check on the link (`nm -u`), with a snapshot written from the observed list.
- From C: the probe NRO first; the heartbeat line for the soak. The synthetic unit is reduced to a window exerciser because the real generated code is now available (findings 29-30).
- Deferred to M3 (reason: the M2 slice does not link `android/host`): the per-file compile sweep,
  the Android-only exclusion filter, the ENOSYS stub for the whole host layer, and the mojoshader init.

## Chosen design

```
probe (EMULATOR + HARDWARE)        switch/probe/          svcGetInfo regions, virtmemAddReservation, one svcMapPhysicalMemory page
        |
placement validator (host)         switch/platform/window_placement.[ch]
        |
page pool (host, existing)         switch/platform/page_pool.[ch]  (comment fixed, 1000-cycle leak test)
        |
guest_mem backend (host)           switch/platform/guest_mem_switch.[ch] over struct svc_port
        |  implements android/host/guest_mem.h, all seven functions (see Contract conformance)
svc adapter (devkitA64 compile)    switch/platform/svc_port_libnx.c   the only file that includes libnx
        |
real generated code (devkitA64)    tools/build_switch_generated.py    generated/**/*.c -> build/switch/gen (local, never committed)
window exerciser (devkitA64)       switch/gen_probe/                  ADDR() writes, no game data
        |
window self-test + NRO             switch/src/window_selftest.[ch], main.c
        |  BOOT_OK (existing), then WINDOW_OK <checksum> or WINDOW_FAIL <stage>
heartbeat loop                     switch/src/heartbeat.[ch]          SIMS2_SWITCH_HEARTBEAT <n> every 1 s after WINDOW_OK
emulator gate and hardware gate    tools/run_switch_emulator.py, docs/adr/0003
```

### Interfaces (the plan fixes exact names)
- `svc_port` (new, `switch/platform/svc_port.h`): a struct of function pointers, so the backend can be
  driven by a fake in host tests. Operations: reserve a VA range at `want` or any address, release it,
  map N physical pages at an address, unmap them, and optionally set RW. Each returns 0 or `-errno`.
- `window_placement` (new): a range struct plus a placement check that returns a specific enum
  (ok, zero size, overflow, outside region, overlaps). Pure, no svc calls.
- `guest_mem_switch` (new): implements the seven functions in `android/host/guest_mem.h`. It takes the
  port and a backing page count through `guest_mem_switch_bind(port, backing_pages)`, which carries no
  base. The base is passed only to `guest_mem_reserve`. Fixed call order, pinned by tests:
  `guest_mem_switch_bind(port, backing_pages)` then `guest_mem_reserve(WINDOW_BASE, 4 GiB)`, then commit,
  decommit, recommit, reset, `guest_mem_release`. Zero-fill is explicit (memset) on every commit.
  `guest_mem_commit` with size 0 returns -1 with `EINVAL`; the header does not specify this, so it is a
  backend decision recorded in ADR 0002.
  `map_file` is read-into-committed-pages; `shared != 0` is rejected (`EINVAL`); RX and RWX are
  rejected (`ENOTSUP`). The backend has module-level state, so it is single-threaded in this spike.
- Zero-after-decommit order: decommit unmaps the pages, so a read of a decommitted page faults and
  Horizon has no fault handler here. `guest_mem.h` promises zero only once RECOMMITTED. The only legal
  order is decommit, recommit, read, check zero.
- `WINDOW_BASE = 0x2000000000` is fixed for every host and emulator task (a constant in
  `window_selftest.h`). A different base needs a recorded probe result plus owner approval and is changed
  only after the hardware gate.
- `svc_port` error logs (raw `Result`, operation name) go through `svcOutputDebugString`, the same
  channel as the markers, because that is the channel the emulator runner watches. Not stderr.
- `page_pool`: unchanged signatures. Only the comment changes, and a leak cycle test is added.

### Contract conformance and the reset decision
`guest_mem.h:26-27` requires `guest_mem_reset` to zero committed pages AND return their memory to the
host, protection unchanged. A memset-only reset (pages stay mapped) would keep memory and so deviate
from that contract; `memory.c`'s heap page release relies on the memory being returned.
**Decision: reset is decommit then recommit of the same range with the same protection, so the backend
implements all seven functions as the header says, with no contract deviation.** Zero-fill on recommit
is the backend's own memset, so it does not depend on zero-on-remap (finding 10, UNVERIFIED). Why this is
safer than memset-only: it honours the header, needs no owner approval, and actually returns memory under
a ~3 GB budget. Costs and limits, recorded in ADR 0002: reset is slower (two svc calls per range plus a
memset); if the recommit fails after the unmap the range is left decommitted and the call returns -1 with
`errno` set (documented, tested); a failed reset therefore must be treated as fatal by the caller.
Fallback, NOT approved: if hardware shows unmap or map of in-use ranges is unusable, reset becomes
zero-fill with pages staying mapped. That is a written contract deviation (memory NOT returned to the
host; decommit and recommit is then the only way to return memory) and needs owner approval before M2 is
declared a pass. The owner has not approved it; it is not in the default path.

### Base-address decision tree (decided by the probe, not by assumption)
> Update (Task 15): branch C (runtime base, `g_void_guest_base`, code-memory backing) was taken at the
> owner's request after the emulator probe; see ADR 0002 "Task 15". The tree below is the original text.

Until the hardware gate has run, `WINDOW_BASE` is `0x2000000000` for all work. Branches B to D apply only after a recorded hardware probe result.
- **A. Keep `0x2000000000`.** Chosen only if the hardware probe shows it inside ASLR and Alias on the
  target firmware. No header change.
- **B. Different compile-time base, same header.** If `0x2000000000` fails but another constant fits,
  build the Switch target with `-DVOID_GUEST_BASE=<value>` (the `#ifndef` allows it). No shared header
  edit. INFERRED: generated output does not embed the literal; this must be checked once `generated/`
  exists. Owner approval is needed for the base value.
- **C. Runtime base.** Requires `ADDR` to read `g_mem_base`. That is a shared-header change with a
  per-access cost. It needs written owner approval and an Android preprocessed-identity check. Not in
  the M2 default path.
- **D. No window.** If no constant or runtime base fits the Alias range, M2 is a NO-GO.

## Gates

### Host-testable (no emulator, no keys)
- Placement validator: boundary, overflow, overlap, zero size, 0/1/many regions.
- Page pool: existing invariants, plus 1000 commit and decommit cycles returning the free count to its start value.
- Backend against the fake port: commit 0, 1 and many pages; mid-range failure rolls back all-or-nothing;
  ENOENT on decommit is idempotent; zero-fill after commit and reset; `map_file` shared rejected; RX/RWX rejected;
  exhaustion (`-ENOMEM`) propagates as a specific error.
- Checksum routine: fixed pattern gives the expected value; a corrupted buffer differs.
- Self-test ordering: a fake port records every stage call; `SIMS2_SWITCH_WINDOW_OK` is the last output and
  appears only on full success; a failure at any mid-sequence stage prints `SIMS2_SWITCH_WINDOW_FAIL <stage>`
  and never `WINDOW_OK`.
- Heartbeat: the emitter prints exactly the documented line at the fixed interval (fake clock).
- Runner classification: a fake process stream yields each exit class (marker, timeout, exited-without-marker); the timeout case uses a reader thread with a join timeout or a non-blocking fake that yields a timeout sentinel, never a blocking in-thread read.
- Compile checks in docker-dev: devkitA64 `-Werror` for `switch/platform` and the window exerciser; the real
  generated files compile (3 to 5 in Task 8, the full set in Task 11); the NRO link with host-runtime stubs;
  `nm -u` on the ELF. The undefined-symbol allowlist is a snapshot of the observed list: only the
  forbidden-prefix rule and a diff against the committed snapshot gate changes, so any new undefined
  symbol makes the check red until the snapshot is deliberately updated.
- Link facts recorded, not assumed: whether linker veneers or relocation overflow occur for ~125 MB `.text`
  (finding 32), build time, and size. Measured numbers go into ADR 0002.
Result is GREEN or RED per check. These are build and logic checks, not evidence about Horizon.

### Emulator-only (Ryujinx, SoftwarePageTable, owner keys mounted read-only)
- Three fresh runs (fresh `--root-data-dir`) with identical `BOOT_OK` and `WINDOW_OK <checksum>`.
- A 180 s soak: the NRO emits `SIMS2_SWITCH_HEARTBEAT <n>` once per second after `WINDOW_OK` (about 162 lines needed, 0.9 x 180), and no crash.
- Every result labelled EMULATOR-ONLY. An emulator pass says nothing about placement at `0x2000000000`,
  the Alias range, SystemResource, or the memory budget.
- If keys are not supplied, the gate is recorded as NOT RUN, never as passed. Each of the four rows must carry a real exit code and a checksum line (or a PASS value); a NOT RUN row keeps the facts check red.

### Hardware-only (owner's Switch, title takeover, pre-registered)
- The probe reports the ASLR and Alias bounds, and whether one `svcMapPhysicalMemory` page is mapped at the candidate base. The `virtmemAddReservation` result is reported as libnx bookkeeping only and is not used as evidence of placement.
- The window self-test passes on the chosen base, with pool count restored after the cycle.
- The run log records the NRO SHA-256, the launch path (which title was taken over), and the applet type.
- The hardware run procedure (title takeover launch path, SVC debug output capture, the sequence of NROs to
  run) is in ADR 0003, marked PENDING OWNER until the owner confirms it.
- Memory budget check: the log records committed bytes at the end of the self-test against the ~3.2 GB
  application budget minus code size (finding 32).
- Pass criteria are written in `docs/adr/0003-switch-m2-hardware-gate.md` before the run.

## Go/no-go
**Status today: spike, not playable. Host and compile gates may be green; the M2 verdict is blocked
on the hardware gate, which the owner must run.**

GO to M3 only if all hold:
1. The hardware probe shows the chosen base is inside ASLR and Alias on the target firmware, or the
   owner approved fallback B or C in writing.
2. Host tests are green, including overflow, rollback and zero-fill.
3. The real generated code compiles with devkitA64 GCC without changes to generated code, and the NRO
   links (veneer and relocation-overflow outcome recorded) with no undefined symbols outside the snapshot
   other than the host-runtime stubs.
4. Emulator gate: three identical runs and a 180 s soak, labelled EMULATOR-ONLY.
5. The 1000-cycle leak check passes on the host, and the hardware cycle restores the pool count.
6. The hardware run log, with its SHA-256, shows the window self-test marker.

NO-GO (stop M2 and re-plan the memory design) if:
- No base (A, B or C) can be placed in the Alias range on the target firmware, or the owner rejects C.
- The GCC build of the real generated code needs generated-code changes, not header changes. Clang is not in the image, so adding it is an owner image change.
- The physical pages available under the title budget (~3.2 GB minus ~120 MB code, INFERRED) cannot hold the committed working set, or the linked NRO cannot be loaded in title takeover mode.

An emulator pass alone is never reported as a GO.

## What the owner must supply
- A Switch that the owner can launch in title takeover, with the probe and self-test NROs run by the owner, and the run logs (with SHA-256) returned.
- How the owner launches the NRO as a title takeover: which host title, the NPDM involved, and the Album R-launch path (or another path). Agents do not know this and will not guess it.
- How SVC debug output is captured on hardware (the channel behind `svcOutputDebugString`), so `PROBE`, marker and heartbeat lines can be returned.
- Ryujinx keys and firmware, mounted read-only for emulator runs. Agents never read or print them.
- Decision: is fallback B (a different constant base via `-D`) acceptable, and which value?
- Decision: is fallback C (runtime base through a shared-header change) acceptable? Default: no.
- Decision: GCC only, or is clang a later image change? (Clang is absent from the image.)
- Not needed: approval to initialise `reference/libnx` in the worktree. It is a committed submodule that the owner already approved and that is merged to main, so initialising it in a worktree is no new decision. Initialising `reference/mojoshader` is an M3 decision.
- Handling of the owner-supplied EXE and DLL beyond local lifting stays an M3 matter; M2 reads only `generated/`.

## Risks
- **Base placement (UNVERIFIED, finding 7).** If `0x2000000000` is outside the 39-bit ASLR or Alias region on the target firmware, the constant-base design fails. Fallback B or C applies.
- **Alias reach (UNVERIFIED, finding 9).** `svcMapPhysicalMemory` only targets the Alias range. Without it the window cannot be built on this path.
- **Pool size and packaging (INFERRED, finding 4).** The SystemResource pool may come from the host title's NPDM. The probe must report the value, and the hardware log must name the title, because results may depend on which title is taken over.
- **Permissions and zero-on-remap (UNVERIFIED, finding 10).** Mapped page permission and zeroing are not verified. The self-test checks zero-fill explicitly and the probe reports permission.
- **No demand paging or fault handler (INFERRED).** Every commit is eager. `android/host/memory.c`'s fault path is not used on Switch and is not compiled in this slice.
- **No per-page discard (INFERRED).** Memory returns to the host only through unmap (decommit); reset uses it. Physical use after interior-page decommit is recorded by the hardware gate.
- **File views become copies (INFERRED, finding 11).** No shared writeback. `map_file` with `shared != 0` is rejected.
- **Emulator fidelity (UNVERIFIED, finding 23).** The emulator may pass where hardware fails. Every emulator result is labelled.
- **Exit 4 (VERIFIED-SRC, finding 21).** Not reproduced; the plan reproduces it once on purpose with a fake stream and records it.
- **Compiler (finding 16, 30).** GCC compiled 3 of 434 real files cleanly. The other files and the link are untested; Task 8 compiles 3 to 5 more and Task 11 the full set.
- **Code size and veneers (INFERRED, finding 32).** ~125 MB of `.text` is near the AArch64 branch range and the loader limits are unverified.
- **libnx version record (finding 24).** The pinned revision is tag `v4.12.0` in the main checkout. Headers used in the compile gates come from `reference/libnx` after the worktree is initialised, not from the image.
- **Reset cost and failure (see Contract conformance).** Reset is decommit plus recommit; a failed recommit leaves the range decommitted.
- **Doc comment conflict (finding 18).** Fixed in the plan (Task 5) before any backend code uses the pool.

## Left to the builder
- Exact file names inside `switch/probe/` and `switch/gen_probe/`, and the marker strings beyond the ones named here.
- The concrete fields of `svc_port`, provided the operations listed above are covered.
- The checksum function, provided it is deterministic and tested.
- The soak harness internals, provided the classification is tested with a fake stream. (The heartbeat interval is fixed at 1 s and the line format is fixed in the plan.)
- Whether the probe is a separate Make target or a build flag of `tools/build_switch.py`.
