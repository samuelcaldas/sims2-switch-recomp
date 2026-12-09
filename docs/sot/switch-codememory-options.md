# Switch `CodeMemory` Backing Options (M3-HW)

- **Status:** `opcao (b) selecionada para teste em hardware` (`hw-run-20261205-104451`: `CM_PROBE_2M count=10 result=0xce01`, `CM_PROBE_64M size=0x4000000 result=0x0`). **Ressalva:** `svcControlCodeMemory(MapOwner)` de 64 MiB **NAO** foi sondado no console (apenas `svcCreateCodeMemory`); nao afirmar que funciona ate validacao em hardware.
- **Context:** `docs/sot/switch-hw-run-20261205.md` (Rodada 2, `tmp/switch-hw-logs/hw-run-20261205-104451/sims2-log.txt`) **confirmed Hypothesis (A)**: the console kernel refuses the 11th live `CodeMemory` object with `0xce01` even in create-only (`SIMS2_CM_PROBE_2M count=10 result=0xce01`), while single `20 MiB` (`0x1400000`) and `64 MiB` (`0x4000000`) `svcCreateCodeMemory` calls succeed (`result=0x0`), and `0xF000` `svcControlCodeMemory` succeeds (`result=0x0`). `svcControlCodeMemory(MapOwner)` on a large (`20/64 MiB`) object is **not yet measured**.

---

## Option (a): Larger `CodeMemory` Object Only for the EXE Image (`0x120F000` / 20 MiB) — VIABLE (pending large `MapOwner` probe)

- **Probe status:** `SIMS2_CM_PROBE_20M size=0x1400000 result=0x0` (create-only passed); `MapOwner` on `20 MiB` is not yet measured on hardware.
- **What changes (`file:line`):**
  - `switch/platform/backing_config.h:9-11`: breaks the `1 CodeMemory object = 2 MiB = 1 handle` invariant (`SWITCH_HANDLE_BUDGET = SWITCH_BACKING_POOL_BYTES / SWITCH_CHUNK_BYTES`).
  - `switch/platform/svc_port_libnx.c:63-67,226,247,255-265`: `backing_slot` must record per-slot `size` for `unmap_chunk` (`L247`); `source` (`L226`) needs a contiguous multi-chunk slice in `backing.block`; `size_is_valid` (`L255-257`: `size <= SWITCH_CHUNK_BYTES`) currently rejects `size > 2 MiB` with `-EINVAL`.
  - `switch/platform/guest_mem_switch.c:60,184-213,249-267,298-336`: `map_chunk` (`L188`) passes fixed `SWITCH_CHUNK_BYTES` and increments `live_chunks` by 1; multi-chunk objects require contiguous `page_pool_map` runs and region-to-handle tracking. `guest_mem_decommit` (`L298-311`) and `return_whole_chunks` (`L314-321`) lose 2 MiB sub-chunk granularity within the EXE span (deviating from ADR 0004 until the entire span is decommitted).
  - `android/tools/guest_mem_switch_check.c:46,78,91,199-203,246-268,287-314`: `_Static_assert` (`L46`), fake `map_pages`/`unmap_pages` (`L78,91` asserting `size == CHUNK_BYTES`), `check_console_exe_range` (`L199-203` expecting `call_count == 10 && live_chunks == 10`), `check_handle_budget`/`rollback` (`L246-268`), and `check_reset_*` (`L287-314`) break and must be updated.
- **Risks:** Contiguous `backing.block` fragmentation after decommits; delayed RAM reclamation until the whole multi-chunk span decommits; potential `svcCreateCodeMemory` failure if the kernel caps total mapped `CodeMemory` bytes or rejects larger single objects.

---

## Option (b): Larger Global `SWITCH_CHUNK_BYTES` (e.g., 16 / 32 / 64 MiB) — VIABLE (pending large `MapOwner` probe)

- **Probe status:** `SIMS2_CM_PROBE_20M` and `SIMS2_CM_PROBE_64M` both returned `result=0x0` (create-only), and the kernel cap is `10` live objects; e.g., `64 MiB` allows up to `10 * 64 MiB = 640 MiB` (within the 10-object cap) if `MapOwner` on `64 MiB` succeeds on hardware (not yet measured).
- **What changes (`file:line`):**
  - `switch/platform/backing_config.h:9-11`: increase `SWITCH_CHUNK_BYTES` (e.g. `32u << 20` or `64u << 20`); `SWITCH_HANDLE_BUDGET` shrinks proportionally while preserving `1 chunk = 1 CodeMemory object = 1 handle`.
  - `switch/platform/svc_port_libnx.c:77,139,226,257`: `aligned_alloc(SWITCH_CHUNK_BYTES, ...)`, `find_chunk_aligned`, `backing.block` offsets, and `size_is_valid` already parameterize on `SWITCH_CHUNK_BYTES` (no structural slot change needed, though `aligned_alloc` alignment increases).
  - `switch/platform/guest_mem_switch.c:18,59-60,114-146,314-321`: `PAGES_PER_CHUNK`, `page_pool`, `chunk_number`/`reserve_arguments_valid`, and `return_whole_chunks` scale with `SWITCH_CHUNK_BYTES`; `guest_mem_reserve` requires `SWITCH_CHUNK_BYTES`-aligned window base.
  - `android/tools/guest_mem_switch_check.c:16-19,199-203,246-258`: `CHUNK_BYTES`/`POOL_CHUNKS` and expected chunk counts for `EXE_IMAGE_BYTES` (`L199-203`) and `check_handle_budget` (`L246-258`) change.
- **Risks:** Coarse decommit/reset granularity (a single committed 4 KiB page pins an entire 32/64 MiB chunk); higher internal fragmentation and faster pool exhaustion under sparse guest allocations; `guest_mem_reserve` alignment (`SWITCH_CHUNK_BYTES`) may be harder to satisfy in ASLR.
- **Operational Rule:** The host simulation (`check_game_allocation_pattern_fits_budget`) is derived from emulator observations (`peak=19` chunks of 2 MiB), not console measurements: **se o console der `SVC_FAIL` com `live=10` de novo, o padrao toca mais faixas 64 MiB do que o previsto.**

---

## Option (c): Keep 2 MiB `SWITCH_CHUNK_BYTES` and Bound/Manage Object Count — DISCARDED

- **Reason discarded:** Rodada 2 (`SIMS2_CM_PROBE_2M count=10 result=0xce01`, `SIMS2_CM_PROBE_MAP count=10 op=svcCreateCodeMemory result=0xce01`) confirmed the kernel caps live `CodeMemory` objects at `10` (`10 * 2 MiB = 20 MiB`), which cannot even map the `1` pre-EXE low chunk + `10` EXE chunks (`11` objects), and emulator `SIMS2_SWITCH_FIRST_PRESENT frame=1` requires `live=19` chunks (`38 MiB`). Keeping 2 MiB chunks without eviction is not viable.
- **What changes (`file:line`):**
  - `switch/platform/backing_config.h:11` and `switch/platform/guest_mem_switch.c:71,83-86`: set `SWITCH_HANDLE_BUDGET` (or `guest_mem_switch_set_handle_budget(N)`) to the hardware-measured kernel cap `N` (currently 384).
  - `switch/platform/guest_mem_switch.c:188` and `switch/platform/svc_port_libnx.c:255-265`: `map_chunk` already passes full `SWITCH_CHUNK_BYTES` (2 MiB) to `map_pages`; `guest_mem_switch_check.c` / diagnostics should reflect the measured `N` budget.
  - If `N` is small (e.g. `10`) and cannot be raised, keeping 2 MiB chunks would require chunk eviction/reclaim (not currently implemented in `guest_mem_switch.c`).
- **Risks:** If the kernel caps live `CodeMemory` objects at `10`, `10 * 2 MiB = 20 MiB` is insufficient for the game without eviction or larger chunks.

## Evidence: Atmosphere 1.12.2 kernel (source, not measured on console)

Source: tag `1.12.2` of `Atmosphere-NX/Atmosphere` (cloned read-only into `/tmp/switch-oss-audit/atmosphere`; not vendored in this repo).

- **Same-process restriction is disabled.** `libraries/libmesosphere/source/svc/kern_svc_code_memory.cpp:82` has the check `R_UNLESS(code_mem->GetOwner() != GetCurrentProcessPointer(), ...)` commented out. libnx `jit.c` says the stock 5.0.0+ kernel rejects `svcControlCodeMemory` on an object owned by the calling process; Atmosphere 1.12.2 does not. Introduced in `dbe59fd0` (2020-09-17, "fix KCodeMemory SVCs when Owner process != Generator process"), an ancestor of tag `1.12.2`.
- **The 10-object cap is an Atmosphere constant.** `libraries/libmesosphere/include/mesosphere/init/kern_init_slab_setup.hpp:29`: `SlabCountKCodeMemory = 10`. The 11th live object fails with `ResultOutOfResource` (`kern_svc_code_memory.cpp:49`), which is the `0xce01` measured on the console at `live=10` (`hw-run-20261205-104451`, Rodada 2).
- **Consequence:** the cap counts objects, not bytes. The current design (`SWITCH_CODEMEM_MAX_OBJECTS = 10` × 64 MiB) uses every slot, so any extra code-memory object fails. Fewer, larger objects (e.g., 10 × 256 MiB) are limited by physical memory, not by the object count. The R3 probe (64/128/256 MiB) is the measurement that decides this.

Caveats (`nao medido`): the owner runs Atmosphere 1.12.2 on firmware 19; the slab count and svc behavior were read from source, not from the running kernel. Confirm on the console with `SIMS2_CM_PROBE_*` and record the Atmosphere version in the results.

## Update (E16, merged as `9670db3`): superseded by 4 to 8 x 256 MiB

The 8 x 128 MiB pool below ran out in game (`SVC_FAIL handle budget live=8 need=1 budget=8`, console run `20261209-123838`). The chunk is now 256 MiB, 4 to 8 chunks chosen at boot, with backed-first address placement: [ADR 0012](../adr/0012-switch-guest-backing-pool.md). A 256 MiB object had not been measured on the console; the owner reports that build `687caf3` ran normally there (OWNER-REPORTED 2026-12-09, no log read yet; the EXE chunk is a 256 MiB object, so it is accepted, INFERRED). Fallback if it is ever refused: 128 MiB in `backing_config.h`.

## Decision (branch `mem-256`): 8 x 128 MiB (superseded, kept for the record)

Chosen as the quickest change on top of option (b): `SWITCH_CODEMEM_MAX_OBJECTS 8u`, `SWITCH_CHUNK_BYTES (128u << 20)`, `SWITCH_BACKING_POOL_BYTES (1024ull << 20)`. A first try with 8 x 256 MiB (2 GiB) failed at bind in the emulator (job `20261205-165136-47ec56`, `host-stage-failed bind`: the single aligned 2 GiB allocation did not fit). Two of the ten Atmosphere `KCodeMemory` slots stay free for any other code-memory user. The host simulation of the allocation pattern up to the first present touches 7 of the 8 chunks. Not measured on hardware: `MapOwner` of a 128 MiB object and a single 1 GiB aligned heap allocation at boot (R3 probe measures 64/128/256 MiB).
