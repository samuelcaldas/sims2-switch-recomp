# Switch `CodeMemory` Backing Options (M3-HW)

- **Status:** `opcao (b) selecionada para teste em hardware` (`hw-run-20261205-104451`: `CM_PROBE_2M count=10 result=0xce01`, `CM_PROBE_64M size=0x4000000 result=0x0`). **Ressalva:** `svcControlCodeMemory(MapOwner)` de 64 MiB **NAO** foi sondado no console (apenas `svcCreateCodeMemory`); nao afirmar que funciona ate validacao em hardware.
- **Context:** `docs/sot/switch-hw-run-20261205.md` recorded `SVC_FAIL svcCreateCodeMemory result=0xce01` (`KernelError_ResourceExhausted`) at `live=10` (`budget=384 free=374`) during `mprotect commit A0000000+0120F000`. Because `guest_mem_switch.c:188` always passes `SWITCH_CHUNK_BYTES` (2 MiB) to `map_pages`, the `0xF000` partial-chunk hypothesis is ruled out: the failing call was the 11th live `CodeMemory` object (1 low chunk from `void_registry_init` at `android/host/registry.c:634` / `add_pseudo` at `android/host/pe.c:391` + 9 chunks `0xA0000000..0xA1000000` of `Sims2EP9.exe`). All options below depend on `cm_probe` hardware measurements before any code change.

---

## Option (a): Larger `CodeMemory` Object Only for the EXE Image (`0x120F000` / 20 MiB)

- **Enabled by `cm_probe` when:** `cm_probe` shows the kernel caps live 2 MiB `CodeMemory` objects near `N ~ 10` **and** a single `svcCreateCodeMemory` covering 20 MiB (or `0x120F000` / 20 MiB aligned) succeeds on hardware.
- **What changes (`file:line`):**
  - `switch/platform/backing_config.h:9-11`: breaks the `1 CodeMemory object = 2 MiB = 1 handle` invariant (`SWITCH_HANDLE_BUDGET = SWITCH_BACKING_POOL_BYTES / SWITCH_CHUNK_BYTES`).
  - `switch/platform/svc_port_libnx.c:63-67,226,247,255-265`: `backing_slot` must record per-slot `size` for `unmap_chunk` (`L247`); `source` (`L226`) needs a contiguous multi-chunk slice in `backing.block`; `size_is_valid` (`L255-257`: `size <= SWITCH_CHUNK_BYTES`) currently rejects `size > 2 MiB` with `-EINVAL`.
  - `switch/platform/guest_mem_switch.c:60,184-213,249-267,298-336`: `map_chunk` (`L188`) passes fixed `SWITCH_CHUNK_BYTES` and increments `live_chunks` by 1; multi-chunk objects require contiguous `page_pool_map` runs and region-to-handle tracking. `guest_mem_decommit` (`L298-311`) and `return_whole_chunks` (`L314-321`) lose 2 MiB sub-chunk granularity within the EXE span (deviating from ADR 0004 until the entire span is decommitted).
  - `android/tools/guest_mem_switch_check.c:46,78,91,199-203,246-268,287-314`: `_Static_assert` (`L46`), fake `map_pages`/`unmap_pages` (`L78,91` asserting `size == CHUNK_BYTES`), `check_console_exe_range` (`L199-203` expecting `call_count == 10 && live_chunks == 10`), `check_handle_budget`/`rollback` (`L246-268`), and `check_reset_*` (`L287-314`) break and must be updated.
- **Risks:** Contiguous `backing.block` fragmentation after decommits; delayed RAM reclamation until the whole multi-chunk span decommits; potential `svcCreateCodeMemory` failure if the kernel caps total mapped `CodeMemory` bytes or rejects larger single objects.

---

## Option (b): Larger Global `SWITCH_CHUNK_BYTES` (e.g., 16 / 32 / 64 MiB)

- **Enabled by `cm_probe` when:** `cm_probe` shows max live 2 MiB `CodeMemory` objects `N` is small **and** a single larger `svcCreateCodeMemory` (e.g. 20 / 32 / 64 MiB) succeeds, so `768 MiB / SWITCH_CHUNK_BYTES <= N` fits in the kernel's object cap.
- **What changes (`file:line`):**
  - `switch/platform/backing_config.h:9-11`: increase `SWITCH_CHUNK_BYTES` (e.g. `32u << 20` or `64u << 20`); `SWITCH_HANDLE_BUDGET` shrinks proportionally while preserving `1 chunk = 1 CodeMemory object = 1 handle`.
  - `switch/platform/svc_port_libnx.c:77,139,226,257`: `aligned_alloc(SWITCH_CHUNK_BYTES, ...)`, `find_chunk_aligned`, `backing.block` offsets, and `size_is_valid` already parameterize on `SWITCH_CHUNK_BYTES` (no structural slot change needed, though `aligned_alloc` alignment increases).
  - `switch/platform/guest_mem_switch.c:18,59-60,114-146,314-321`: `PAGES_PER_CHUNK`, `page_pool`, `chunk_number`/`reserve_arguments_valid`, and `return_whole_chunks` scale with `SWITCH_CHUNK_BYTES`; `guest_mem_reserve` requires `SWITCH_CHUNK_BYTES`-aligned window base.
  - `android/tools/guest_mem_switch_check.c:16-19,199-203,246-258`: `CHUNK_BYTES`/`POOL_CHUNKS` and expected chunk counts for `EXE_IMAGE_BYTES` (`L199-203`) and `check_handle_budget` (`L246-258`) change.
- **Risks:** Coarse decommit/reset granularity (a single committed 4 KiB page pins an entire 32/64 MiB chunk); higher internal fragmentation and faster pool exhaustion under sparse guest allocations; `guest_mem_reserve` alignment (`SWITCH_CHUNK_BYTES`) may be harder to satisfy in ASLR.

---

## Option (c): Keep 2 MiB `SWITCH_CHUNK_BYTES` and Bound/Manage Object Count

- **Enabled by `cm_probe` when:** `cm_probe` shows `N > 10` live 2 MiB objects succeed in the probe's environment (so `live=10` in the game run was due to another live-object consumer or a higher cap `N` that can be budgeted), **or** total required live objects stay within the measured `N` cap.
- **What changes (`file:line`):**
  - `switch/platform/backing_config.h:11` and `switch/platform/guest_mem_switch.c:71,83-86`: set `SWITCH_HANDLE_BUDGET` (or `guest_mem_switch_set_handle_budget(N)`) to the hardware-measured kernel cap `N` (currently 384).
  - `switch/platform/guest_mem_switch.c:188` and `switch/platform/svc_port_libnx.c:255-265`: `map_chunk` already passes full `SWITCH_CHUNK_BYTES` (2 MiB) to `map_pages`; `guest_mem_switch_check.c` / diagnostics should reflect the measured `N` budget.
  - If `N` is small (e.g. `10`) and cannot be raised, keeping 2 MiB chunks would require chunk eviction/reclaim (not currently implemented in `guest_mem_switch.c`).
- **Risks:** If the kernel caps live `CodeMemory` objects at `10`, `10 * 2 MiB = 20 MiB` is insufficient for the game without eviction or larger chunks.
