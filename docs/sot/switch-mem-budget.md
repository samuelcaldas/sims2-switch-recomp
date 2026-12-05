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
- In the 2026-12-05 console run (`docs/sot/switch-hw-run-20261205.md`), `SVC_FAIL svcCreateCodeMemory result=0xce01` (`KernelError_ResourceExhausted`) occurred at `chunk=0x3DD4800000 live=10 budget=384 free=374` (`mprotect commit A0000000+0120F000 failed: I/O error`). Therefore, it is **not** the first commit that failed (10 chunks / 20 MiB mapped before failure), and the applet-vs-title memory hypothesis is **not supported by this log** (pool budget and host memory were not exhausted).

## `reference/libnx` CodeMemory API facts (no conclusions beyond cited lines)
Note: `nx/source/kernel/code_memory.c` does not exist in `reference/libnx`; libnx's kernel `CodeMemory` usage lives in `nx/source/kernel/jit.c` and `nx/include/switch/kernel/svc.h`:
1. **Syscalls & privilege (`svc.h:1174-1188`, `jit.c:16-18`):** `svcCreateCodeMemory(Handle* code_handle, void* src_addr, u64 size)` (`0x4B`, `[4.0.0+]`) and `svcControlCodeMemory(Handle code_handle, CodeMapOperation op, void* dst_addr, u64 size, u64 perm)` (`0x4C`, `[4.0.0+]`) are privileged syscalls guarded by `envIsSyscallHinted(0x4B)` / `envIsSyscallHinted(0x4C)`. `jit.c:16` notes that on `[5.0.0+]` `svcControlCodeMemory` errors if used under the same process that owns the object unless a kernel patch is present.
2. **Operations & permissions (`svc.h:41-42,129-134`, `jit.c:65,72`):** `CodeMapOperation` defines `MapOwner=0`, `MapSlave=1`, `UnmapOwner=2`, `UnmapSlave=3`; `MemType_CodeReadOnly=0x14` and `MemType_CodeWritable=0x15` are mapped during `svcControlCodeMemory`. In `jit.c:65,72`, `MapOwner` passes `Perm_Rw` and `MapSlave` passes `Perm_Rx`.
3. **Size, source & destination alignment (`jit.c:31-32,60,64,71`):** `jit.c` rounds `size` to `0x1000` (`(size + 0xFFF) &~ 0xFFF`), allocates `src_addr` with `__libnx_aligned_alloc(0x1000, size)`, and selects `dst_addr` via `virtmemFindCodeMemory(j->size, 0x1000)` before calling `svcCreateCodeMemory` / `svcControlCodeMemory`.
4. **Restrição de capability/`hbloader` e exigência de região (`alias`/`stack`/`ASLR`) para `0xA0000000` no Horizon OS:** `[sem fonte]` no `reference/libnx` além do acima.
