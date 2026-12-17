# ADR 0012: Guest backing pool: 256 MiB chunks, backed-first placement, a pool sized at boot

- Status: accepted; merged into `main` as `9670db3` (E16). Host checks and the emulator runs pass (EMULATOR-ONLY). Console:
  the owner reports that build `687caf3` ran normally, somewhat slow (OWNER-REPORTED 2026-12-09, no log read yet, so not a
  VERIFIED-LOG pass). That implies the console accepts 256 MiB `svcCreateCodeMemory`/`MapOwner` objects (the EXE chunk is one;
  INFERRED until the log is read).
- Context: the first in-game console run (`hw-run-20261209-123838`, build `ff9388e`) stopped after about 1373 s with
  `SIMS2_SWITCH_STOP trap A0826425 uncaught guest MSVC C++ exception`. The log's last lines are
  `SVC_FAIL handle budget live=8 need=1 budget=8 free=0`: the pool of 8 chunks of 128 MiB (one kernel object each, Atmosphere
  1.12.2 keeps 10 `KCodeMemory` objects and 2 stay reserved) was full, a 4 MiB `HeapAlloc` returned NULL and the game threw
  `std::bad_alloc`. Three of the eight chunks held only the EXE (`0xA0000000`, 18 MiB), `ijl15.dll` (`0x60000000`) and the
  thunks (`0x7FF00000`): about 20 MiB of data pinned 384 MiB, because the guest allocator takes the lowest free address and
  knows nothing about which chunks are mapped. The host was not out of memory: `host malloc 1710 MB` of 3189 MiB, 686 MiB of
  it beyond the 1024 MiB pool.
- Decision:
  1. Place new guest ranges inside mapped chunks first. `va_policy_pick` (`switch/platform/va_policy.c`, pure) runs a
     first fit that only accepts runs lying entirely in mapped chunks and falls back to the plain first fit; fixed
     addresses keep their meaning. `android/host/memory.c` uses it under `VOID_PLATFORM_IS_SWITCH` only.
  2. Make the chunk 256 MiB (`SWITCH_CHUNK_BYTES`), at most 8 (`SWITCH_CODEMEM_MAX_OBJECTS`, 2048 MiB), at least 4. Each chunk
     is its own `aligned_alloc` block (one 2 GiB block did not fit in the emulator, job `20261205-165136-47ec56`).
  3. Size the pool at boot: `pool_plan_chunks` (`switch/platform/pool_plan.c`) takes the largest chunk count for which the
     heap can still supply `chunks * 256 MiB + SWITCH_HOST_RESERVE_BYTES` (1024 MiB) as 256 MiB blocks, probed the way the
     pool is allocated (`switch/m3/src/heap_probe.c`: `aligned_alloc` then `free`, nothing touched), and
     `switch/m3/src/main.c` retries one chunk smaller when the bind returns ENOMEM.
  4. Log what happened: `SIMS2_SWITCH_HEAP` at boot (heap bounds, process memory, malloc state, the largest single block and
     the largest run of 256 MiB blocks the heap can give), `SIMS2_SWITCH_POOL` at boot, `SIMS2_SWITCH_CHUNKS` (committed KiB per window chunk) on every change of
     the live chunk count, once a minute and with every capacity failure.
- Measured on the emulator (EMULATOR-ONLY, `docs/sot/emulator-errors-todo.md` E16): heap 3126 MiB; newlib `malloc` cannot return one block
  above about 2 GiB (`largest_block_mib=2016`), 256 MiB blocks fit 3072 MiB; pool 8 chunks (2048 MiB); the memory stress reached
  2020 MiB of guest memory with all eight chunks 99% full.
  5. (E17 follow-up) Below 0x80000000 before above. The mapped-first rule put heap blocks in the EXE's chunk, above 2 GiB, and
     the game's own D3DX constant table reads such a pointer as a name (details in `docs/sot/switch.md`, E17). The pick order is
     now: mapped runs below 2 GiB, runs below 2 GiB the chunk budget can still map (`guest_mem_switch_range_fits_budget`), the
     same two anywhere, then the plain first fit (its commit may fail with the capacity error, as in E16). Top-down
     reservations are unchanged. Capacity is unchanged as long as the budget allows a chunk below 2 GiB; the EXE chunk's free
     space is used only after that.
- Consequences:
  - Guest capacity goes from 640 MiB of arena (5 chunks) to about 1.77 to 2 GiB. The address policy alone gives about
    +350 MiB at the old pool size, so it is also the fallback if the console refuses 256 MiB objects (set `SWITCH_CHUNK_BYTES`
    to `128u << 20` and `SWITCH_BACKING_POOL_BYTES` to `1024ull << 20` in `backing_config.h`; `tools/check_mem_budget.py` pins
    objects x chunk = pool, and the pool plan then picks 4 to 8 chunks of 128 MiB).
  - Decommit and reset still return memory only at chunk granularity (ADR 0004). A chunk is mapped when its first page is committed
    and unmapped when it has no committed page; the budget counts live objects.
  - The memory a running game can give back is in [switch-mem-budget.md](../sot/switch-mem-budget.md#what-can-be-taken-out-of-memory-during-a-run-the-owners-question-e16);
    none of it is needed while the pool can grow, so none of it is taken.
  - `find_free` and the chunk-map reads in the heartbeat are not synchronized beyond `vm_lock` (a racy read is a diagnostic
    only).
  - On a 3 GiB heap a failed plan costs a few `malloc` probes at boot. If the heap is below the 4-chunk minimum the bind
    fails loudly (`host-stage-failed bind`) instead of starting a game that cannot run.
- Verification: `tools/check_guest_mem_va_policy.py`, `check_guest_mem_pool_plan.py`, `check_guest_mem_switch.py` (both modes),
  `check_mem_budget.py`, the libnx port host test (`svc_port_libnx_check`), and the emulator memory stress
  (`userdata/mem_stress`, `switch/host/mem_stress.h`). Console: the owner's run.
- Alternatives not taken: a single 8 x 128 MiB pool with only the address policy (about 1 GiB, not enough margin for a longer
  session); one chunk object per guest allocation (the kernel keeps 10 objects); 10 objects (leaves no slot for any other
  code-memory user); evicting host memory first (stacks, render ring: nothing measured says they are the limit).
