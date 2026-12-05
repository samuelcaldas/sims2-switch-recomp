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
