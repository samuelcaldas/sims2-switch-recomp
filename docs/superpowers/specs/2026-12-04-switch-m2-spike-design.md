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
- A synthetic generated-code unit in lifter shape, compiled and linked with devkitA64, with no game data.
- A self-test that prints `SIMS2_SWITCH_WINDOW_OK <checksum>` only after commit, write,
  readback and checksum inside the window succeed.
- Evidence labelled by gate: host-testable, emulator-only, hardware-only.

## Non-goals
- Renderer, audio, input, storage, menu or any gameplay (M3 to M5).
- The per-file host compile sweep of `android/host` and `android/render` (deferred to M3; see Grafts).
- Shipping game data, keys, firmware, or the original EXE.
- Making the emulator the source of truth for memory behaviour.

## Anti-goals
- A Switch fork of `android/host` or `android/render`.
- Any change to the shared runtime header (`android/runtime/recomp_types.h`) in the default path.
  A header change is an owner-approved fallback only.
- Any change that alters Android or desktop preprocessed output.
- Reading or printing `prod.keys`, firmware, or `tmp/The-Sims-2-apkvision.zip` contents.

## Constraints
- The main checkout is read-only for the spike. All work happens in the `switch-m2` worktree.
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
| 15 | The lifter tools (`tools/liftlib.py`, `tools/lift_sims2.py`) contain no literal `0x2000000000` and no `VOID_GUEST_BASE`. Several `tools/check_*.py` harnesses hard-code `0x2000000000` as a host test base. `generated/` is absent, so emitted generated C is not inspected. | VERIFIED-SRC (tools); UNVERIFIED (generated output) | grep of `tools/` |
| 16 | Generated code uses GNU-compatible constructs (`__builtin_expect`, statement expressions, `__attribute__`, labels and goto, setjmp), with no x86 intrinsics or inline asm. GCC compilation of generated code was not run. | VERIFIED-RECON (grep); UNVERIFIED (GCC build) | recon grep of `recomp_types.h` and `recomp_sse_ext.h` |
| 17 | The generated runtime uses no thread-local storage. | VERIFIED-RECON | grep of `android/runtime` and `memory.c` |
| 18 | `switch/platform/page_pool.h` says the M2 backend drives `svcMapMemory`. That conflicts with finding 8. The comment must change to `svcMapPhysicalMemory`. | VERIFIED-HDR | `page_pool.h` lines 5-8 |
| 19 | `android/host/guest_mem.h` declares `guest_mem_reset`. The M0-M1 plan's interface list omits it; the header is authoritative. | VERIFIED-HDR | `guest_mem.h` |
| 20 | Runner exit codes: 0 marker, 2 invalid input, 3 timeout, 4 emulator exited without marker. `watch(process, timeout)` is a pure stream reader and can be tested with a fake process. | VERIFIED-SRC | `tools/run_switch_emulator.py:22-25,66-80` |
| 21 | Exit 4 has never been reproduced end to end. | VERIFIED-SRC (ADR 0001 "Unverified") | `docs/adr/0001-switch-emulator-acceptance.md` |
| 22 | The current NRO prints `SIMS2_SWITCH_BOOT_OK` from `main()` before any window code runs, so it proves boot and the SVC log channel only. | VERIFIED-SRC | `switch/src/main.c` |
| 23 | The emulator runs in Ryujinx `SoftwarePageTable` mode. Its svc fidelity (`svcMapPhysicalMemory`, virtmem placement, ASLR, `0x2000000000`) is unverified. | VERIFIED-SRC (mode); UNVERIFIED (fidelity) | ADR 0001; `tools/run_switch_emulator.py` |
| 24 | `reference/libnx` is pinned at `7644c9b2`, which is tag `v4.12.0` in the main checkout (`git describe --tags`). The earlier recon reading of `v4.10.0-12` is not reproduced here; it is treated as a checkout or tag artifact (INFERRED). The worktree's `reference/libnx` is not initialised. | VERIFIED-SRC (pin and tag); INFERRED (cause of the earlier reading) | `dependencies.json`; `git -C reference/libnx describe --tags` |
| 25 | `reference/mojoshader` is not initialised in the main checkout. Its 25 dependent files are an M3 concern, not M2. | VERIFIED-SRC | `git submodule status` (leading `-`) |
| 26 | Compile recon: 37 of 77 host and render sources compile clean with stub headers; 40 fail on POSIX, dl, signal, unwind, Android, Vulkan and Linux-only APIs. Those counts are the M3 backlog. | VERIFIED-RECON (stub run, no link) | recon logs in `/tmp/switch-m2-recon-compile` (ephemeral, not committed) |
| 27 | The M2 slice does not compile or link `android/host` or `android/render`. | VERIFIED-SRC (scope of the plan) | plan Tasks 1-13 |
| 28 | The Sims2EP9.exe is in the user's supplied archive (listing only; not extracted). M2 does not need it. | VERIFIED-RECON (listing) | archive listing, not extracted |

Open items that block any GO: findings 4, 7, 9 and 10. The plan checks them in Tasks 2, 3, 11 and 12.

## Approaches considered

Three designs were drafted and scored 1 to 10 by three judge lenses (placement and commit risk;
gate honesty and reliance on unverified facts; reviewable, atomic, TDD-able tasks).

| Design | Lens 1 | Lens 2 | Lens 3 | Total |
|---|---|---|---|---|
| A. Memory-first: backend, placement validator, probe, then hardware gate | 7 | 8 | 7 | 22 |
| B. Compile-first: host runtime compiles and links, memory backend in a second half | 4 | 7 | 5 | 16 |
| C. Vertical slice: probe first, host-tested backend, synthetic unit, marker, gates | 8 | 7 | 8 | **23** |

**Winner: C, the vertical slice.** It runs the cheapest decisive probe first, compiles the
generated-code shape early (GCC question), and keeps a pre-approved fallback (C-b below) for a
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
  an undefined-symbol check on the link (`nm -u`), with the allowlist written from the observed list.
- From C: the probe NRO first; the synthetic unit in lifter shape; the heartbeat line for the soak.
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
        |  implements android/host/guest_mem.h, all seven functions
svc adapter (devkitA64 compile)    switch/platform/svc_port_libnx.c   the only file that includes libnx
        |
synthetic unit (devkitA64)         switch/gen_probe/                  lifter shape, no game data
        |
window self-test + NRO             switch/src/window_selftest.[ch], main.c
        |  BOOT_OK (existing), then WINDOW_OK <checksum> or WINDOW_FAIL <stage>
emulator gate and hardware gate    tools/run_switch_emulator.py, docs/adr/0003
```

### Interfaces (the plan fixes exact names)
- `svc_port` (new, `switch/platform/svc_port.h`): a struct of function pointers, so the backend can be
  driven by a fake in host tests. Operations: reserve a VA range at `want` or any address, release it,
  map N physical pages at an address, unmap them, and optionally set RW. Each returns 0 or `-errno`.
- `window_placement` (new): a range struct plus a placement check that returns a specific enum
  (ok, zero size, overflow, outside region, overlaps). Pure, no svc calls.
- `guest_mem_switch` (new): implements the seven functions in `android/host/guest_mem.h`. It takes the
  port and a backing page count through a bind call. Zero-fill is explicit (memset) on commit and reset.
  `map_file` is read-into-committed-pages; `shared != 0` is rejected (`EINVAL`); RX and RWX are
  rejected (`ENOTSUP`). The backend has module-level state, so it is single-threaded in this spike.
- `page_pool`: unchanged signatures. Only the comment changes, and a leak cycle test is added.

### Base-address decision tree (decided by the probe, not by assumption)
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
- Runner classification: a fake process stream yields each exit class (marker, timeout, exited-without-marker).
- Compile checks in docker-dev: devkitA64 `-Werror` for `switch/platform`, the synthetic unit, and the NRO link;
  `nm -u` on the ELF against an allowlist.
Result is GREEN or RED per check. These are build and logic checks, not evidence about Horizon.

### Emulator-only (Ryujinx, SoftwarePageTable, owner keys mounted read-only)
- Three fresh runs (fresh `--root-data-dir`) with identical `BOOT_OK` and `WINDOW_OK <checksum>`.
- A 180 s soak with heartbeat lines and no crash.
- Every result labelled EMULATOR-ONLY. An emulator pass says nothing about placement at `0x2000000000`,
  the Alias range, SystemResource, or the memory budget.
- If keys are not supplied, the gate is recorded as NOT RUN, never as passed.

### Hardware-only (owner's Switch, title takeover, pre-registered)
- The probe reports the ASLR and Alias bounds, and whether one `svcMapPhysicalMemory` page is mapped at the candidate base. The `virtmemAddReservation` result is reported as libnx bookkeeping only and is not used as evidence of placement.
- The window self-test passes on the chosen base, with pool count restored after the cycle.
- The run log records the NRO SHA-256, the launch path (which title was taken over), and the applet type.
- Pass criteria are written in `docs/adr/0003-switch-m2-hardware-gate.md` before the run.

## Go/no-go
**Status today: spike, not playable. Host and compile gates may be green; the M2 verdict is blocked
on the hardware gate, which the owner must run.**

GO to M3 only if all hold:
1. The hardware probe shows the chosen base is inside ASLR and Alias on the target firmware, or the
   owner approved fallback B or C in writing.
2. Host tests are green, including overflow, rollback and zero-fill.
3. The synthetic unit compiles with devkitA64 GCC without changes to generated code, and the NRO
   links with no undefined project symbols outside the allowlist.
4. Emulator gate: three identical runs and a 180 s soak, labelled EMULATOR-ONLY.
5. The 1000-cycle leak check passes on the host, and the hardware cycle restores the pool count.
6. The hardware run log, with its SHA-256, shows the window self-test marker.

NO-GO (stop M2 and re-plan the memory design) if:
- No base (A, B or C) can be placed in the Alias range on the target firmware, or the owner rejects C.
- The GCC build of the generated shape needs generated-code changes, not header changes. Clang is not in the image, so adding it is an owner image change.
- The physical pages available under the title budget cannot hold the committed working set.

An emulator pass alone is never reported as a GO.

## What the owner must supply
- A Switch that the owner can launch in title takeover, with the probe and self-test NROs run by the owner, and the run logs (with SHA-256) returned.
- Ryujinx keys and firmware, mounted read-only for emulator runs. Agents never read or print them.
- Decision: is fallback B (a different constant base via `-D`) acceptable, and which value?
- Decision: is fallback C (runtime base through a shared-header change) acceptable? Default: no.
- Decision: GCC only, or is clang a later image change? (Clang is absent from the image.)
- Confirmation of how the Sims2EP9.exe in the supplied archive is to be handled before M3. M2 does not use it.
- Approval to initialise `reference/libnx` in the worktree for the compile gates. Initialising `reference/mojoshader` is an M3 decision.

## Risks
- **Base placement (UNVERIFIED, finding 7).** If `0x2000000000` is outside the 39-bit ASLR or Alias region on the target firmware, the constant-base design fails. Fallback B or C applies.
- **Alias reach (UNVERIFIED, finding 9).** `svcMapPhysicalMemory` only targets the Alias range. Without it the window cannot be built on this path.
- **Pool size and packaging (INFERRED, finding 4).** The SystemResource pool may come from the host title's NPDM. The probe must report the value, and the hardware log must name the title, because results may depend on which title is taken over.
- **Permissions and zero-on-remap (UNVERIFIED, finding 10).** Mapped page permission and zeroing are not verified. The self-test checks zero-fill explicitly and the probe reports permission.
- **No demand paging or fault handler (INFERRED).** Every commit is eager. `android/host/memory.c`'s fault path is not used on Switch and is not compiled in this slice.
- **No per-page discard (INFERRED).** Reset is memset. Physical use may not drop after decommit of interior pages. The hardware gate records physical use.
- **File views become copies (INFERRED, finding 11).** No shared writeback. `map_file` with `shared != 0` is rejected.
- **Emulator fidelity (UNVERIFIED, finding 23).** The emulator may pass where hardware fails. Every emulator result is labelled.
- **Exit 4 (VERIFIED-SRC, finding 21).** Not reproduced; the plan reproduces it once on purpose with a fake stream and records it.
- **Compiler (UNVERIFIED, finding 16).** GCC on generated code is untested. The synthetic unit is the first test.
- **libnx version record (finding 24).** The pinned revision is tag `v4.12.0` in the main checkout. Headers used in the compile gates come from `reference/libnx` after the worktree is initialised, not from the image.
- **Doc comment conflict (finding 18).** Fixed in the plan (Task 5) before any backend code uses the pool.

## Left to the builder
- Exact file names inside `switch/probe/` and `switch/gen_probe/`, and the marker strings beyond the ones named here.
- The concrete fields of `svc_port`, provided the operations listed above are covered.
- The checksum function, provided it is deterministic and tested.
- The heartbeat interval and the soak harness, provided the classification is tested with a fake stream.
- Whether the probe is a separate Make target or a build flag of `tools/build_switch.py`.
