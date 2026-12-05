# Switch M3 Memory Budget (Reproducible Calculation)

Generated reproducibly via `python3 tools/mem_budget.py` (parses `SWITCH_BACKING_POOL_BYTES` from `switch/platform/backing_config.h` and `M3_GAME_STACK_BYTES` from `switch/m3/src/m3_boot.h`).

## Components
| Component | Size (MiB / MB) | Source |
| :--- | ---: | :--- |
| Backing pool (`SWITCH_BACKING_POOL_BYTES`) | 768.00 MiB | `switch/platform/backing_config.h` |
| Host malloc (`host malloc 839 MB`) | 839.00 MB | `hw-run-20261204-223421` (`android/host/iostat.c:107`) |
| Game thread stack (`M3_GAME_STACK_BYTES`) | 64.00 MiB | `switch/m3/src/m3_boot.h` |
| Framebuffer (`1280x720x4x2`) | 7.03 MiB | `1280*720*4*2 / 1048576` |

## Two Readings (Open Question — Do Not Choose Without Measurement)
- **Reading A (sum, assuming `host malloc 839 MB` excludes backing pool):** `768.00 + 839.00 + 64.00 + 7.03 = 1678.03`
- **Reading B (already-included, assuming `host malloc 839 MB` already includes backing pool):** `839.00 + 64.00 + 7.03 = 910.03`

## Known Switch Limits
- **Applet Mode:** `sem fonte` (not measured on hardware in this repo).
- **Title Takeover:** `sem fonte` (not measured on hardware in this repo).

## Source Answer (`mallinfo().uordblks` vs the backing pool)
- `android/host/iostat.c:98,110`: `host malloc N MB` prints `mallinfo().uordblks` (bytes currently allocated through malloc).
- `switch/platform/svc_port_libnx.c:77`: the Switch backing pool is `backing.block = aligned_alloc(SWITCH_CHUNK_BYTES, chunks * SWITCH_CHUNK_BYTES)`,
  i.e. a malloc allocation of the whole pool (768 MiB). `svcCreateCodeMemory` (line ~228) then maps 2 MiB slices of that block.
- Consequence for the reading above: the pool IS part of `uordblks`, so the "already included" reading (910.03 MiB) is the
  consistent one for the 839 MB seen in `hw-run-20261204-223421`: 839 - 768 leaves about 71 MB for everything else on the host heap.
  This is derived from the code, not measured separately on hardware (that log was taken with the older NRO).
- In that console log `guest committed 0`: the very first commit failed, so the failure is not an exhausted pool; `svcCreateCodeMemory` /
  `svcControlCodeMemory` on the first chunk is the first suspect. The `SVC_FAIL` line of the new NRO is what will show the raw `Result`.

## Perguntas abertas sobre `svcCreateCodeMemory`
1. **Permissões de `MapOwner` (`op=0`) vs `MapSlave`:** `[sem fonte]` (apenas resumo secundário via busca web sem URL canônica direta).
2. **Alinhamento de `dst_addr` e `size` em página:** `[sem fonte]` (apenas resumo secundário via busca web sem URL canônica direta).
3. **Restrição de capability/`hbloader` no Horizon OS para `MapOwner`:** `[sem fonte]`.
4. **Exigência de região (`alias`/`stack`/`ASLR`) para `0xA0000000` em `MapOwner`:** `[sem fonte]`.
