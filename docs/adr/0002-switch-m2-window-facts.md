# 0002 Switch M2 window facts

Status: **spike record, not playable**. Date: 2026-12-04. Local only.
Spec: [M2 spike design](../superpowers/specs/2026-12-04-switch-m2-spike-design.md). Plan:
[M2 spike plan](../superpowers/plans/2026-12-04-switch-m2-spike.md).

This ADR records the facts the M2 spike relies on, with their evidence marks. It claims no
hardware result and no gameplay. Marks: **VERIFIED-HDR** (read in the pinned headers),
**VERIFIED-SRC** (read in repo or libnx source), **VERIFIED-RECON** (primary doc read by the
recon, not re-read), **VERIFIED-MEASURED** (measured by a command), **INFERRED** (reasoned, not
checked), **UNVERIFIED** (not checked; must be verified before it is relied on).
`tools/check_switch_m2_facts.py` checks the ADR keywords and the pinned libnx headers.

## Fact table (spec findings 1-32)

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

## Contract conformance

`android/host/guest_mem.h` declares `guest_mem_reset`, and says reset returns the memory to the
host. The Switch backend conforms: reset is **decommit then recommit** of the range
(`svcUnmapPhysicalMemory` then `svcMapPhysicalMemory`), so the pages are returned to the host and
come back zero-filled by the backend's own memset (it does not rely on zero-on-remap, finding 10).
There is no contract deviation.

The NOT approved fallback is a written deviation: reset = zero-fill, the pages stay mapped, and the
memory is NOT returned to the host. It needs owner approval before M2 is declared a pass. It is not
used.

## Backend decisions

- A `commit` of size 0 returns -1 with `EINVAL`. The header does not specify this case, so the
  backend picks the fail-fast reading.
- The window is virtual only; only demand-committed pages draw physical memory.
- Placement claims come only from `svcMapPhysicalMemory` success and the probe's region values,
  never from `virtmemAddReservation` (finding 1).

## Unverified before GO

| Finding | What is unverified | Checked by |
|---|---|---|
| 4 | SystemResource size and address width source (likely the host title's NPDM) | Task 3 (probe reports the value), Task 13 (hardware) |
| 7 | `0x2000000000` inside the 39-bit ASLR and Alias regions on target firmware | Task 3 (placement validator and probe), Task 13 (hardware) |
| 9 | Alias range reaches the window for `svcMapPhysicalMemory` | Task 3 (probe), Task 13 (hardware) |
| 10 | Remapped pages read zero; default permission of mapped pages | Task 3 (probe permission report), Task 12 (emulator, EMULATOR-ONLY), Task 13 (hardware) |
| 32 | Linker veneers for ~125 MB `.text`, loader limits in title takeover | Task 11 (link), Task 13 (hardware) |

Note: Tasks 3, 11, 12 and 13 are the plan's tasks. No emulator result is a hardware result; a NOT
RUN emulator row keeps this check red.

## Generated build measurements

Command (Task 8, 2026-12-04, host: 16 cores, docker-dev, devkitA64 GCC 15.2.0 in `sims2-switch-toolchain`;
generated/ mounted read-only from the main checkout; 4 concurrent jobs):

```
python3 tools/build_switch_generated.py --sample 4 --with-exerciser --undefined-report build/switch/gen/undefined-sample.txt
```

The sample is the tool's deterministic selection (smallest, median, largest, one evenly spaced) over all
445 `.c` files under `generated/`, plus the window exerciser. All 5 compiled with zero compiler errors
(`-w` is in the recorded flag set, so warnings are suppressed). **VERIFIED-MEASURED** (5 files):

| File | Source size | Wall | Peak RSS (cc1) | `.text` | Cache |
|---|---|---|---|---|---|
| `switch/gen_probe/window_exerciser.c` | small | 0.1 s | 36 MB | 100 B | miss, then hit |
| `sims2_A00E0000.c` | 149,705 B | 1.8 s | 82 MB | 24,896 B | miss, then hit |
| `sims2_A0008000.c` | 1,121,634 B | 10.4 s | 315 MB | 170,936 B | miss, then hit |
| `sims2_A0A08000.c` | 1,119,337 B | 13.6 s | 345 MB | 269,084 B | miss, then hit |
| `dispatch/recomp_dispatch.c` | 3,896,197 B | 3.8 s | 209 MB | 0 B (data only) | miss, then hit |

Total `.text` 465,016 B. Cache counters: first run 0 hit / 5 miss; second run 5 hit / 0 miss (0.1 s elapsed).
Note: the "largest" file by size is `recomp_dispatch.c` (a data table), so the largest function file
(`sims2_A0288000.c`, finding 30) was not recompiled in this run.

Embedded-literal grep (finding 15 follow-up): `grep -c 0x2000000000` over the 4 sampled generated files gave 0
in each; over all 445 `generated/**/*.c` files, 0 files contain the literal. **VERIFIED-MEASURED** (grep).

Undefined symbols (`aarch64-none-elf-nm -u`, union over the 4 generated objects; the exerciser has none),
**VERIFIED-MEASURED**: host globals `g_fp_bias g_icall_from g_icall_trace g_m g_x87`, `recomp_yield_hook`,
`void_lift_trap`, `void_resolve`, and 118,061 distinct `sub_*` symbols (cross-file guest function calls; the
sampled objects reference functions defined in the other ~430 files, so this is expected, not a gap).
`memset` seen in finding 30 did not appear here. Full list: `build/switch/gen/undefined-sample.txt` (local).
The link allowlist is not guessed here; it is Task 11.

INFERRED full-build estimate (finding 31 revisited; not measured): the three function-file samples compile at
about 9-12 s per MB of source (A0008000 9.3, A0A08000 12.1, A00E0000 12.0). Over the ~511 MB of
`generated/sims2-x86` that is roughly 4,700-6,200 CPU-s (about 5-7 minutes on 16 cores if RAM allows), above
finding 31's ~3,400 CPU-s. Peak RSS per job was at most 345 MB in this sample, under the 0.6 GB per-job
budget the tool uses (the largest function files may need more). `.text` for the full set is not extrapolated
from these 3 files beyond finding 31's INFERRED ~110-125 MB.

## Link results

Task 11, 2026-12-04. All 445 `generated/**/*.c` files compiled and linked with devkitA64 15.2.0 plus
`switch/gen_probe/host_runtime_stubs.c`, via `python3 tools/check_switch_m2_link.py` (docker-dev; link done by
`switch/Makefile` with `FULL_LINK=1`, `-Wl,--no-gc-sections`, `-lm`). Compile-and-link only; the generated code is
never executed in M2.

**VERIFIED-MEASURED** (this run, 16 jobs, cold cache):

| Quantity | Value |
|---|---|
| Compile, wall clock (445 files, 0 cache hit) | 768 s (12.8 min); sum of per-file wall 11,496 CPU-s |
| Peak per-job RSS (largest file) | 1,300 MB (above the tool's 0.6 GB/job budget; no OOM at 16 jobs) |
| Peak host RAM use | about 7.6 GB (MemAvailable 13.2 GB at start, 5.6 GB minimum, sampled every 5 s) |
| `build/switch/gen/obj` | 445 objects, 282,065,424 B (270 MB) |
| Summed object `.text` | 122,822,572 B |
| Linked ELF `.text` / data / bss | 129,223,250 B (section `.text` 0x760d408 = 123.9 MB) / 1,905,080 B / 4,201,024 B |
| ELF / NRO size | 160,143,984 B / 131,160,261 B |
| Defined generated functions in ELF | 118,061 `sub_*` (equals the distinct `sub_*` count of Task 8) |
| Relocation overflow | none (`relocation truncated to fit` absent) |
| Veneers | none: 0 veneer/stub symbols in `nm`; `.text` is 118 MiB, under the 128 MiB AArch64 BL/B reach |
| Undefined symbols in the linked ELF (`nm -u`) | 0 (snapshot `switch/m2_undefined_symbols.txt` is empty) |

Findings from getting there:

- The Task 8 sample flags were not enough for the full set: 58 files failed with an implicit declaration of
  `_setjmp` (newlib does not declare bionic's `_setjmp`/`_longjmp`). `tools/build_switch_generated.py` now passes
  `-D_setjmp=setjmp -D_longjmp=longjmp`; newlib's `setjmp` does not save the signal mask either. This changes the
  cache key, so every object was rebuilt. Generated code was not edited.
- Host-runtime symbols the full set needs, beyond Task 8's list: `g_mm`, `g_seg_cs/ds/es/fs/gs/ss`,
  `void_fpu_remainder`, `void_cpuid`, `void_rdtsc`, `recomp_eh_push`, `recomp_eh_pop`. All are stubbed (trap or
  zero data). The libm calls (`sin cos tan atan2 pow log frexp ldexp`) needed `-lm`; `memcpy`, `memset`, `setjmp` come from newlib.
- Without `--no-gc-sections` the first link "passed" at 3 MB because nothing references the generated code and
  section GC dropped all of it, hiding both the missing `-lm` and any range problem. The check links the full set.
- Because ELF-level `nm -u` is empty after a successful link, the snapshot gate is currently a regression tripwire
  only: it fails if a weak or otherwise undefined symbol appears, or if a `void_`, `sub_` or `s2_` symbol does.
  Link success itself (no hard undefined references) is the stronger evidence of resolution.
- The exerciser still uses the Task 9 compile; its object in `build/switch/gen/obj` is skipped at link.

**EMULATOR-ONLY** (pinned Ryujinx, `SoftwarePageTable`, owner keys via a hard link of the key file into a private
directory, no copy or read): the 131 MB `sims2_m2.nro` loads and prints `SIMS2_SWITCH_BOOT_OK` (runner exit 0).
Waiting for `SIMS2_SWITCH_WINDOW_OK` for 120 s timed out (exit 3), consistent with the Task 3 probe (candidate
base outside the 36-bit space); no hardware result and no window claim. The NRO is a spike artefact, not playable.

## Task 3 probe results (EMULATOR-ONLY)

Probe: `switch/probe/src/probe_window.c`, built as `sims2_probe.nro` (reproducible: two builds gave
SHA-256 `ab8ee9b69ff7a5ad2d4994fff704e7634ae43b906787ea23b2b7c039a1557b58`). One run in the pinned
Ryujinx (`SoftwarePageTable`) with owner-side keys, 2026-12-04. This is **EMULATOR-ONLY**, not
hardware, and the emulator's svc fidelity is unverified (finding 23).

| Line | Value |
|---|---|
| `PROBE aslr` | `0x8000000+0xff8000000` (36-bit: ends at `0x1000000000`) |
| `PROBE alias` | `0x80000000+0x180000000` (ends at `0x200000000`) |
| `PROBE system_resource_total` | `0` |
| `PROBE applet_type` | `0` |
| `PROBE candidate_base` | `0x2000000000` |
| `PROBE reserve_bookkeeping` | `1` (libnx list only, not placement evidence, finding 1) |
| `PROBE map_physical` | `0xfa01` (failure; one 4 KiB page at the candidate base) |

Reading (emulator only): the candidate base `0x2000000000` lies outside both the reported ASLR and
Alias regions, `SystemResourceSizeTotal` is 0, and `svcMapPhysicalMemory` at the base failed. This
is consistent with findings 7 and 9 being a problem in this configuration (36-bit address space
for a hbloader-style NRO), but the result code meaning was not decoded here and real hardware may
differ. Findings 4, 7, 9 stay UNVERIFIED for hardware (Task 13). Finding 10 (zero-on-remap,
default permission) was not probed: no page was successfully mapped.

## Task 15: runtime window base and code-memory backing (EMULATOR-ONLY)

Status: **spike, not playable.** Task 15 (owner request: get the real recompiled game running in the
Switch emulator; this is the next gate) replaces the fixed `VOID_GUEST_BASE = 0x2000000000` on Switch
with a runtime value. Evidence is from the pinned Ryujinx 1.3.31, `SoftwarePageTable`, owner keys,
2026-12-04; **nothing here is a hardware result** and the emulator's svc fidelity stays unverified
(finding 23). Probe: `switch/probe_backing/src/probe_backing.c`, built as `sims2_probe_backing.nro`;
log lines are `PROBE2 ...`.

Result code decode (**VERIFIED-HDR**, `reference/libnx/nx/include/switch/result.h`): `0xfa01` =
KernelError 125 InvalidState, `0xdc01` = KernelError 110 InvalidMemoryRange.

### Regions seen by a homebrew NRO (VERIFIED-MEASURED, EMULATOR-ONLY)

| Region | Base | Size | End |
|---|---|---|---|
| ASLR | `0x8000000` | `0xff8000000` | `0x1000000000` (36-bit space) |
| Alias | `0x80000000` | `0x180000000` | `0x200000000` |
| Heap | `0x200000000` | `0x180000000` | `0x380000000` |
| Stack | `0x8000000` | `0x78000000` | `0x80000000` (about 1.9 GiB) |

Also: `AliasRegionExtraSize` 0, `SystemResourceSizeTotal` 0, `IsApplication` 1, total memory about 3.2 GiB
(used almost all of it), hbloader-style syscall hints present for `svcCreateCodeMemory` (0x4B),
`svcControlCodeMemory` (0x4C) and `svcMapTransferMemory` (0x51). The first fixed base was outside the
whole 36-bit space (finding 7 answered for this emulator only: it does not fit).

### Which backing primitive works (VERIFIED-MEASURED, EMULATOR-ONLY)

| Primitive | Result in the emulator |
|---|---|
| `svcMapPhysicalMemory` at alias base, middle, last page, heap, stack, ASLR base | all `0xfa01` InvalidState (SystemResource size is 0); unusable (finding 9 answered: no) |
| `svcMapMemory` from a malloc'ed page into the stack region | works (free page and last page) |
| `svcMapMemory` into the Alias region, a free ASLR address, or just above the stack | `0xdc01` InvalidMemoryRange: only the Stack region is a legal destination |
| `svcSetHeapSize` shrink | crashed the process (newlib's heap lives in it); never use |
| `svcCreateCodeMemory` + `svcControlCodeMemory(MapOwner, Perm_Rw)` | works at the base **and** the last page of a 4 GiB window found with `virtmemFindAslr` (`0x6f4de9000`); `UnmapOwner` and `svcCloseHandle` work; remapping the same source page works again |
| `svcCreateTransferMemory` + `svcMapTransferMemory` into the own process | works in the emulator, not used (real kernels reserve it for other processes: INFERRED) |

Reading: the stack region is 1.9 GiB, smaller than the 4 GiB span, so the `svcMapMemory` path cannot back
the window. Code memory is the only primitive that reaches both ends of a 4 GiB window outside the alias,
heap and stack regions, so it is the chosen backing. The same sequence is libnx's own `jit.c`
`JitType_CodeMemory` path.

Remap content is not zero: freshly mapped code-memory pages read `255` before the first write in all
three mappings, including a remap of the same source page after a write (the emulator did not return the
written byte there either), and an `svcMapMemory` remap read back the byte written through an earlier
mapping (`before=90`). The backend therefore keeps its own memset on every commit and does not rely
on zero-on-remap (finding 10 answered for the emulator: not zero). Default permission after
`MapOwner(Perm_Rw)` was read-write (write and readback worked).

### Decision

- **Base selection (runtime).** `svc_port_libnx.c` calls `virtmemFindAslr(span, 0x10000)` under
  `virtmemLock` and validates the candidate with `window_placement_check_excluding`: it must lie inside the
  ASLR region (`svcGetInfo`) and must not overlap the alias, heap or stack region; up to 16 candidates are
  tried, then it fails closed (`SVC_FAIL no legal window found`, `-ENOMEM`). The winner is reserved with
  `virtmemAddReservation` (bookkeeping only, finding 1) and published in `g_void_guest_base`
  (`switch/platform/guest_base.h`). An explicit non-NULL `want` is validated the same way, never searched
  around. The selected base is logged as `SIMS2_SWITCH_WINDOW_BASE 0x... span 0x...`.
- **Backing.** `prepare_backing(pages)` (called by `guest_mem_switch_bind`) requires the loader to hint
  svc 0x4B and 0x4C, then allocates a page-aligned pool block. Each committed page gets one code-memory
  object (one kernel handle per page) mapped as owner at the page; decommit does `UnmapOwner` and closes
  the handle. The `svc_port` abstraction and its host fakes are kept (a new optional `prepare_backing`
  member; `reserve_va(NULL, ...)` means the port chooses).
- **Generated code.** `recomp_types.h` defines `VOID_GUEST_BASE` as `g_void_guest_base` only under
  `-DVOID_GUEST_BASE_RUNTIME`, which is an `#error` unless `__SWITCH__` is defined. `ADDR(va)` then costs one
  global load. `tools/build_switch_generated.py` and `switch/Makefile` pass the flag, so the object cache key
  changed. Android and desktop are unchanged: the preprocessed `recomp_types.h` (desktop-test stand-in; no NDK
  here) is byte-identical to the previous revision, and `check_platform_header.py` and
  `check_platform_guards.py` pass (**VERIFIED-MEASURED**).
- This is decision-tree branch C of the design spec. It was made at the owner's Task 15 request; the
  Android preprocessed-identity check it requires is the one above. Branch A (fixed base) is dead on the
  emulator and not claimed for hardware.

### Limits and UNVERIFIED items

- **One handle per page.** Horizon has a finite per-process handle table; committing a large guest working
  set one page at a time may exhaust it. Scaling is UNVERIFIED and a likely M3 redesign point (larger
  code-memory objects per run, a smaller pool).
- **Real firmware.** On 5.0.0+ real kernels `svcControlCodeMemory` on the own process may fail without a
  loader patch (libnx `jit.c` comment, VERIFIED-SRC); whether the owner's hardware environment hints and
  allows it is UNVERIFIED (hardware gate, ADR 0003). The emulator's HLE accepts it.
- **ASLR placement is random on hardware.** The emulator's libnx RNG gave the same base every run
  (`0x6f4de9000`); hardware will differ. The selftest never assumes a base.
- Findings 4, 7, 9, 10, 32 remain UNVERIFIED for hardware.

## Task 7 compile check

`switch/platform/svc_port_libnx.c`, `guest_mem_switch.c`, `page_pool.c` and `window_placement.c` compile
with `-Wall -Werror` under devkitA64 (`tools/check_switch_m2_compile.py`). Compiler line:
`aarch64-none-elf-gcc (devkitA64) 15.2.0`. Compile-only: nothing linked or run on Horizon.

## Emulator results (EMULATOR-ONLY)

Gate PASSED in the emulator only (2026-12-04; Ryujinx 1.3.31 `SoftwarePageTable`, owner keys mounted
read-only, never read). NRO: `build/switch/sims2.nro` (self-test NRO, SHA-256
`df2ca68b91aa5013ad9732161deb11506f7e4781b3f2d1f29fa7cdb342d51c0b`), built by `tools/build_switch.py` at
commit `c2e5235`'s source (runtime base, code-memory backing). Each run: `tools/run_switch_emulator.py
--marker SIMS2_SWITCH_WINDOW_OK --timeout 120` (the soak adds `--soak 180`); the log shows
`SIMS2_SWITCH_WINDOW_BASE 0x6f4de9000 span 0x100000000` first. The soak log held 180 heartbeat lines.
An earlier soak attempt exited 4 with 180 heartbeat lines because the runner mis-counted Ryujinx-formatted
lines; fixed and pinned in `tools/check_switch_emulator.py` (commit `c2e5235`), then the soak passed.
Not a hardware result; status: spike, not playable.

| Run | Exit code | Result |
|---|---|---|
| run1 | 0 | SIMS2_SWITCH_WINDOW_OK 5ed7b5b151232325 |
| run2 | 0 | SIMS2_SWITCH_WINDOW_OK 5ed7b5b151232325 |
| run3 | 0 | SIMS2_SWITCH_WINDOW_OK 5ed7b5b151232325 |
| soak | 0 | PASS 180 heartbeats |

Also, one run of the full real-generated-set NRO `build/switch/m2link/sims2_m2.nro` (131,180,741 B, SHA-256
`dc9f37659827fa89e0ad910374dce31ea6cbe86b079c1d281a0a21ab7228a2ee`, all 445 generated files rebuilt with
`-DVOID_GUEST_BASE_RUNTIME`, linked with host-runtime stubs, no relocation overflow or veneers): runner exit 0,
`SIMS2_SWITCH_WINDOW_OK 5ed7b5b151232325`. The generated code is linked but never executed; the exerciser
is the only code that touches the window. The real game does not run yet.
